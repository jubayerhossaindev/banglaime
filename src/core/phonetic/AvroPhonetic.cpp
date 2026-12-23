// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Clean-room Avro phonetic transliteration.
//
// This parser was written from the externally observable behaviour of the
// Avro phonetic scheme (letter-to-Bangla mappings, kar forms, conjunct
// formation and separator rules) rather than from any earlier source code.
// It is a table-driven scanner: the input is normalised for case, then read
// left to right as consonant/vowel tokens.  Whether two consonants form a
// conjunct (hasanta), whether a two-letter token may form after a given
// predecessor, and which form a vowel takes are all decided from the small
// data tables below plus the previous-token state.

#include "AvroPhonetic.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace suborno::engine {
namespace {

constexpr std::string_view kHasanta = "্";
constexpr std::string_view kZeroWidthJoiner = "\u200D";
constexpr std::string_view kZeroWidthNonJoiner = "\u200C";
constexpr std::string_view kBanglaDigits = "০১২৩৪৫৬৭৮৯";

struct ConsonantRule {
  std::string_view token;
  std::string_view base;
};

// Consonant tokens and the Bangla letter each one stands for on its own.
constexpr std::array<ConsonantRule, 42> kConsonants = {
    {{.token = "k", .base = "ক"},  {.token = "q", .base = "ক"},  {.token = "kh", .base = "খ"},
     {.token = "g", .base = "গ"},  {.token = "G", .base = "গ"},  {.token = "gh", .base = "ঘ"},
     {.token = "Ng", .base = "ঙ"}, {.token = "c", .base = "চ"},  {.token = "ch", .base = "ছ"},
     {.token = "j", .base = "জ"},  {.token = "J", .base = "জ"},  {.token = "jh", .base = "ঝ"},
     {.token = "NG", .base = "ঞ"}, {.token = "T", .base = "ট"},  {.token = "Th", .base = "ঠ"},
     {.token = "D", .base = "ড"},  {.token = "Dh", .base = "ঢ"}, {.token = "N", .base = "ণ"},
     {.token = "t", .base = "ত"},  {.token = "th", .base = "থ"}, {.token = "d", .base = "দ"},
     {.token = "dh", .base = "ধ"}, {.token = "n", .base = "ন"},  {.token = "p", .base = "প"},
     {.token = "ph", .base = "ফ"}, {.token = "f", .base = "ফ"},  {.token = "b", .base = "ব"},
     {.token = "bh", .base = "ভ"}, {.token = "v", .base = "ভ"},  {.token = "m", .base = "ম"},
     {.token = "z", .base = "য"},  {.token = "r", .base = "র"},  {.token = "l", .base = "ল"},
     {.token = "S", .base = "শ"},  {.token = "sh", .base = "শ"}, {.token = "Sh", .base = "ষ"},
     {.token = "s", .base = "স"},  {.token = "h", .base = "হ"},  {.token = "R", .base = "ড়"},
     {.token = "Rh", .base = "ঢ়"}, {.token = "Y", .base = "য়"},  {.token = "Gh", .base = "ঘ"}}};

struct VowelRule {
  std::string_view token;
  std::string_view independent;
  std::string_view kar;
};

// Vowel tokens: independent letter and dependent sign (kar) after a consonant.
constexpr std::array<VowelRule, 14> kVowels = {{{.token = "a", .independent = "আ", .kar = "া"},
                                                {.token = "A", .independent = "আ", .kar = "আ"},
                                                {.token = "i", .independent = "ই", .kar = "ি"},
                                                {.token = "I", .independent = "ঈ", .kar = "ী"},
                                                {.token = "u", .independent = "উ", .kar = "ু"},
                                                {.token = "U", .independent = "ঊ", .kar = "ূ"},
                                                {.token = "e", .independent = "এ", .kar = "ে"},
                                                {.token = "o", .independent = "অ", .kar = ""},
                                                {.token = "O", .independent = "ও", .kar = "ো"},
                                                {.token = "ee", .independent = "ঈ", .kar = "ী"},
                                                {.token = "oo", .independent = "উ", .kar = "ু"},
                                                {.token = "OI", .independent = "ঐ", .kar = "ৈ"},
                                                {.token = "OU", .independent = "ঔ", .kar = "ৌ"},
                                                {.token = "rri", .independent = "ঋ", .kar = "ৃ"}}};

// Two-letter consonant tokens, longest-match candidates during scanning.
constexpr std::array<std::string_view, 17> kDigraphs = {"kh", "gh", "Gh", "ch", "jh", "Th",
                                                        "Dh", "th", "dh", "ph", "bh", "sh",
                                                        "Sh", "Rh", "Ng", "NG", "ng"};

// First letter of a two-letter token, used to decide whether the token was
// formed out of a consonant that had already joined its predecessor.
constexpr std::array<std::pair<std::string_view, std::string_view>, 20> kFirstLetter = {
    {{"kh", "k"}, {"gh", "g"}, {"ch", "c"}, {"jh", "j"}, {"Th", "T"},  {"Dh", "D"}, {"th", "t"},
     {"dh", "d"}, {"ph", "p"}, {"bh", "b"}, {"sh", "s"}, {"Sh", "S"},  {"Rh", "R"}, {"Gh", "G"},
     {"Ng", "N"}, {"NG", "N"}, {"ng", "n"}, {"gg", "g"}, {"kSh", "k"}, {"kkh", "k"}}};

using TokenPair = std::pair<std::string_view, std::string_view>;

// Conjunct table: (previous token, token) pairs joined with a hasanta.
constexpr std::array<TokenPair, 192> kJointPairs = {
    {{"D", "D"},   {"D", "r"},   {"Dh", "r"}, {"G", "N"},    {"G", "dh"},  {"G", "l"},
     {"G", "m"},   {"G", "n"},   {"G", "r"},  {"Gh", "n"},   {"Gh", "r"},  {"J", "r"},
     {"N", "D"},   {"N", "Dh"},  {"N", "N"},  {"N", "T"},    {"N", "Th"},  {"N", "m"},
     {"N", "n"},   {"N", "r"},   {"NG", "c"}, {"NG", "ch"},  {"NG", "j"},  {"NG", "jh"},
     {"Ng", "g"},  {"Ng", "gh"}, {"Ng", "k"}, {"Ng", "kSh"}, {"Ng", "kh"}, {"Ng", "m"},
     {"R", "g"},   {"R", "r"},   {"Rh", "r"}, {"S", "c"},    {"S", "ch"},  {"S", "l"},
     {"S", "m"},   {"S", "n"},   {"S", "r"},  {"S", "t"},    {"Sh", "N"},  {"Sh", "T"},
     {"Sh", "Th"}, {"Sh", "f"},  {"Sh", "k"}, {"Sh", "m"},   {"Sh", "p"},  {"Sh", "ph"},
     {"Sh", "r"},  {"T", "T"},   {"T", "m"},  {"T", "r"},    {"Th", "r"},  {"Y", "r"},
     {"b", "b"},   {"b", "d"},   {"b", "dh"}, {"b", "j"},    {"b", "l"},   {"b", "r"},
     {"bh", "l"},  {"bh", "r"},  {"c", "NG"}, {"c", "c"},    {"c", "ch"},  {"c", "r"},
     {"ch", "r"},  {"d", "bh"},  {"d", "d"},  {"d", "dh"},   {"d", "g"},   {"d", "gh"},
     {"d", "m"},   {"d", "r"},   {"d", "v"},  {"dh", "m"},   {"dh", "n"},  {"dh", "r"},
     {"f", "l"},   {"f", "r"},   {"g", "N"},  {"g", "dh"},   {"g", "l"},   {"g", "m"},
     {"g", "n"},   {"g", "r"},   {"gg", "r"}, {"gh", "n"},   {"gh", "r"},  {"h", "N"},
     {"h", "l"},   {"h", "m"},   {"h", "n"},  {"h", "r"},    {"j", "NG"},  {"j", "j"},
     {"j", "jh"},  {"j", "r"},   {"jh", "r"}, {"k", "Sh"},   {"k", "T"},   {"k", "k"},
     {"k", "l"},   {"k", "m"},   {"k", "r"},  {"k", "s"},    {"k", "t"},   {"kSh", "N"},
     {"kSh", "m"}, {"kSh", "r"}, {"kh", "r"}, {"kx", "N"},   {"kx", "m"},  {"l", "D"},
     {"l", "T"},   {"l", "b"},   {"l", "bh"}, {"l", "dh"},   {"l", "g"},   {"l", "k"},
     {"l", "l"},   {"l", "m"},   {"l", "p"},  {"l", "r"},    {"l", "v"},   {"m", "b"},
     {"m", "bh"},  {"m", "f"},   {"m", "l"},  {"m", "m"},    {"m", "n"},   {"m", "p"},
     {"m", "ph"},  {"m", "r"},   {"m", "th"}, {"m", "v"},    {"n", "D"},   {"n", "T"},
     {"n", "Th"},  {"n", "c"},   {"n", "ch"}, {"n", "d"},    {"n", "dh"},  {"n", "gh"},
     {"n", "j"},   {"n", "jh"},  {"n", "k"},  {"n", "kh"},   {"n", "m"},   {"n", "n"},
     {"n", "r"},   {"n", "s"},   {"n", "t"},  {"n", "th"},   {"p", "T"},   {"p", "l"},
     {"p", "n"},   {"p", "p"},   {"p", "r"},  {"p", "s"},    {"p", "t"},   {"ph", "l"},
     {"ph", "r"},  {"q", "r"},   {"s", "T"},  {"s", "f"},    {"s", "k"},   {"s", "kh"},
     {"s", "l"},   {"s", "m"},   {"s", "n"},  {"s", "p"},    {"s", "ph"},  {"s", "r"},
     {"s", "t"},   {"s", "th"},  {"sh", "c"}, {"sh", "ch"},  {"sh", "l"},  {"sh", "m"},
     {"sh", "n"},  {"sh", "r"},  {"sh", "t"}, {"t", "m"},    {"t", "n"},   {"t", "r"},
     {"t", "t"},   {"t", "th"},  {"th", "r"}, {"v", "l"},    {"v", "r"},   {"z", "r"}}};

// Pairs after which a two-letter token does not form; only its first letter
// is read, and the second letter is scanned again on its own.
constexpr std::array<TokenPair, 60> kBlockedPairs = {
    {{"D", "Dh"},  {"G", "NG"},  {"G", "Ng"},  {"G", "ng"},   {"Gh", "ng"},  {"N", "NG"},
     {"N", "Ng"},  {"N", "ng"},  {"Ng", "gg"}, {"R", "gg"},   {"R", "gh"},   {"S", "ng"},
     {"S", "th"},  {"Sh", "NG"}, {"Sh", "Ng"}, {"Sh", "kSh"}, {"Sh", "kh"},  {"Sh", "kkh"},
     {"T", "Th"},  {"b", "bh"},  {"b", "jh"},  {"d", "gg"},   {"dh", "ng"},  {"g", "NG"},
     {"g", "Ng"},  {"g", "ng"},  {"gh", "ng"}, {"h", "NG"},   {"h", "Ng"},   {"h", "ng"},
     {"k", "Th"},  {"k", "kSh"}, {"k", "kkh"}, {"k", "th"},   {"kSh", "NG"}, {"kSh", "Ng"},
     {"kx", "NG"}, {"kx", "Ng"}, {"l", "Dh"},  {"l", "Th"},   {"l", "gg"},   {"l", "kSh"},
     {"l", "kkh"}, {"m", "ng"},  {"n", "Dh"},  {"n", "kSh"},  {"n", "kkh"},  {"n", "ng"},
     {"p", "Th"},  {"p", "ng"},  {"p", "ph"},  {"p", "sh"},   {"p", "th"},   {"s", "Th"},
     {"s", "kSh"}, {"s", "kkh"}, {"s", "ng"},  {"sh", "ng"},  {"sh", "th"},  {"t", "ng"}}};

bool ContainsPair(const auto &table, std::string_view first, std::string_view second) {
  for (const auto &pair : table) {
    if (pair.first == first && pair.second == second) {
      return true;
    }
  }
  return false;
}

const ConsonantRule *FindConsonant(std::string_view token) {
  for (const auto &rule : kConsonants) {
    if (rule.token == token) {
      return &rule;
    }
  }
  return nullptr;
}

const VowelRule *FindVowel(std::string_view token) {
  for (const auto &rule : kVowels) {
    if (rule.token == token) {
      return &rule;
    }
  }
  return nullptr;
}

std::string_view FirstLetterOf(std::string_view token) {
  for (const auto &pair : kFirstLetter) {
    if (pair.first == token) {
      return pair.second;
    }
  }
  return {};
}

bool IsAsciiDigit(char c) {
  return c >= '0' && c <= '9';
}

// Case carries meaning for a few letters (for example D versus d, O versus
// o); every other capital is folded to its small form before scanning.
std::string NormalizeCase(std::string_view input) {
  std::string result(input);
  for (char &c : result) {
    if (c >= 'A' && c <= 'Z') {
      switch (c) {
      case 'A':
      case 'D':
      case 'G':
      case 'I':
      case 'J':
      case 'N':
      case 'O':
      case 'R':
      case 'S':
      case 'T':
      case 'U':
      case 'Y':
      case 'Z':
        break;
      default:
        c = static_cast<char>(c - 'A' + 'a');
        break;
      }
    }
  }
  return result;
}

enum class PreviousClass { kStart, kConsonant, kVowel, kDigit, kPunctuation };

class Scanner {
public:
  explicit Scanner(std::string_view input) : text_(NormalizeCase(input)) {}

