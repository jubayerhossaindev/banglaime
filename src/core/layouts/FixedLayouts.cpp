// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF National & Probhat layouts (Copyright (C) 2026 Jayed Ahsan Saad)

#include "FixedLayouts.h"
#include "Unicode.h"

#include <unordered_map>
#include <vector>

namespace suborno::engine {

namespace {

using unicode::IsBengaliConsonant;
using unicode::IsBengaliKarSign;
using unicode::kBengaliHasanta;

// Match longest Bengali consonant cluster starting at idx: C (্ C)*
// Returns the end index (exclusive) of the cluster, or idx if not a consonant.
size_t MatchConsonantCluster(const std::u32string &u32, size_t idx) {
  if (idx >= u32.size() || !IsBengaliConsonant(u32[idx])) {
    return idx;
  }
  size_t end = idx + 1;
  while (end + 1 < u32.size() && u32[end] == kBengaliHasanta && IsBengaliConsonant(u32[end + 1])) {
    end += 2;
  }
  return end;
}

// Match longest Bengali consonant cluster ENDING at endIdx (exclusive): (C ্)* C
// Returns start index of the cluster, or endIdx if char before endIdx is not a consonant.
size_t MatchConsonantClusterBackward(const std::u32string &u32, size_t endIdx) {
  if (endIdx == 0 || !IsBengaliConsonant(u32[endIdx - 1])) {
    return endIdx;
  }
  size_t start = endIdx - 1;
  while (start >= 2 && u32[start - 1] == kBengaliHasanta && IsBengaliConsonant(u32[start - 2])) {
    start -= 2;
  }
  return start;
}

// Synthesize composite kars: ে + া -> ো, ে + ৗ -> ৌ
// Synthesize composite kars only when they belong to a Bengali consonant
// cluster. The upstream rules preserve standalone ো and ৌ as separate signs.
void NormalizeCompositeKars(std::u32string &u32) {
  std::u32string out;
  out.reserve(u32.size());
  for (size_t i = 0; i < u32.size(); ++i) {
    if (i + 1 < u32.size() && u32[i] == U'\u09C7') {
      const bool hasClusterBefore =
          MatchConsonantClusterBackward(u32, i) < i;
      const size_t clusterAfterEnd = MatchConsonantCluster(u32, i + 1);
      const bool hasClusterAfter =
          clusterAfterEnd > i + 1 && clusterAfterEnd < u32.size() &&
          (u32[clusterAfterEnd] == U'\u09BE' ||
           u32[clusterAfterEnd] == U'\u09D7');
      if (hasClusterBefore || hasClusterAfter) {
        if (u32[i + 1] == U'\u09BE') {
          out.push_back(U'\u09CB'); // ো
          ++i;
          continue;
        }
        if (u32[i + 1] == U'\u09D7') {
          out.push_back(U'\u09CC'); // ৌ
          ++i;
          continue;
        }
      }
    }
    out.push_back(u32[i]);
  }
  u32.swap(out);
}

// Reorder kar before phala: [kar] + (্র | ্য) -> (্র | ্য) + [kar]
void ReorderPhalaAfterKar(std::u32string &u32) {
  size_t i = 0;
  while (i + 2 < u32.size()) {
    if (IsBengaliKarSign(u32[i]) && u32[i + 1] == kBengaliHasanta &&
        (u32[i + 2] == unicode::kBengaliRa || u32[i + 2] == unicode::kBengaliYa)) {
      const char32_t kar = u32[i];
      u32[i] = kBengaliHasanta;
      u32[i + 1] = u32[i + 2];
      u32[i + 2] = kar;
      i += 3;
    } else {
      ++i;
    }
  }
}

struct RulePair {
  std::string_view key;
  std::u32string_view value;
};

std::u32string
ApplyLongestMatchRules(std::string_view asciiInput,
                       const std::unordered_map<std::string_view, std::u32string_view> &rules,
                       size_t maxKeyLen) {
  std::u32string out;
  out.reserve(asciiInput.size());
  size_t i = 0;
  while (i < asciiInput.size()) {
    bool matched = false;
    const size_t limit = std::min(maxKeyLen, asciiInput.size() - i);
    for (size_t len = limit; len > 0; --len) {
      auto it = rules.find(asciiInput.substr(i, len));
      if (it != rules.end()) {
        out.append(it->second);
        i += len;
        matched = true;
        break;
      }
    }
    if (!matched) {
      out.push_back(static_cast<unsigned char>(asciiInput[i]));
      ++i;
    }
  }
  return out;
}

const std::unordered_map<std::string_view, std::u32string_view> &GetNationalMap() {
  static const std::unordered_map<std::string_view, std::u32string_view> kMap = {
      {"\"", U"`"},        {"~", U"“"},        {"$", U"৳"},
      {"&", U"ঁ"},          {"1", U"১"},        {"2", U"২"},
      {"3", U"৩"},         {"4", U"৪"},        {"5", U"৫"},
      {"6", U"৬"},         {"7", U"৭"},        {"8", U"৮"},
      {"9", U"৯"},         {"0", U"০"},        {"\\", U"ৎ"},
      {"|", U"ঃ"},         {"g~", U"~\u200C"}, {"gg", U"্\u200C"},
      {"vZ", U"র\u200D্য"}, {"g1", U"৴"},       {"g!", U"ঀ"},
      {"g2", U"৵"},        {"g3", U"৶"},       {"g#", U"ঽ"},
      {"g4", U"৷"},        {"g$", U"৲"},       {"g5", U"৸"},
      {"g%", U"ৄ"},         {"g6", U"ৠ"},       {"g^", U"ৠ"},
      {"g7", U"৺"},        {"g&", U"ৼ"},       {"g8", U"ৡ"},
      {"g*", U"ৣ"},         {"g9", U"ঌ"},       {"g(", U"ৢ"},
      {"g0", U"৹"},        {"g)", U"৽"},       {"g-", U"×"},
      {"g_", U"÷"},        {"gG", U"॥"},       {"g,", U"ৰ"},
      {"g.", U"ৱ"},        {"gf", U"আ"},       {"gs", U"উ"},
      {"gx", U"ো"},        {"gX", U"ঔ"},       {"gc", U"এ"},
      {"gC", U"ঐ"},        {"ga", U"ঋ"},       {"gS", U"ঊ"},
      {"gd", U"ই"},        {"gD", U"ঈ"},       {"Ff", U"আ"},
      {"F", U"অ"},         {"q", U"ঙ"},        {"Q", U"ং"},
      {"w", U"য"},         {"W", U"য়"},        {"e", U"ড"},
      {"E", U"ঢ"},         {"r", U"প"},        {"R", U"ফ"},
      {"t", U"ট"},         {"T", U"ঠ"},        {"y", U"চ"},
      {"Y", U"ছ"},         {"u", U"জ"},        {"U", U"ঝ"},
      {"i", U"হ"},         {"I", U"ঞ"},        {"o", U"গ"},
      {"O", U"ঘ"},         {"p", U"ড়"},        {"P", U"ঢ়"},
      {"h", U"ব"},         {"H", U"ভ"},        {"j", U"ক"},
      {"J", U"খ"},         {"k", U"ত"},        {"K", U"থ"},
      {"l", U"দ"},         {"L", U"ধ"},        {"v", U"র"},
      {"V", U"ল"},         {"b", U"ন"},        {"B", U"ণ"},
      {"n", U"স"},         {"N", U"ষ"},        {"m", U"ম"},
      {"M", U"শ"},         {"sz", U"্রু"},       {"Sz", U"্রূ"},
      {"z", U"্র"},         {"SZ", U"্যূ"},       {"sZ", U"্যু"},
      {"Z", U"্য"},         {"G", U"।"},        {"g", U"্"},
      {"A", U"\uE001"}, // Sentinel for post-base Reph marker (moved before cluster)
      {"a", U"ৃ"},          {"s", U"ু"},         {"S", U"ূ"},
      {"D", U"ী"},         {"x", U"ও"},        {"X", U"ৗ"},
      {"f", U"া"},         {"c", U"ে"},        {"C", U"ৈ"},
      {"d", U"ি"},
  };
  return kMap;
}

const std::unordered_map<std::string_view, std::u32string_view> &GetProbhatMap() {
  static const std::unordered_map<std::string_view, std::u32string_view> kMap = {
      {"\"", U"”"}, {"~", U"“"},  {"$", U"৳"},  {"&", U"ঁ"},       {"1", U"১"},  {"2", U"২"},
      {"3", U"৩"},  {"4", U"৪"},  {"5", U"৫"},  {"6", U"৬"},      {"7", U"৭"},  {"8", U"৮"},
      {"9", U"৯"},  {"0", U"০"},  {"/a", U"আ"}, {"/u", U"উ"},     {"/o", U"ও"}, {"/}", U"ঔ"},
      {"/[", U"এ"}, {"/{", U"ঐ"}, {"/,", U"ঋ"}, {"/w", U"ঊ"},     {"/e", U"ঈ"}, {"/i", U"ই"},
      {"Aa", U"আ"}, {"A", U"অ"},  {"q", U"দ"},  {"Q", U"ধ"},      {"w", U"ূ"},   {"W", U"ঊ"},
      {"e", U"ী"},  {"E", U"ঈ"},  {"r", U"র"},  {"R", U"ড়"},      {"t", U"ট"},  {"T", U"ঠ"},
      {"y", U"এ"},  {"Y", U"ঐ"},  {"u", U"ু"},   {"U", U"উ"},      {"I", U"ই"},  {"o", U"ও"},
      {"O", U"ঔ"},  {"p", U"প"},  {"P", U"ফ"},  {"h", U"হ"},      {"H", U"ঃ"},  {"j", U"জ"},
      {"J", U"ঝ"},  {"k", U"ক"},  {"K", U"খ"},  {"l", U"ল"},      {"L", U"ং"},  {"v", U"আ"},
      {"V", U"ঋ"},  {"b", U"ব"},  {"B", U"ভ"},  {"n", U"ন"},      {"N", U"ণ"},  {"m", U"ম"},
      {"M", U"ঙ"},  {"z", U"য়"},  {"Z", U"য"},  {"G", U"ঘ"},      {"g", U"গ"},  {"/", U"্"},
      {"f", U"ত"},  {"a", U"া"},  {"s", U"স"},  {"S", U"ষ"},      {"d", U"ঢ"},  {"D", U"ী"},
      {"x", U"শ"},  {"X", U"ঢ়"},  {"]", U"ো"},  {"}", U"ৌ"},      {"c", U"চ"},  {"C", U"ছ"},
      {"[", U"ে"},  {"{", U"ৈ"},  {"i", U"ি"},  {"|", U"\uE001"}, // Sentinel for post-base Reph
                                                                  // marker
  };
  return kMap;
}

// Moves Traditional pre-base kars (ি, ে, ৈ) placed BEFORE a consonant cluster to AFTER it.
void ApplyTraditionalPreBaseKarReordering(std::u32string &u32) {
  std::u32string out;
  out.reserve(u32.size());
  size_t i = 0;
  while (i < u32.size()) {
    const char32_t c = u32[i];
    if ((c == U'\u09BF' || c == U'\u09C7' || c == U'\u09C8') && i + 1 < u32.size() &&
        IsBengaliConsonant(u32[i + 1])) {
      const size_t clusterEnd = MatchConsonantCluster(u32, i + 1);
      // Append consonant cluster
      out.append(u32, i + 1, clusterEnd - (i + 1));
      // Check if Traditional composite ো (ে + cluster + া) or ৌ (ে + cluster + ৗ)
      if (c == U'\u09C7' && clusterEnd < u32.size() && u32[clusterEnd] == U'\u09BE') {
        out.push_back(U'\u09CB'); // ো
        i = clusterEnd + 1;
        continue;
      }
      if (c == U'\u09C7' && clusterEnd < u32.size() && u32[clusterEnd] == U'\u09D7') {
        out.push_back(U'\u09CC'); // ৌ
        i = clusterEnd + 1;
        continue;
      }
      out.push_back(c);
      i = clusterEnd;
    } else {
      out.push_back(c);
      ++i;
    }
  }
  u32.swap(out);
}

// Moves Reph sentinel (U+E001) placed after consonant cluster (and optional kar) to BEFORE cluster.
// Upstream Probhat processes the reph regex before some consonant mappings.
// Therefore a reph marker after a key mapped later (for example c -> চ) remains
// a suffix, while a marker after an already-mapped consonant is moved before it.
bool IsEarlyProbhatRephKey(char key) {
  constexpr std::string_view kEarlyKeys =
      "qQwWeErRtTyYuUIoOpPhHjJkKlLvVbBnNmMzZGg";
  return kEarlyKeys.find(key) != std::string_view::npos;
}

void ApplyRephReordering(std::u32string &u32, std::string_view asciiInput,
                         bool probhat) {
  std::vector<bool> markerShouldMove;
  if (probhat) {
    for (size_t i = 0; i < asciiInput.size(); ++i) {
      if (asciiInput[i] == '|') {
        markerShouldMove.push_back(
            i > 0 && IsEarlyProbhatRephKey(asciiInput[i - 1]));
      }
    }
  }

  size_t markerIndex = 0;
  for (size_t i = 0; i < u32.size(); ++i) {
    if (u32[i] != U'\uE001') {
      continue;
    }

    // National's A rules move reph only when a consonant cluster exists.
    // Probhat's upstream order additionally requires an early-mapped key.
    const bool shouldMove =
        !probhat ||
        (markerIndex < markerShouldMove.size() && markerShouldMove[markerIndex]);
    ++markerIndex;
    if (!shouldMove) {
      u32.replace(i, 1, U"র্");
      ++i;
      continue;
    }

    size_t anchor = i;
    if (anchor > 0 && IsBengaliKarSign(u32[anchor - 1])) {
      --anchor;
    }
    const size_t clusterStart = MatchConsonantClusterBackward(u32, anchor);
    if (clusterStart == anchor) {
      u32.replace(i, 1, U"র্");
      ++i;
      continue;
    }

    u32.erase(i, 1);
    u32.insert(clusterStart, U"র্");
    ++i;
  }
}

void ReorderCandrabinduBeforeAakar(std::u32string &u32) {
  for (size_t i = 0; i + 1 < u32.size(); ++i) {
    if (u32[i] == U'\u0981' && u32[i + 1] == U'\u09BE') {
      u32[i] = U'\u09BE';
      u32[i + 1] = U'\u0981';
    }
  }
}

} // namespace

std::string FixedLayouts::ConvertNational(std::string_view asciiInput, TypingStyle style) {
  if (asciiInput.empty())
    return "";
  std::u32string u32 = ApplyLongestMatchRules(asciiInput, GetNationalMap(), 2);
  if (style == TypingStyle::Traditional) {
    ApplyTraditionalPreBaseKarReordering(u32);
  }
  NormalizeCompositeKars(u32);
  ReorderCandrabinduBeforeAakar(u32);
  ApplyRephReordering(u32, asciiInput, false);
  ReorderPhalaAfterKar(u32);
  return unicode::Utf32ToUtf8(u32);
}

std::string FixedLayouts::ConvertProbhat(std::string_view asciiInput, TypingStyle style) {
  if (asciiInput.empty())
    return "";
  std::u32string u32 = ApplyLongestMatchRules(asciiInput, GetProbhatMap(), 2);
  if (style == TypingStyle::Traditional) {
    ApplyTraditionalPreBaseKarReordering(u32);
  }
  NormalizeCompositeKars(u32);
  ApplyRephReordering(u32, asciiInput, true);
  ReorderPhalaAfterKar(u32);
  return unicode::Utf32ToUtf8(u32);
}

} // namespace suborno::engine
