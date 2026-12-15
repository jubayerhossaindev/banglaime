// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF BornoPhonetic.hpp (Copyright (C) 2026 Jayed Ahsan Saad)

#include "BornoPhonetic.h"
#include "Unicode.h"

namespace suborno::engine {

namespace {
constexpr std::string_view kHoshonto = "\xE0\xA7\x8D"; // ্
constexpr std::string_view kZwj = "\xE2\x80\x8D";      // U+200D
constexpr std::string_view kZwnj = "\xE2\x80\x8C";     // U+200C
} // namespace

BornoPhonetic::BornoPhonetic() {
  InitMaps();
  InitializeGlobalKeys();
}

std::string BornoPhonetic::Convert(std::string_view input, const AutoCorrectDictionary *dict,
                                   bool autoCorrectEnabled) const {
  return Parse(input, dict, autoCorrectEnabled);
}

std::string BornoPhonetic::Parse(std::string_view input, const AutoCorrectDictionary *dict,
                                 bool autoCorrectEnabled) const {
  if (input.empty()) {
    return "";
  }

  std::string fixed;
  if (dict != nullptr && dict->ResolveAutoCorrect(input, fixed, autoCorrectEnabled)) {
    return fixed;
  }
  if (dict == nullptr) {
    fixed.assign(input);
  }

  const size_t pos = fixed.find('\\');
  if (pos != std::string::npos) {
    size_t k = 0;
    while (pos + k < fixed.size() && fixed[pos + k] == '\\') {
      ++k;
    }
    std::string_view fixedView(fixed);
    std::string_view left_text = fixedView.substr(0, pos);
    std::string_view right_text = fixedView.substr(pos + k);

    std::string out;
    if (k == 1) {
      out = ParseSegment(left_text) + "\\";
    } else if (k == 2) {
      out = std::string(left_text);
    } else if (k == 3) {
      out = std::string(left_text) + "\\";
    } else if (k == 4) {
      out = ParseSegment(left_text) + "\\\\";
    } else if (k % 2 == 1) {
      out = std::string(left_text) + std::string((k - 1) / 2, '\\');
    } else {
      out = ParseSegment(left_text) + std::string(k / 2, '\\');
    }

    if (!right_text.empty()) {
      out += Parse(right_text, dict, autoCorrectEnabled);
    }
    return out;
  }

  return ParseSegment(fixed);
}

std::string BornoPhonetic::ParseSegment(std::string_view input) const {
  if (input.empty()) {
    return "";
  }

  const std::string corrected_input = CaseHandle(input);
  const std::vector<std::string> tokens = Tokenize(corrected_input);

  std::string output_str;
  output_str.reserve(corrected_input.length() * 3);

  enum class PrevTokenType { StartOfWord, Consonant, Vowel, Symbol, Other };
  PrevTokenType last_token_type = PrevTokenType::StartOfWord;

  for (size_t i = 0; i < tokens.size(); ++i) {
    const std::string &token = tokens[i];

    if (token == " ") {
      output_str += " ";
      last_token_type = PrevTokenType::StartOfWord;
      continue;
    }

    if (token == "w") {
      if (last_token_type == PrevTokenType::Consonant) {
        output_str += kHoshonto;
        output_str += phola_map_.at("w");
        last_token_type = PrevTokenType::Consonant;
      } else if (last_token_type == PrevTokenType::Symbol) {
        output_str += phola_map_.at("w");
        last_token_type = PrevTokenType::Consonant;
      } else {
        if (i + 1 < tokens.size() && tokens[i + 1] == "a") {
          output_str += "\xE0\xA6\x93\xE0\xA7\x9F\xE0\xA6\xBE"; // ওয়া
          ++i;
        } else if (i + 1 < tokens.size() && tokens[i + 1] == "e") {
          output_str += "\xE0\xA6\x93\xE0\xA7\x9F\xE0\xA7\x87"; // ওয়ে
          ++i;
        } else {
          output_str += "\xE0\xA6\x93"; // ও
        }
        last_token_type = PrevTokenType::Vowel;
      }
      continue;
    }

    if (token == "x") {
      if (last_token_type == PrevTokenType::StartOfWord) {
        output_str += "\xE0\xA6\x8F\xE0\xA6\x95\xE0\xA7\x8D\xE0\xA6\xB8"; // এক্স
      } else {
        output_str += "\xE0\xA6\x95\xE0\xA7\x8D\xE0\xA6\xB8"; // ক্স
      }
      last_token_type = PrevTokenType::Consonant;
      continue;
    }

    if (token == "rri") {
      const bool next_is_backtick = (i + 1 < tokens.size() && tokens[i + 1] == "`");
      if (next_is_backtick) {
        output_str += "\xE0\xA7\x83"; // ৃ
      } else if (last_token_type != PrevTokenType::Consonant ||
                 last_token_type == PrevTokenType::StartOfWord) {
        output_str += "\xE0\xA6\x8B"; // ঋ
      } else {
        output_str += "\xE0\xA7\x83"; // ৃ
      }
      last_token_type = PrevTokenType::Vowel;
      continue;
    }

    if (auto it = symbol_map_.find(token); it != symbol_map_.end()) {
      output_str += it->second;
      last_token_type = PrevTokenType::Symbol;
      continue;
    }
    if (auto it = digits_map_.find(token); it != digits_map_.end()) {
      output_str += it->second;
      last_token_type = PrevTokenType::Other;
      continue;
    }
    if (auto it = punctuations_map_.find(token); it != punctuations_map_.end()) {
      output_str += it->second;
      last_token_type = PrevTokenType::Other;
      continue;
    }
    if (auto it = reph_map_.find(token); it != reph_map_.end()) {
      if (last_token_type == PrevTokenType::Consonant) {
        output_str += kHoshonto;
        output_str += consonants_map_.at("r");
        output_str += consonants_map_.at("r");
        last_token_type = PrevTokenType::Consonant;
      } else {
        bool cond_reph = false;
        if (i + 1 < tokens.size()) {
          const std::string &next_token = tokens[i + 1];
          const bool next_is_vowel = (initial_map_.count(next_token) != 0);
          if (!next_is_vowel && next_token != "r" && next_token != "R") {
            cond_reph = true;
          }
        }
        if (cond_reph) {
          output_str += it->second;
          last_token_type = PrevTokenType::Other;
        } else {
          output_str += "\xE0\xA6\xB0\xE0\xA6\xB0"; // রর
          last_token_type = PrevTokenType::Consonant;
        }
      }
      continue;
    }
    if (auto it = diacritics_map_.find(token); it != diacritics_map_.end()) {
      output_str += it->second;
      if (token == ",," || token == ",." || token == ",..") {
        last_token_type = PrevTokenType::Consonant;
      } else {
        last_token_type = PrevTokenType::Vowel;
      }
      continue;
    }
    if (auto it = conjuncts_map_.find(token); it != conjuncts_map_.end()) {
      output_str += it->second;
      last_token_type = PrevTokenType::Consonant;
      continue;
    }
    if (auto it = phola_map_.find(token); it != phola_map_.end()) {
      if (last_token_type == PrevTokenType::Consonant) {
        if (token == "y" || token == "z" || token == "Z") {
          const bool prev_is_r = (i > 0 && tokens[i - 1] == "r");
          if (prev_is_r) {
            bool prev2_is_special_consonant = false;
            if (i >= 2) {
              const std::string &prev2_token = tokens[i - 2];
              if ((consonants_map_.count(prev2_token) || conjuncts_map_.count(prev2_token)) &&
                  prev2_token != "r" && prev2_token != "y" && prev2_token != "w" &&
                  prev2_token != "x") {
                prev2_is_special_consonant = true;
              }
            }
            if (!prev2_is_special_consonant) {
              output_str += kZwj;
            }
            output_str += kHoshonto;
            output_str += it->second;
          } else {
            output_str += kHoshonto;
            output_str += it->second;
          }
        } else if (token == "r") {
          const std::string ra_phola = std::string(kHoshonto) + it->second;
          if (output_str.size() >= ra_phola.size() &&
              output_str.compare(output_str.size() - ra_phola.size(), ra_phola.size(), ra_phola) ==
                  0) {
            output_str += consonants_map_.at("r");
          } else {
            output_str += ra_phola;
          }
        } else {
          output_str += kHoshonto;
          output_str += it->second;
        }
      } else {
        if (token == "r")
          output_str += consonants_map_.at("r");
        else if (token == "R")
          output_str += consonants_map_.at("R");
        else if (token == "y" || token == "Y")
          output_str += consonants_map_.at("y");
        else if (token == "z" || token == "Z")
          output_str += consonants_map_.at("z");
      }
      last_token_type = PrevTokenType::Consonant;
      continue;
    }
    if (auto it = consonants_map_.find(token); it != consonants_map_.end()) {
      output_str += it->second;
      last_token_type = PrevTokenType::Consonant;
      continue;
    }
    if (auto it = initial_map_.find(token); it != initial_map_.end()) {
      if (last_token_type == PrevTokenType::Consonant) {
        if (token != "o") {
          if (auto vit = vowel_signs_map_.find(token); vit != vowel_signs_map_.end()) {
            output_str += vit->second;
          }
        }
      } else if (last_token_type == PrevTokenType::Vowel) {
        if (token == "o") {
          output_str += "\xE0\xA6\x93"; // ও
        } else {
          if (auto ait = after_vowel_map_.find(token); ait != after_vowel_map_.end()) {
            output_str += ait->second;
          }
        }
      } else {
        output_str += it->second;
      }
      last_token_type = PrevTokenType::Vowel;
      continue;
    }

    output_str += token;
    last_token_type = PrevTokenType::Other;
  }

  return unicode::NormalizeConsecutiveKarsUtf8(output_str);
}

void BornoPhonetic::InitMaps() {
  symbol_map_ = {{"ng", "ং"}, {"TH", "ৎ"}, {"X", "ৎ"}, {"t``", "ৎ"}, {"xx", "ঁ"}, {"::", "ঃ"}};
  initial_map_ = {{"a", "আ"}, {"A", "আ"}, {"i", "ই"}, {"I", "ঈ"}, {"u", "উ"},  {"U", "ঊ"},
                  {"e", "এ"}, {"E", "এ"}, {"o", "অ"}, {"O", "ও"}, {"OI", "ঐ"}, {"OU", "ঔ"}};
  after_vowel_map_ = initial_map_;
  vowel_signs_map_ = {{"a", "া"}, {"A", "া"}, {"i", "ি"}, {"I", "ী"}, {"u", "ু"},   {"U", "ূ"},
                      {"e", "ে"}, {"E", "ে"}, {"o", ""},  {"O", "ো"}, {"OI", "ৈ"}, {"OU", "ৌ"}};
  consonants_map_ = {{"k", "ক"},  {"kh", "খ"}, {"g", "গ"},  {"G", "গ"},  {"gh", "ঘ"}, {"Gh", "ঘ"},
                     {"Ng", "ঙ"}, {"NG", "ঞ"}, {"c", "চ"},  {"ch", "ছ"}, {"j", "জ"},  {"J", "জ"},
                     {"jh", "ঝ"}, {"t", "ত"},  {"th", "থ"}, {"T", "ট"},  {"Th", "ঠ"}, {"d", "দ"},
                     {"dh", "ধ"}, {"D", "ড"},  {"Dh", "ঢ"}, {"n", "ন"},  {"N", "ণ"},  {"p", "প"},
                     {"ph", "ফ"}, {"f", "ফ"},  {"b", "ব"},  {"bh", "ভ"}, {"v", "ভ"},  {"m", "ম"},
                     {"z", "য"},  {"y", "য়"},  {"Y", "য়"},  {"r", "র"},  {"R", "ড়"},  {"Rh", "ঢ়"},
                     {"l", "ল"},  {"s", "স"},  {"S", "শ"},  {"sh", "শ"}, {"Sh", "ষ"}, {"SH", "ষ"},
                     {"h", "হ"},  {"H", "হ"},  {"q", "ক"},  {"x", "ক্স"}};
  conjuncts_map_ = {
      {"kkhN", "ক্ষ্ণ"}, {"kShN", "ক্ষ্ণ"},  {"kkhm", "ক্ষ্ম"},  {"kShm", "ক্ষ্ম"}, {"kxN", "ক্ষ্ণ"},
      {"kxm", "ক্ষ্ম"},  {"kkh", "ক্ষ"},    {"kSh", "ক্ষ"},    {"ksh", "ক্শ"},   {"kx", "ক্ষ"},
      {"kk", "ক্ক"},    {"kT", "ক্ট"},     {"kt", "ক্ত"},     {"km", "ক্ম"},    {"kl", "ক্ল"},
      {"ks", "ক্স"},    {"ghn", "ঘ্ন"},    {"Ghn", "ঘ্ন"},    {"gdh", "গ্ধ"},   {"Gdh", "গ্ধ"},
      {"gN", "গ্ণ"},    {"GN", "গ্ণ"},     {"gn", "গ্ন"},     {"Gn", "গ্ন"},    {"gm", "গ্ম"},
      {"Gm", "গ্ম"},    {"gl", "গ্ল"},     {"Gl", "গ্ল"},     {"gg", "জ্ঞ"},    {"GG", "জ্ঞ"},
      {"Gg", "জ্ঞ"},    {"gG", "জ্ঞ"},     {"nch", "ঞ্ছ"},    {"njh", "ঞ্ঝ"},   {"ndh", "ন্ধ"},
      {"nTh", "ন্ঠ"},   {"nth", "ন্থ"},    {"nj", "ঞ্জ"},     {"nn", "ন্ন"},    {"nm", "ন্ম"},
      {"nd", "ন্দ"},    {"nT", "ন্ট"},     {"nD", "ন্ড"},     {"nt", "ন্ত"},    {"ns", "ন্স"},
      {"nc", "ঞ্চ"},    {"NgkSh", "ঙ্ক্ষ"}, {"Ngkkh", "ঙ্ক্ষ"}, {"NGch", "ঞ্ছ"},  {"Nggh", "ঙ্ঘ"},
      {"Ngkh", "ঙ্খ"},  {"NGjh", "ঞ্ঝ"},   {"ngOI", "ঙ্গৈ"},  {"ngOU", "ঙ্গৌ"}, {"Ngkx", "ঙ্ক্ষ"},
      {"NGc", "ঞ্চ"},   {"ngh", "ঙ্ঘ"},    {"ngH", "ংহ"},    {"Ngk", "ঙ্ক"},   {"Ngx", "ঙ্ক্ষ"},
      {"Ngg", "ঙ্গ"},   {"Ngm", "ঙ্ম"},    {"NGj", "ঞ্জ"},    {"NTh", "ণ্ঠ"},   {"nkh", "ঙ্খ"},
      {"ngo", "ঙ্গ"},   {"nga", "ঙ্গা"},   {"ngi", "ঙ্গি"},   {"ngI", "ঙ্গী"},  {"ngu", "ঙ্গু"},
      {"ngU", "ঙ্গূ"},   {"nge", "ঙ্গে"},   {"ngO", "ঙ্গো"},   {"NDh", "ণ্ঢ"},   {"nsh", "নশ"},
      {"Ngr", "ঙ্র"},   {"NGr", "ঞ্র"},    {"Ng", "ঙ"},      {"NG", "ঞ"},     {"nk", "ঙ্ক"},
      {"NN", "ণ্ণ"},    {"Nn", "ণ্ণ"},     {"Nm", "ণ্ম"},     {"NT", "ণ্ট"},    {"ND", "ণ্ড"},
      {"cNG", "চ্ঞ"},   {"cch", "চ্ছ"},    {"cc", "চ্চ"},     {"jjh", "জ্ঝ"},   {"jNG", "জ্ঞ"},
      {"jj", "জ্জ"},    {"tth", "ত্থ"},    {"tn", "ত্ন"},     {"tm", "ত্ম"},    {"tt", "ত্ত"},
      {"TT", "ট্ট"},    {"Tm", "ট্ম"},     {"dhn", "ধ্ন"},    {"dhm", "ধ্ম"},   {"dgh", "দ্ঘ"},
      {"ddh", "দ্ধ"},   {"dbh", "দ্ভ"},    {"dv", "দ্ভ"},     {"dm", "দ্ম"},    {"dg", "দ্গ"},
      {"dd", "দ্দ"},    {"DD", "ড্ড"},     {"phl", "ফ্ল"},    {"pT", "প্ট"},    {"pt", "প্ত"},
      {"pn", "প্ন"},    {"pp", "প্প"},     {"pl", "প্ল"},     {"ps", "প্স"},    {"fl", "ফ্ল"},
      {"bdh", "ব্ধ"},   {"bhl", "ভ্ল"},    {"bj", "ব্জ"},     {"bd", "ব্দ"},    {"bb", "ব্ব"},
      {"bl", "ব্ল"},    {"vl", "ভ্ল"},     {"mth", "ম্থ"},    {"mph", "ম্ফ"},   {"mbh", "ম্ভ"},
      {"mpl", "মপ্ল"},  {"mn", "ম্ন"},     {"mp", "ম্প"},     {"mv", "ম্ভ"},    {"mm", "ম্ম"},
      {"ml", "ম্ল"},    {"mb", "ম্ব"},     {"mf", "ম্ফ"},     {"Rg", "ড়্গ"},    {"oZ", "অ্য"},
      {"lbh", "ল্ভ"},   {"ldh", "ল্ধ"},    {"lkh", "ল্খ"},    {"lgh", "ল্ঘ"},   {"lph", "ল্ফ"},
      {"lk", "ল্ক"},    {"lg", "ল্গ"},     {"lT", "ল্ট"},     {"lD", "ল্ড"},    {"lp", "ল্প"},
      {"lv", "ল্ভ"},    {"lm", "ল্ম"},     {"ll", "ল্ল"},     {"lb", "ল্ব"},    {"shch", "শ্ছ"},
      {"Sch", "শ্ছ"},   {"skl", "স্ক্ল"},   {"skh", "স্খ"},    {"sth", "স্থ"},   {"sph", "স্ফ"},
      {"shc", "শ্চ"},   {"sht", "শ্ত"},    {"shn", "শ্ন"},    {"shm", "শ্ম"},   {"spl", "স্প্ল"},
      {"shl", "শ্ল"},   {"sk", "স্ক"},     {"Sc", "শ্চ"},     {"sT", "স্ট"},    {"st", "স্ত"},
      {"sn", "স্ন"},    {"sp", "স্প"},     {"sf", "স্ফ"},     {"sm", "স্ম"},    {"sl", "স্ল"},
      {"ShTh", "ষ্ঠ"},  {"Shph", "ষ্ফ"},   {"Shk", "ষ্ক"},    {"ShT", "ষ্ট"},   {"ShN", "ষ্ণ"},
      {"Shp", "ষ্প"},   {"Shf", "ষ্ফ"},    {"Shm", "ষ্ম"},    {"SHTh", "ষ্ঠ"},  {"SHph", "ষ্ফ"},
      {"SHk", "ষ্ক"},   {"SHT", "ষ্ট"},    {"SHN", "ষ্ণ"},    {"SHp", "ষ্প"},   {"SHf", "ষ্ফ"},
      {"SHm", "ষ্ম"},   {"Sn", "শ্ন"},     {"Sm", "শ্ম"},     {"Sl", "শ্ল"},    {"hN", "হ্ণ"},
      {"hn", "হ্ন"},    {"hm", "হ্ম"},     {"hl", "হ্ল"}};
  diacritics_map_ = {{"^`", "^"},
                     {":`", ":"},
                     {",,", std::string(kHoshonto)},
                     {",.", std::string(kHoshonto) + std::string(kZwnj)},
                     {",..", std::string(kHoshonto) + std::string(kZwj)},
                     {"a`", "া"},
                     {"i`", "ি"},
                     {"I`", "ী"},
                     {"u`", "ু"},
                     {"U`", "ূ"},
                     {"e`", "ে"},
                     {"o`", ""},
                     {"O`", "ো"},
                     {"OI`", "ৈ"},
                     {"OU`", "ৌ"},
                     {"rri`", "ৃ"},
                     {"./", "়"}};
  punctuations_map_ = {{"`", ""},   {"``", "`"}, {".", "।"}, {"..", "।।"}, {"...", "..."},
                       {"$$", "$"}, {",", ","},  {"$", "৳"}, {"$%", "₹"}};
  phola_map_ = {{"y", "য"}, {"z", "য"}, {"Z", "য"}, {"r", "র"}, {"w", "ব"}};
  reph_map_ = {{"rr", "র্"}};
  digits_map_ = {{".1", ".১"}, {".2", ".২"}, {".3", ".৩"}, {".4", ".৪"}, {".5", ".৫"},
                 {".6", ".৬"}, {".7", ".৭"}, {".8", ".৮"}, {".9", ".৯"}, {".0", ".০"},
                 {"1", "১"},   {"2", "২"},   {"3", "৩"},   {"4", "৪"},   {"5", "৫"},
                 {"6", "৬"},   {"7", "৭"},   {"8", "৮"},   {"9", "৯"},   {"0", "০"}};
}

void BornoPhonetic::InitializeGlobalKeys() {
  auto addMap = [&](const auto &m) {
    for (const auto &[k, _] : m) {
      global_keys_set_.insert(k);
      if (k.length() > max_token_length_) {
        max_token_length_ = k.length();
      }
    }
  };
  addMap(symbol_map_);
  addMap(initial_map_);
  addMap(after_vowel_map_);
  addMap(vowel_signs_map_);
  addMap(consonants_map_);
  addMap(conjuncts_map_);
  addMap(diacritics_map_);
  addMap(punctuations_map_);
  addMap(phola_map_);
  addMap(reph_map_);
  addMap(digits_map_);
  global_keys_set_.insert("rri");
  if (max_token_length_ < 3)
    max_token_length_ = 3;
}

std::vector<std::string> BornoPhonetic::Tokenize(std::string_view sv) const {
  std::vector<std::string> tokens;
  if (sv.empty())
    return tokens;

  size_t i = 0;
  while (i < sv.length()) {
    bool matched = false;
    for (size_t l = max_token_length_; l > 0; --l) {
      if (i + l <= sv.length()) {
        std::string_view segment = sv.substr(i, l);
        if (global_keys_set_.find(segment) != global_keys_set_.end()) {
          if (l > 2 && segment.back() == 'r' && i + l + 2 <= sv.length() && sv[i + l] == 'r' &&
              sv[i + l + 1] == 'i') {
            std::string_view shorter = sv.substr(i, l - 1);
            if (global_keys_set_.find(shorter) != global_keys_set_.end()) {
              tokens.emplace_back(shorter);
              i += l - 1;
              matched = true;
              break;
            }
          }
          if (l > 1 && segment.back() == 'T' && i + l < sv.length() && sv[i + l] == 'H') {
            std::string_view shorter = sv.substr(i, l - 1);
            if (global_keys_set_.find(shorter) != global_keys_set_.end()) {
              tokens.emplace_back(shorter);
              i += l - 1;
              matched = true;
              break;
            }
          }
          tokens.emplace_back(segment);
          i += l;
          matched = true;
          break;
        }
      }
    }
    if (!matched) {
      tokens.emplace_back(sv.substr(i, 1));
      ++i;
    }
  }
  return tokens;
}

std::string BornoPhonetic::CaseHandle(std::string_view in) const {
  std::string s(in);
  for (char &c : s) {
    if (!((c == 'a') || (c == 'A') || (c == 'o') || (c == 'O') || (c == 'i') || (c == 'I') ||
          (c == 'u') || (c == 'U') || (c == 'd') || (c == 'D') || (c == 'g') || (c == 'G') ||
          (c == 'j') || (c == 'J') || (c == 'n') || (c == 'N') || (c == 'r') || (c == 'R') ||
          (c == 's') || (c == 'S') || (c == 't') || (c == 'T') || (c == 'y') || (c == 'Y') ||
          (c == 'z') || (c == 'Z') || (c == 'h') || (c == 'H') || (c == 'x') || (c == 'X'))) {
      if (c >= 'A' && c <= 'Z') {
        c = static_cast<char>(c + 32);
      }
    }
  }
  return s;
}

} // namespace suborno::engine