  std::string Run() {
    while (pos_ < text_.size()) {
      Step();
    }
    return output_;
  }

private:
  std::string_view Rest() const {
    return std::string_view(text_).substr(pos_);
  }
  bool StartsWith(std::string_view prefix) const {
    return Rest().starts_with(prefix);
  }
  char At(std::size_t offset) const {
    return pos_ + offset < text_.size() ? text_[pos_ + offset] : '\0';
  }
  bool JointWith(std::string_view token) const {
    return prev_class_ == PreviousClass::kConsonant &&
           ContainsPair(kJointPairs, prev_token_, token);
  }
  void Reset(PreviousClass cls) {
    prev_token_.clear();
    prev_class_ = cls;
    jointed_ = false;
  }

  void Step() {
    const char ch = text_[pos_];
    if (StartsWith(",,")) {
      // Double comma: explicit hasanta with a non-joiner.
      output_ += kHasanta;
      output_ += kZeroWidthNonJoiner;
      pos_ += 2;
      Reset(PreviousClass::kPunctuation);
      return;
    }
    if (ch == '`') {
      // Separator: breaks conjuncts and kar attachment.
      ++pos_;
      Reset(PreviousClass::kStart);
      return;
    }
    if (ch == '.') {
      StepDot();
      return;
    }
    if (IsAsciiDigit(ch)) {
      // Each Bangla digit is three UTF-8 bytes.
      output_ += kBanglaDigits.substr(static_cast<std::size_t>(ch - '0') * 3, 3);
      ++pos_;
      Reset(PreviousClass::kDigit);
      return;
    }
    if (ch == ':' || ch == '^' || ch == '$') {
      StepSign(ch);
      return;
    }
    if (StartsWith("t``") && !(JointWith("t") && !jointed_)) {
      output_ += "ৎ"; // khandatta
      pos_ += 3;
      Reset(PreviousClass::kPunctuation);
      return;
    }
    if (StepRefa()) {
      return;
    }
    StepToken();
  }

