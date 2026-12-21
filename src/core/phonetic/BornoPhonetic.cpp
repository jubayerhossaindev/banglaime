// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BornoPhonetic.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Unicode.h"

namespace suborno::engine {
namespace {

// Bengali building blocks, written as UTF-8 byte escapes where the glyph
// itself would be invisible or ambiguous in source form.
constexpr std::string_view kHasanta = "\xE0\xA7\x8D";       // U+09CD virama
constexpr std::string_view kJoiner = "\xE2\x80\x8D";        // U+200D zero width joiner
constexpr std::string_view kRa = "\xE0\xA6\xB0";            // র
constexpr std::string_view kO = "\xE0\xA6\x93";             // ও
constexpr std::string_view kRiIndependent = "\xE0\xA6\x8B"; // ঋ
constexpr std::string_view kRiSign = "\xE0\xA7\x83";        // ৃ

// What a recognised key sequence does when it is rendered. The kind also
// fixes the rendering context the following token starts from.
enum class Kind {
  Symbol,      // anusvara / khanda-ta / candrabindu / visarga style marks
  Digit,       // Bengali digits, optionally after a decimal point
  Punctuation, // danda, taka sign and friends
  Reph,        // the "rr" sequence
  Diacritic,   // explicit kar / hasanta forms written with ` or ,
  Conjunct,    // precomposed consonant clusters
  Phola,       // য-ফলা / র-ফলা / ব-ফলা formers (y, z, Z, r, w)
  Consonant,   // a single consonant letter
  Vowel,       // independent vowel, or its dependent sign after a consonant
  Rri,         // the "rri" sequence (ঋ / ৃ depending on context)
};

struct Entry {
  std::string_view key;
  Kind kind;
  // Rendered text. For Vowel this is the independent letter; for Phola
  // the letter used inside a cluster.
  std::string_view text;
  // Vowel: the dependent sign. Phola: the standalone letter.
  std::string_view alternate;
};

// Every key sequence the layout recognises, sorted by key so a token can
// be found with binary search. A sequence that plays two roles (for
// example "y" as both a consonant and a phola former) appears once, with
// the role that wins during rendering and the other form in `alternate`.
constexpr std::array<Entry, 305> kEntries{{
    {"$", Kind::Punctuation, "৳", ""},
    {"$$", Kind::Punctuation, "$", ""},
    {"$%", Kind::Punctuation, "₹", ""},
    {",", Kind::Punctuation, ",", ""},
    {",,", Kind::Diacritic, "\xE0\xA7\x8D", ""},
    {",.", Kind::Diacritic, "\xE0\xA7\x8D\xE2\x80\x8C", ""},
    {",..", Kind::Diacritic, "\xE0\xA7\x8D\xE2\x80\x8D", ""},
    {".", Kind::Punctuation, "।", ""},
    {"..", Kind::Punctuation, "।।", ""},
    {"...", Kind::Punctuation, "...", ""},
    {"./", Kind::Diacritic, "়", ""},
    {".0", Kind::Digit, ".০", ""},
    {".1", Kind::Digit, ".১", ""},
    {".2", Kind::Digit, ".২", ""},
    {".3", Kind::Digit, ".৩", ""},
    {".4", Kind::Digit, ".৪", ""},
    {".5", Kind::Digit, ".৫", ""},
    {".6", Kind::Digit, ".৬", ""},
    {".7", Kind::Digit, ".৭", ""},
    {".8", Kind::Digit, ".৮", ""},
    {".9", Kind::Digit, ".৯", ""},
    {"0", Kind::Digit, "০", ""},
    {"1", Kind::Digit, "১", ""},
    {"2", Kind::Digit, "২", ""},
    {"3", Kind::Digit, "৩", ""},
    {"4", Kind::Digit, "৪", ""},
    {"5", Kind::Digit, "৫", ""},
    {"6", Kind::Digit, "৬", ""},
    {"7", Kind::Digit, "৭", ""},
    {"8", Kind::Digit, "৮", ""},
    {"9", Kind::Digit, "৯", ""},
    {"::", Kind::Symbol, "ঃ", ""},
    {":`", Kind::Diacritic, ":", ""},
    {"A", Kind::Vowel, "আ", "া"},
    {"D", Kind::Consonant, "ড", ""},
    {"DD", Kind::Conjunct, "ড্ড", ""},
    {"Dh", Kind::Consonant, "ঢ", ""},
    {"E", Kind::Vowel, "এ", "ে"},
    {"G", Kind::Consonant, "গ", ""},
    {"GG", Kind::Conjunct, "জ্ঞ", ""},
    {"GN", Kind::Conjunct, "গ্ণ", ""},
    {"Gdh", Kind::Conjunct, "গ্ধ", ""},
    {"Gg", Kind::Conjunct, "জ্ঞ", ""},
    {"Gh", Kind::Consonant, "ঘ", ""},
    {"Ghn", Kind::Conjunct, "ঘ্ন", ""},
    {"Gl", Kind::Conjunct, "গ্ল", ""},
    {"Gm", Kind::Conjunct, "গ্ম", ""},
    {"Gn", Kind::Conjunct, "গ্ন", ""},
    {"H", Kind::Consonant, "হ", ""},
    {"I", Kind::Vowel, "ঈ", "ী"},
    {"I`", Kind::Diacritic, "ী", ""},
    {"J", Kind::Consonant, "জ", ""},
    {"N", Kind::Consonant, "ণ", ""},
    {"ND", Kind::Conjunct, "ণ্ড", ""},
    {"NDh", Kind::Conjunct, "ণ্ঢ", ""},
    {"NG", Kind::Conjunct, "ঞ", ""},
    {"NGc", Kind::Conjunct, "ঞ্চ", ""},
    {"NGch", Kind::Conjunct, "ঞ্ছ", ""},
    {"NGj", Kind::Conjunct, "ঞ্জ", ""},
    {"NGjh", Kind::Conjunct, "ঞ্ঝ", ""},
    {"NGr", Kind::Conjunct, "ঞ্র", ""},
    {"NN", Kind::Conjunct, "ণ্ণ", ""},
    {"NT", Kind::Conjunct, "ণ্ট", ""},
    {"NTh", Kind::Conjunct, "ণ্ঠ", ""},
    {"Ng", Kind::Conjunct, "ঙ", ""},
    {"Ngg", Kind::Conjunct, "ঙ্গ", ""},
    {"Nggh", Kind::Conjunct, "ঙ্ঘ", ""},
    {"Ngk", Kind::Conjunct, "ঙ্ক", ""},
    {"NgkSh", Kind::Conjunct, "ঙ্ক্ষ", ""},
    {"Ngkh", Kind::Conjunct, "ঙ্খ", ""},
    {"Ngkkh", Kind::Conjunct, "ঙ্ক্ষ", ""},
    {"Ngkx", Kind::Conjunct, "ঙ্ক্ষ", ""},
    {"Ngm", Kind::Conjunct, "ঙ্ম", ""},
    {"Ngr", Kind::Conjunct, "ঙ্র", ""},
    {"Ngx", Kind::Conjunct, "ঙ্ক্ষ", ""},
    {"Nm", Kind::Conjunct, "ণ্ম", ""},
    {"Nn", Kind::Conjunct, "ণ্ণ", ""},
    {"O", Kind::Vowel, "ও", "ো"},
    {"OI", Kind::Vowel, "ঐ", "ৈ"},
    {"OI`", Kind::Diacritic, "ৈ", ""},
    {"OU", Kind::Vowel, "ঔ", "ৌ"},
    {"OU`", Kind::Diacritic, "ৌ", ""},
    {"O`", Kind::Diacritic, "ো", ""},
    {"R", Kind::Consonant, "ড়", ""},
    {"Rg", Kind::Conjunct, "ড়্গ", ""},
    {"Rh", Kind::Consonant, "ঢ়", ""},
    {"S", Kind::Consonant, "শ", ""},
    {"SH", Kind::Consonant, "ষ", ""},
    {"SHN", Kind::Conjunct, "ষ্ণ", ""},
    {"SHT", Kind::Conjunct, "ষ্ট", ""},
    {"SHTh", Kind::Conjunct, "ষ্ঠ", ""},
    {"SHf", Kind::Conjunct, "ষ্ফ", ""},
    {"SHk", Kind::Conjunct, "ষ্ক", ""},
    {"SHm", Kind::Conjunct, "ষ্ম", ""},
    {"SHp", Kind::Conjunct, "ষ্প", ""},
    {"SHph", Kind::Conjunct, "ষ্ফ", ""},
    {"Sc", Kind::Conjunct, "শ্চ", ""},
    {"Sch", Kind::Conjunct, "শ্ছ", ""},
    {"Sh", Kind::Consonant, "ষ", ""},
    {"ShN", Kind::Conjunct, "ষ্ণ", ""},
    {"ShT", Kind::Conjunct, "ষ্ট", ""},
    {"ShTh", Kind::Conjunct, "ষ্ঠ", ""},
    {"Shf", Kind::Conjunct, "ষ্ফ", ""},
    {"Shk", Kind::Conjunct, "ষ্ক", ""},
    {"Shm", Kind::Conjunct, "ষ্ম", ""},
    {"Shp", Kind::Conjunct, "ষ্প", ""},
    {"Shph", Kind::Conjunct, "ষ্ফ", ""},
    {"Sl", Kind::Conjunct, "শ্ল", ""},
    {"Sm", Kind::Conjunct, "শ্ম", ""},
    {"Sn", Kind::Conjunct, "শ্ন", ""},
    {"T", Kind::Consonant, "ট", ""},
    {"TH", Kind::Symbol, "ৎ", ""},
    {"TT", Kind::Conjunct, "ট্ট", ""},
    {"Th", Kind::Consonant, "ঠ", ""},
    {"Tm", Kind::Conjunct, "ট্ম", ""},
    {"U", Kind::Vowel, "ঊ", "ূ"},
    {"U`", Kind::Diacritic, "ূ", ""},
    {"X", Kind::Symbol, "ৎ", ""},
    {"Y", Kind::Consonant, "য়", ""},
    {"Z", Kind::Phola, "য", "য"},
    {"^`", Kind::Diacritic, "^", ""},
    {"`", Kind::Punctuation, "", ""},
    {"``", Kind::Punctuation, "`", ""},
    {"a", Kind::Vowel, "আ", "া"},
    {"a`", Kind::Diacritic, "া", ""},
    {"b", Kind::Consonant, "ব", ""},
    {"bb", Kind::Conjunct, "ব্ব", ""},
    {"bd", Kind::Conjunct, "ব্দ", ""},
    {"bdh", Kind::Conjunct, "ব্ধ", ""},
    {"bh", Kind::Consonant, "ভ", ""},
    {"bhl", Kind::Conjunct, "ভ্ল", ""},
    {"bj", Kind::Conjunct, "ব্জ", ""},
    {"bl", Kind::Conjunct, "ব্ল", ""},
    {"c", Kind::Consonant, "চ", ""},
    {"cNG", Kind::Conjunct, "চ্ঞ", ""},
    {"cc", Kind::Conjunct, "চ্চ", ""},
    {"cch", Kind::Conjunct, "চ্ছ", ""},
    {"ch", Kind::Consonant, "ছ", ""},
    {"d", Kind::Consonant, "দ", ""},
    {"dbh", Kind::Conjunct, "দ্ভ", ""},
    {"dd", Kind::Conjunct, "দ্দ", ""},
    {"ddh", Kind::Conjunct, "দ্ধ", ""},
    {"dg", Kind::Conjunct, "দ্গ", ""},
    {"dgh", Kind::Conjunct, "দ্ঘ", ""},
    {"dh", Kind::Consonant, "ধ", ""},
    {"dhm", Kind::Conjunct, "ধ্ম", ""},
    {"dhn", Kind::Conjunct, "ধ্ন", ""},
    {"dm", Kind::Conjunct, "দ্ম", ""},
    {"dv", Kind::Conjunct, "দ্ভ", ""},
    {"e", Kind::Vowel, "এ", "ে"},
    {"e`", Kind::Diacritic, "ে", ""},
    {"f", Kind::Consonant, "ফ", ""},
    {"fl", Kind::Conjunct, "ফ্ল", ""},
    {"g", Kind::Consonant, "গ", ""},
    {"gG", Kind::Conjunct, "জ্ঞ", ""},
    {"gN", Kind::Conjunct, "গ্ণ", ""},
    {"gdh", Kind::Conjunct, "গ্ধ", ""},
    {"gg", Kind::Conjunct, "জ্ঞ", ""},
    {"gh", Kind::Consonant, "ঘ", ""},
    {"ghn", Kind::Conjunct, "ঘ্ন", ""},
    {"gl", Kind::Conjunct, "গ্ল", ""},
    {"gm", Kind::Conjunct, "গ্ম", ""},
    {"gn", Kind::Conjunct, "গ্ন", ""},
    {"h", Kind::Consonant, "হ", ""},
    {"hN", Kind::Conjunct, "হ্ণ", ""},
    {"hl", Kind::Conjunct, "হ্ল", ""},
    {"hm", Kind::Conjunct, "হ্ম", ""},
    {"hn", Kind::Conjunct, "হ্ন", ""},
    {"i", Kind::Vowel, "ই", "ি"},
    {"i`", Kind::Diacritic, "ি", ""},
    {"j", Kind::Consonant, "জ", ""},
    {"jNG", Kind::Conjunct, "জ্ঞ", ""},
    {"jh", Kind::Consonant, "ঝ", ""},
    {"jj", Kind::Conjunct, "জ্জ", ""},
    {"jjh", Kind::Conjunct, "জ্ঝ", ""},
    {"k", Kind::Consonant, "ক", ""},
    {"kSh", Kind::Conjunct, "ক্ষ", ""},
    {"kShN", Kind::Conjunct, "ক্ষ্ণ", ""},
    {"kShm", Kind::Conjunct, "ক্ষ্ম", ""},
    {"kT", Kind::Conjunct, "ক্ট", ""},
    {"kh", Kind::Consonant, "খ", ""},
    {"kk", Kind::Conjunct, "ক্ক", ""},
    {"kkh", Kind::Conjunct, "ক্ষ", ""},
    {"kkhN", Kind::Conjunct, "ক্ষ্ণ", ""},
    {"kkhm", Kind::Conjunct, "ক্ষ্ম", ""},
    {"kl", Kind::Conjunct, "ক্ল", ""},
    {"km", Kind::Conjunct, "ক্ম", ""},
    {"ks", Kind::Conjunct, "ক্স", ""},
    {"ksh", Kind::Conjunct, "ক্শ", ""},
    {"kt", Kind::Conjunct, "ক্ত", ""},
    {"kx", Kind::Conjunct, "ক্ষ", ""},
    {"kxN", Kind::Conjunct, "ক্ষ্ণ", ""},
    {"kxm", Kind::Conjunct, "ক্ষ্ম", ""},
    {"l", Kind::Consonant, "ল", ""},
    {"lD", Kind::Conjunct, "ল্ড", ""},
    {"lT", Kind::Conjunct, "ল্ট", ""},
    {"lb", Kind::Conjunct, "ল্ব", ""},
    {"lbh", Kind::Conjunct, "ল্ভ", ""},
    {"ldh", Kind::Conjunct, "ল্ধ", ""},
    {"lg", Kind::Conjunct, "ল্গ", ""},
    {"lgh", Kind::Conjunct, "ল্ঘ", ""},
    {"lk", Kind::Conjunct, "ল্ক", ""},
    {"lkh", Kind::Conjunct, "ল্খ", ""},
    {"ll", Kind::Conjunct, "ল্ল", ""},
    {"lm", Kind::Conjunct, "ল্ম", ""},
    {"lp", Kind::Conjunct, "ল্প", ""},
    {"lph", Kind::Conjunct, "ল্ফ", ""},
    {"lv", Kind::Conjunct, "ল্ভ", ""},
    {"m", Kind::Consonant, "ম", ""},
    {"mb", Kind::Conjunct, "ম্ব", ""},
    {"mbh", Kind::Conjunct, "ম্ভ", ""},
    {"mf", Kind::Conjunct, "ম্ফ", ""},
    {"ml", Kind::Conjunct, "ম্ল", ""},
    {"mm", Kind::Conjunct, "ম্ম", ""},
    {"mn", Kind::Conjunct, "ম্ন", ""},
    {"mp", Kind::Conjunct, "ম্প", ""},
    {"mph", Kind::Conjunct, "ম্ফ", ""},
    {"mpl", Kind::Conjunct, "মপ্ল", ""},
    {"mth", Kind::Conjunct, "ম্থ", ""},
    {"mv", Kind::Conjunct, "ম্ভ", ""},
    {"n", Kind::Consonant, "ন", ""},
    {"nD", Kind::Conjunct, "ন্ড", ""},
    {"nT", Kind::Conjunct, "ন্ট", ""},
    {"nTh", Kind::Conjunct, "ন্ঠ", ""},
    {"nc", Kind::Conjunct, "ঞ্চ", ""},
    {"nch", Kind::Conjunct, "ঞ্ছ", ""},
    {"nd", Kind::Conjunct, "ন্দ", ""},
    {"ndh", Kind::Conjunct, "ন্ধ", ""},
    {"ng", Kind::Symbol, "ং", ""},
    {"ngH", Kind::Conjunct, "ংহ", ""},
    {"ngI", Kind::Conjunct, "ঙ্গী", ""},
    {"ngO", Kind::Conjunct, "ঙ্গো", ""},
    {"ngOI", Kind::Conjunct, "ঙ্গৈ", ""},
    {"ngOU", Kind::Conjunct, "ঙ্গৌ", ""},
    {"ngU", Kind::Conjunct, "ঙ্গূ", ""},
    {"nga", Kind::Conjunct, "ঙ্গা", ""},
    {"nge", Kind::Conjunct, "ঙ্গে", ""},
    {"ngh", Kind::Conjunct, "ঙ্ঘ", ""},
    {"ngi", Kind::Conjunct, "ঙ্গি", ""},
    {"ngo", Kind::Conjunct, "ঙ্গ", ""},
    {"ngu", Kind::Conjunct, "ঙ্গু", ""},
    {"nj", Kind::Conjunct, "ঞ্জ", ""},
    {"njh", Kind::Conjunct, "ঞ্ঝ", ""},
    {"nk", Kind::Conjunct, "ঙ্ক", ""},
    {"nkh", Kind::Conjunct, "ঙ্খ", ""},
    {"nm", Kind::Conjunct, "ন্ম", ""},
    {"nn", Kind::Conjunct, "ন্ন", ""},
    {"ns", Kind::Conjunct, "ন্স", ""},
    {"nsh", Kind::Conjunct, "নশ", ""},
    {"nt", Kind::Conjunct, "ন্ত", ""},
    {"nth", Kind::Conjunct, "ন্থ", ""},
    {"o", Kind::Vowel, "অ", ""},
    {"oZ", Kind::Conjunct, "অ্য", ""},
    {"o`", Kind::Diacritic, "", ""},
    {"p", Kind::Consonant, "প", ""},
    {"pT", Kind::Conjunct, "প্ট", ""},
    {"ph", Kind::Consonant, "ফ", ""},
    {"phl", Kind::Conjunct, "ফ্ল", ""},
    {"pl", Kind::Conjunct, "প্ল", ""},
    {"pn", Kind::Conjunct, "প্ন", ""},
    {"pp", Kind::Conjunct, "প্প", ""},
    {"ps", Kind::Conjunct, "প্স", ""},
    {"pt", Kind::Conjunct, "প্ত", ""},
    {"q", Kind::Consonant, "ক", ""},
    {"r", Kind::Phola, "র", "র"},
    {"rr", Kind::Reph, "র্", ""},
    {"rri", Kind::Rri, "", ""},
    {"rri`", Kind::Diacritic, "ৃ", ""},
    {"s", Kind::Consonant, "স", ""},
    {"sT", Kind::Conjunct, "স্ট", ""},
    {"sf", Kind::Conjunct, "স্ফ", ""},
    {"sh", Kind::Consonant, "শ", ""},
    {"shc", Kind::Conjunct, "শ্চ", ""},
    {"shch", Kind::Conjunct, "শ্ছ", ""},
    {"shl", Kind::Conjunct, "শ্ল", ""},
    {"shm", Kind::Conjunct, "শ্ম", ""},
    {"shn", Kind::Conjunct, "শ্ন", ""},
    {"sht", Kind::Conjunct, "শ্ত", ""},
    {"sk", Kind::Conjunct, "স্ক", ""},
    {"skh", Kind::Conjunct, "স্খ", ""},
    {"skl", Kind::Conjunct, "স্ক্ল", ""},
    {"sl", Kind::Conjunct, "স্ল", ""},
    {"sm", Kind::Conjunct, "স্ম", ""},
    {"sn", Kind::Conjunct, "স্ন", ""},
    {"sp", Kind::Conjunct, "স্প", ""},
    {"sph", Kind::Conjunct, "স্ফ", ""},
    {"spl", Kind::Conjunct, "স্প্ল", ""},
    {"st", Kind::Conjunct, "স্ত", ""},
    {"sth", Kind::Conjunct, "স্থ", ""},
    {"t", Kind::Consonant, "ত", ""},
    {"t``", Kind::Symbol, "ৎ", ""},
    {"th", Kind::Consonant, "থ", ""},
    {"tm", Kind::Conjunct, "ত্ম", ""},
    {"tn", Kind::Conjunct, "ত্ন", ""},
    {"tt", Kind::Conjunct, "ত্ত", ""},
    {"tth", Kind::Conjunct, "ত্থ", ""},
    {"u", Kind::Vowel, "উ", "ু"},
    {"u`", Kind::Diacritic, "ু", ""},
    {"v", Kind::Consonant, "ভ", ""},
    {"vl", Kind::Conjunct, "ভ্ল", ""},
    {"w", Kind::Phola, "ব", "ব"},
    {"x", Kind::Consonant, "ক্স", ""},
    {"xx", Kind::Symbol, "ঁ", ""},
    {"y", Kind::Phola, "য", "য়"},
    {"z", Kind::Phola, "য", "য"},
}};

constexpr std::size_t kLongestKey = [] {
  std::size_t longest = 0;
  for (const Entry &entry : kEntries) {
    longest = std::max(longest, entry.key.size());
  }
  return longest;
}();
static_assert(kLongestKey == 5);

const Entry *Find(std::string_view key) {
  const auto it = std::lower_bound(
      kEntries.begin(), kEntries.end(), key,
      [](const Entry &entry, std::string_view wanted) { return entry.key < wanted; });
  return (it != kEntries.end() && it->key == key) ? &*it : nullptr;
}

// Letters whose upper and lower case mean different Bengali letters keep
// their case; every other capital is folded to lower case before the
// text is split into tokens, so "Desh" and "dEsh" differ but "Bhai" and
// "bhai" do not.
std::string FoldCase(std::string_view input) {
  constexpr std::string_view kCaseSensitive = "aAoOiIuUdDgGjJnNrRsStTyYzZhHxX";
  std::string folded(input);
  for (char &c : folded) {
    if (c >= 'A' && c <= 'Z' && kCaseSensitive.find(c) == std::string_view::npos) {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  return folded;
}

// Splits folded text into the longest recognised key sequences. Two
// sequences are shortened by one letter so a following mark can still
// form: a cluster ending in "r" gives the "r" back when "ri" follows
// (letting "rri" form), and one ending in "T" gives the "T" back when
// "H" follows (letting "TH" form). Unrecognised bytes become
// single-byte tokens and pass through unchanged when rendered.
std::vector<std::string_view> SplitTokens(std::string_view text) {
  std::vector<std::string_view> tokens;
  std::size_t pos = 0;
  while (pos < text.size()) {
    std::size_t length = std::min(kLongestKey, text.size() - pos);
    while (length > 1 && Find(text.substr(pos, length)) == nullptr) {
      --length;
    }
    if (Find(text.substr(pos, length)) != nullptr) {
      const std::string_view candidate = text.substr(pos, length);
      const bool releaseR = length > 2 && candidate.back() == 'r' &&
                            text.substr(pos + length, 2) == "ri" &&
                            Find(candidate.substr(0, length - 1)) != nullptr;
      const bool releaseT = length > 1 && candidate.back() == 'T' && pos + length < text.size() &&
                            text[pos + length] == 'H' &&
                            Find(candidate.substr(0, length - 1)) != nullptr;
      if (releaseR || releaseT) {
        --length;
      }
    }
    tokens.push_back(text.substr(pos, length));
    pos += length;
  }
  return tokens;
}

// The rendering context left behind by the previous token. It decides,
// for instance, whether a vowel becomes a dependent sign, an
// independent letter, or nothing at all.
enum class Context { WordStart, Consonant, Vowel, Symbol, Other };

bool IsClusterLetter(const Entry *entry) {
  // Letters that can head a cluster for the য-ফলা joiner rule. "z" is
  // stored as a phola former but also counts as a plain consonant here.
  return entry != nullptr &&
         (entry->kind == Kind::Consonant || entry->kind == Kind::Conjunct || entry->key == "z");
}

// Renders one backslash-free segment of already auto-corrected text.
std::string RenderSegment(std::string_view input) {
  if (input.empty()) {
    return {};
  }
  const std::string folded = FoldCase(input);
  const std::vector<std::string_view> tokens = SplitTokens(folded);

  std::string out;
  out.reserve(folded.size() * 3);
  Context context = Context::WordStart;

  for (std::size_t i = 0; i < tokens.size(); ++i) {
    const std::string_view token = tokens[i];
    const std::string_view next = i + 1 < tokens.size() ? tokens[i + 1] : std::string_view{};
    const std::string_view previous = i > 0 ? tokens[i - 1] : std::string_view{};

    if (token == " ") {
      out += ' ';
      context = Context::WordStart;
      continue;
    }

    // "w" is ব-ফলা after a consonant or symbol, otherwise it starts a
    // syllable with ও and absorbs a following "a" or "e".
    if (token == "w") {
      if (context == Context::Consonant) {
        out += kHasanta;
        out += Find("w")->text;
        context = Context::Consonant;
      } else if (context == Context::Symbol) {
        out += Find("w")->text;
        context = Context::Consonant;
      } else {
        if (next == "a") {
          out += "\xE0\xA6\x93\xE0\xA7\x9F\xE0\xA6\xBE"; // ওয়া
          ++i;
        } else if (next == "e") {
          out += "\xE0\xA6\x93\xE0\xA7\x9F\xE0\xA7\x87"; // ওয়ে
          ++i;
        } else {
          out += kO;
        }
        context = Context::Vowel;
      }
      continue;
    }

    // A lone "x" is এক্স at the start of a word and ক্স elsewhere.
    if (token == "x") {
      out += context == Context::WordStart
                 ? "\xE0\xA6\x8F\xE0\xA6\x95\xE0\xA7\x8D\xE0\xA6\xB8" // এক্স
                 : "\xE0\xA6\x95\xE0\xA7\x8D\xE0\xA6\xB8";            // ক্স
      context = Context::Consonant;
      continue;
    }

    const Entry *entry = Find(token);
    if (entry == nullptr) {
      out += token;
      context = Context::Other;
      continue;
    }

    switch (entry->kind) {
    case Kind::Rri:
      // ঋ on its own, ৃ after a consonant or when a backtick forces the
      // dependent form.
      out += (next == "`" || context == Context::Consonant) ? kRiSign : kRiIndependent;
      context = Context::Vowel;
      break;

    case Kind::Symbol:
      out += entry->text;
      context = Context::Symbol;
      break;

    case Kind::Digit:
    case Kind::Punctuation:
      out += entry->text;
      context = Context::Other;
      break;

    case Kind::Reph:
      if (context == Context::Consonant) {
        out += kHasanta;
        out += kRa;
        out += kRa;
        context = Context::Consonant;
      } else if (!next.empty() && next != "r" && next != "R" &&
                 (Find(next) == nullptr || Find(next)->kind != Kind::Vowel)) {
        // Reph only forms when another consonant-like token follows.
        out += entry->text;
        context = Context::Other;
      } else {
        out += kRa;
        out += kRa;
        context = Context::Consonant;
      }
      break;

    case Kind::Diacritic:
      out += entry->text;
      // The explicit hasanta forms leave a consonant context behind;
      // explicit kar forms leave a vowel context.
      context =
          (token == ",," || token == ",." || token == ",..") ? Context::Consonant : Context::Vowel;
      break;

    case Kind::Conjunct:
    case Kind::Consonant:
      out += entry->text;
      context = Context::Consonant;
      break;

    case Kind::Phola:
      if (context != Context::Consonant) {
        out += entry->alternate;
      } else if (token == "r") {
        // র-ফলা, but a second র after an existing র-ফলা stays a plain র.
        const std::string raPhola = std::string(kHasanta) + std::string(kRa);
        if (out.size() >= raPhola.size() &&
            std::string_view(out).substr(out.size() - raPhola.size()) == raPhola) {
          out += kRa;
        } else {
          out += raPhola;
        }
      } else {
        // য-ফলা. After a lone "r" that does not itself follow a cluster
        // letter, a joiner keeps the ফলা form visible.
        if (previous == "r") {
          const std::string_view beforeRa = i >= 2 ? tokens[i - 2] : std::string_view{};
          const bool headedByCluster = IsClusterLetter(Find(beforeRa)) && beforeRa != "r" &&
                                       beforeRa != "y" && beforeRa != "w" && beforeRa != "x";
          if (!headedByCluster) {
            out += kJoiner;
          }
        }
        out += kHasanta;
        out += entry->text;
      }
      context = Context::Consonant;
      break;

    case Kind::Vowel:
      if (context == Context::Consonant) {
        out += entry->alternate; // dependent sign; empty for "o"
      } else if (context == Context::Vowel && token == "o") {
        out += kO;
      } else {
        out += entry->text;
      }
      context = Context::Vowel;
      break;
    }
  }

  return unicode::NormalizeConsecutiveKarsUtf8(out);
}

} // namespace

std::string BornoPhonetic::Convert(std::string_view input, const AutoCorrectDictionary *dict,
                                   bool autoCorrectEnabled) const {
  std::string result;
  std::string pending(input);

  // Each pass auto-corrects the remaining text, then looks for the
  // first backslash run. The run length decides how the text before it
  // is emitted: a single backslash converts it and stays visible, two
  // keep it literal, and longer runs alternate between the two while
  // shedding half of the backslashes into the output. Whatever follows
  // the run is processed again from the top, auto-correct included.
  while (!pending.empty()) {
    std::string corrected;
    if (dict != nullptr && dict->ResolveAutoCorrect(pending, corrected, autoCorrectEnabled)) {
      result += corrected;
      return result;
    }
    if (dict == nullptr) {
      corrected = pending;
    }

    const std::size_t runStart = corrected.find('\\');
    if (runStart == std::string::npos) {
      result += RenderSegment(corrected);
      return result;
    }
    std::size_t runEnd = runStart;
    while (runEnd < corrected.size() && corrected[runEnd] == '\\') {
      ++runEnd;
    }
    const std::size_t runLength = runEnd - runStart;
    const std::string_view head = std::string_view(corrected).substr(0, runStart);

    if (runLength == 1) {
      result += RenderSegment(head);
      result += '\\';
    } else if (runLength == 2) {
      result += head;
    } else if (runLength % 2 == 1) {
      result += head;
      result.append((runLength - 1) / 2, '\\');
    } else {
      result += RenderSegment(head);
      result.append(runLength / 2, '\\');
    }
    pending = corrected.substr(runEnd);
  }
  return result;
}

} // namespace suborno::engine