  void StepDot() {
    if (StartsWith("...")) {
      output_ += "...";
      pos_ += 3;
    } else if ((IsAsciiDigit(At(1)) || At(1) == '`') && (pos_ == 0 || text_[pos_ - 1] != '.')) {
      output_ += '.';
      ++pos_;
    } else {
      output_ += "।"; // dari
      ++pos_;
    }
    Reset(PreviousClass::kPunctuation);
  }

  void StepSign(char ch) {
    if ((ch == ':' || ch == '^') && At(1) == '`') {
      output_ += ch;
      pos_ += 2;
    } else {
      output_ += (ch == ':' ? "ঃ" : ch == '^' ? "ঁ" : "৳");
      ++pos_;
    }
    Reset(PreviousClass::kPunctuation);
  }

  // "rr" before a non-vowel is a refa, unless the first r would itself join
  // the preceding consonant or a vowel follows.
  bool StepRefa() {
    if (!StartsWith("rr") || StartsWith("rri")) {
      return false;
    }
    const char after = At(2);
    const bool after_is_vowel = after == 'a' || after == 'A' || after == 'i' || after == 'I' ||
                                after == 'u' || after == 'U' || after == 'e' || after == 'E' ||
                                after == 'o' || after == 'O';
    if (after == '\0' || after == 'r' || after_is_vowel ||
        prev_class_ == PreviousClass::kConsonant) {
      return false;
    }
    output_ += "র";
    output_ += kHasanta;
    pos_ += 2;
    prev_token_ = "rr";
    prev_class_ = PreviousClass::kConsonant;
    jointed_ = true;
    return true;
  }

  enum class Kind { kConsonant, kVowel, kGg, kKsh, kNg, kY, kW, kX, kZ };

  void StepToken() {
    std::string_view token;
    Kind kind = Kind::kConsonant;
    std::size_t consumed = 0;

    for (const std::string_view cand : {"kSh", "kkh"}) {
      if (StartsWith(cand)) {
        if (ContainsPair(kBlockedPairs, prev_token_, cand) && !jointed_) {
          token = "k";
          kind = Kind::kConsonant;
          consumed = 1;
        } else {
          token = cand;
          kind = Kind::kKsh;
          consumed = cand.size();
        }
        break;
      }
    }
    if (token.empty() && StartsWith("rri")) {
      token = "rri";
      kind = Kind::kVowel;
      consumed = 3;
    }
    if (token.empty()) {
      const char ch = text_[pos_];
      if ((ch == 'g' || ch == 'G') && (At(1) == 'g' || At(1) == 'G')) {
        if (ch == 'g' && ContainsPair(kBlockedPairs, prev_token_, "gg") && !jointed_) {
          token = "g";
          kind = Kind::kConsonant;
          consumed = 1;
        } else {
          token = "gg";
          kind = Kind::kGg;
          consumed = 2;
        }
      } else {
        for (const std::string_view cand : kDigraphs) {
          if (cand == "ng" && StartsWith("ngh")) {
            // n + gh, not ng + h.
            token = "n";
            kind = Kind::kConsonant;
            consumed = 1;
            break;
          }
          if (StartsWith(cand)) {
            if (ContainsPair(kBlockedPairs, prev_token_, cand) && !jointed_) {
              token = FirstLetterOf(cand);
              kind = Kind::kConsonant;
              consumed = 1;
            } else {
              token = cand;
              kind = cand == "ng" ? Kind::kNg : Kind::kConsonant;
              consumed = cand.size();
            }
            break;
          }
        }
      }
    }
    if (token.empty()) {
      for (const std::string_view cand : {"ee", "oo", "OI", "OU"}) {
        if (StartsWith(cand)) {
          token = cand;
          kind = Kind::kVowel;
          consumed = cand.size();
          break;
        }
      }
    }
    if (token.empty()) {
      const std::string_view single = Rest().substr(0, 1);
      if (FindVowel(single) != nullptr) {
        token = single;
        kind = Kind::kVowel;
        consumed = 1;
      } else if (FindConsonant(single) != nullptr) {
        token = single;
        kind = Kind::kConsonant;
        consumed = 1;
      } else if (single == "y" || single == "w" || single == "x" || single == "Z") {
        token = single;
        kind = single == "y"   ? Kind::kY
               : single == "w" ? Kind::kW
               : single == "x" ? Kind::kX
                               : Kind::kZ;
        consumed = 1;
      }
    }
    if (token.empty()) {
      output_ += text_[pos_];
      ++pos_;
      Reset(PreviousClass::kPunctuation);
      return;
    }

    const char next = At(consumed);
    switch (kind) {
    case Kind::kVowel:
      EmitVowel(token, consumed, next);
      break;
    case Kind::kConsonant:
      EmitConsonant(token, consumed, next);
      break;
    case Kind::kGg:
      EmitJoined(std::string("জ") + std::string(kHasanta) + "ঞ", "gg", next);
      pos_ += consumed;
      prev_token_ = "gg";
      prev_class_ = PreviousClass::kConsonant;
      break;
    case Kind::kKsh:
      EmitJoined(std::string("ক") + std::string(kHasanta) + "ষ", "kSh", next);
      pos_ += consumed;
      prev_token_ = "kSh";
      prev_class_ = PreviousClass::kConsonant;
      break;
    case Kind::kNg:
      EmitNg(next);
      break;
    case Kind::kY:
      EmitY();
      break;
    case Kind::kW:
      EmitW();
      break;
    case Kind::kX:
      EmitX();
      break;
    case Kind::kZ:
      EmitZ();
      break;
    }
  }

  // Emits a consonant-like base, inserting a hasanta when the conjunct
  // table joins it to the previous token.  A token that has just joined its
  // predecessor does not join the next one, except for a following r (and
  // the s+k+l / s+p+l clusters).
  void EmitJoined(std::string_view base, std::string_view token, char next) {
    bool join = false;
    if (token == "p" && prev_token_ == "m" && next == 'l') {
      join = false;
    } else if (prev_class_ == PreviousClass::kConsonant) {
      if (!jointed_ && ContainsPair(kJointPairs, prev_token_, token)) {
        join = true;
      } else if (jointed_ && token == "r" &&
                 (ContainsPair(kJointPairs, prev_token_, token) || prev_token_ == "NG")) {
        join = true;
      } else if (jointed_ && token == "l" && (prev_token_ == "k" || prev_token_ == "p") &&
                 pos_ >= 2 && text_[pos_ - 2] == 's') {
        join = true;
      }
    }
    if (join) {
      output_ += kHasanta;
    }
    output_ += base;
    jointed_ = join;
  }

  void EmitConsonant(std::string_view token, std::size_t consumed, char next) {
    std::string_view base = FindConsonant(token)->base;
    if (token == "n") {
      // n becomes ঙ before velars and ঞ before palatals, unless it has
      // itself joined the previous consonant.
      const std::string_view rest = Rest().substr(1);
      const bool velar = rest.starts_with("k") || rest.starts_with("gh");
      const bool palatal = rest.starts_with("c") || rest.starts_with("j");
      const bool n_jointed = prev_class_ == PreviousClass::kConsonant && !jointed_ &&
                             ContainsPair(kJointPairs, prev_token_, "n");
      if ((velar || palatal) && !n_jointed) {
        base = velar ? "ঙ" : "ঞ";
      }
    }
    if (token == "r") {
      r_zwj_eligible_ = prev_class_ != PreviousClass::kConsonant || prev_token_ == "y" ||
                        prev_token_ == "w" || prev_token_ == "x" || prev_token_ == "r" ||
                        prev_token_ == "kx" || prev_token_ == "Ngx";
    }
    const std::string prev_before = prev_token_;
    const bool jointed_before = jointed_;
    const PreviousClass class_before = prev_class_;
    EmitJoined(base, token, next);
    if (token.size() == 2 && class_before == PreviousClass::kConsonant && !jointed_before &&
        ContainsPair(kJointPairs, prev_before, FirstLetterOf(token))) {
      jointed_ = true;
    }
    pos_ += consumed;
    prev_token_ = token;
    prev_class_ = PreviousClass::kConsonant;
  }

  void EmitNg(char next) {
    const std::string_view after = Rest().substr(2);
    const bool vowel_follows =
        !after.empty() &&
        (after[0] == 'a' || after[0] == 'i' || after[0] == 'u' || after[0] == 'e' ||
         after[0] == 'o' || after[0] == 'O' || after[0] == 'I' || after[0] == 'U');
    if (vowel_follows && (after.starts_with("ee") || after.starts_with("oo"))) {
      // ng plus a single e/o; the second vowel letter stands on its own.
      std::string base = std::string("ঙ") + std::string(kHasanta) + "গ";
      if (after[0] == 'e') {
        base += "ে";
      }
      EmitJoined(base, "ng", next);
      pos_ += 3;
      prev_token_ = after.substr(0, 1);
      prev_class_ = PreviousClass::kVowel;
      jointed_ = false;
      return;
    }
    if (vowel_follows) {
      EmitJoined(std::string("ঙ") + std::string(kHasanta) + "গ", "ng", next);
      jointed_ = true;
      prev_token_ = "g";
    } else {
      EmitJoined("ং", "ng", next);
      prev_token_ = "ng";
    }
    pos_ += 2;
    prev_class_ = PreviousClass::kConsonant;
  }

  void EmitVowel(std::string_view token, std::size_t consumed, char next) {
    const VowelRule &rule = *FindVowel(token);
    const bool w_initial = prev_token_ == "w" && w_initial_;
    if (next == '`') {
      // A backtick after a vowel forces its kar form, except that ee/oo/A
      // keep the independent letter away from a consonant.
      if (w_initial) {
        output_ += "য়";
        output_ += token == "A" ? rule.independent : rule.kar;
      } else if ((token == "ee" || token == "oo") && prev_class_ != PreviousClass::kConsonant) {
        output_ += rule.independent;
      } else if (token == "A") {
        output_ += rule.independent;
      } else {
        output_ += rule.kar;
      }
      pos_ += consumed + 1;
      Reset(PreviousClass::kStart);
      return;
    }
    if (token == "a" && next == 'Z' && prev_token_ == "g" && pos_ >= 2 &&
        text_.substr(pos_ - 2, 2) == "ng") {
      // The a of nga is an ordinary kar even before Z.
      output_ += rule.kar;
      pos_ += consumed;
      prev_token_ = "g";
      prev_class_ = PreviousClass::kConsonant;
      jointed_ = false;
      return;
    }
    if ((token == "a" || token == "o") && next == 'Z') {
      if (token == "o" && prev_class_ == PreviousClass::kConsonant) {
        if (w_initial) {
          output_ += "য়";
        }
      } else {
        if (w_initial) {
          output_ += "য়";
        }
        output_ += "অ";
      }
      pos_ += consumed;
      prev_token_ = token;
      prev_class_ = PreviousClass::kVowel;
      jointed_ = false;
      return;
    }
    switch (prev_class_) {
    case PreviousClass::kConsonant:
      if (w_initial && token != "rri") {
        output_ += "য়";
        output_ += token == "A" ? rule.independent : rule.kar;
      } else {
        output_ += rule.kar;
      }
      break;
    case PreviousClass::kVowel:
      if (token == "a" && prev_token_ != "a") {
        output_ += "য়া";
      } else if (token == "o" && prev_token_ != "oo" && prev_token_ != "o") {
        output_ += "ও";
      } else {
        output_ += rule.independent;
      }
      break;
    case PreviousClass::kDigit:
      output_ += token == "a" ? "য়া" : rule.independent;
      break;
    case PreviousClass::kStart:
    case PreviousClass::kPunctuation:
      output_ += rule.independent;
      break;
    }
    pos_ += consumed;
    prev_token_ = token;
    prev_class_ = PreviousClass::kVowel;
    jointed_ = false;
  }

  void EmitY() {
    if (prev_class_ == PreviousClass::kConsonant) {
      if (prev_token_ == "rr" || (prev_token_ == "r" && !jointed_ && r_zwj_eligible_)) {
        output_ += kZeroWidthJoiner;
      }
      output_ += kHasanta;
      output_ += "য";
      jointed_ = true;
    } else if (prev_class_ == PreviousClass::kVowel || prev_class_ == PreviousClass::kDigit) {
      output_ += "য়";
      jointed_ = false;
    } else {
      output_ += "ইয়";
      jointed_ = false;
    }
    ++pos_;
    prev_token_ = "y";
    prev_class_ = PreviousClass::kConsonant;
  }

  void EmitZ() {
    if (prev_token_ == "rr" || (prev_token_ == "r" && prev_class_ == PreviousClass::kConsonant &&
                                !jointed_ && r_zwj_eligible_)) {
      output_ += kZeroWidthJoiner;
    }
    output_ += kHasanta;
    output_ += (prev_token_ == "a" && prev_class_ == PreviousClass::kVowel) ? "যা" : "য";
    jointed_ = true;
    ++pos_;
    prev_token_ = "Z";
    prev_class_ = PreviousClass::kConsonant;
  }

  void EmitW() {
    w_initial_ = prev_class_ == PreviousClass::kStart || prev_class_ == PreviousClass::kPunctuation;
    if (prev_class_ == PreviousClass::kConsonant) {
      output_ += kHasanta;
      output_ += "ব";
      jointed_ = true;
    } else {
      output_ += "ও";
      jointed_ = false;
    }
    ++pos_;
    prev_token_ = "w";
    prev_class_ = PreviousClass::kConsonant;
  }

  void EmitX() {
    if (prev_token_ == "k" && prev_class_ == PreviousClass::kConsonant && jointed_ && pos_ >= 3 &&
        text_.substr(pos_ - 3, 2) == "Ng") {
      output_ += kHasanta;
      output_ += "ষ";
      jointed_ = false;
      ++pos_;
      prev_token_ = "Ngkx";
      prev_class_ = PreviousClass::kConsonant;
      return;
    }
    if ((prev_token_ == "k" || prev_token_ == "Ng") && prev_class_ == PreviousClass::kConsonant &&
        !jointed_) {
      output_ += kHasanta;
      output_ += "ষ";
      jointed_ = false;
      ++pos_;
      prev_token_ = prev_token_ == "k" ? "kx" : "Ngx";
      prev_class_ = PreviousClass::kConsonant;
      return;
    }
    if (prev_class_ == PreviousClass::kConsonant || prev_class_ == PreviousClass::kVowel ||
        prev_class_ == PreviousClass::kDigit) {
      output_ += "ক";
      output_ += kHasanta;
      output_ += "স";
    } else {
      output_ += "এক";
      output_ += kHasanta;
      output_ += "স";
    }
    jointed_ = false;
    ++pos_;
    prev_token_ = "x";
    prev_class_ = PreviousClass::kConsonant;
  }

  std::string text_;
  std::string output_;
  std::size_t pos_ = 0;
  std::string prev_token_;
  PreviousClass prev_class_ = PreviousClass::kStart;
  bool jointed_ = false;
  bool w_initial_ = false;
  bool r_zwj_eligible_ = false;
};

} // namespace

std::string AvroPhonetic::Convert(std::string_view english_input, const AutoCorrectDictionary *dict,
                                  bool auto_correct_enabled) const {
  if (english_input.empty()) {
    return {};
  }
  std::string fixed_input;
  if (dict != nullptr &&
      dict->ResolveAutoCorrect(english_input, fixed_input, auto_correct_enabled)) {
    return fixed_input;
  }
  if (dict == nullptr) {
    fixed_input.assign(english_input);
  }
  return Scanner(fixed_input).Run();
}

} // namespace suborno::engine
