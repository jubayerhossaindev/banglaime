// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Clean-room implementation written from the observable National (Jatiyo)
// and Probhat keyboard behaviour: the key bindings below are the published
// layout facts, and every transformation pass is original code.

#include "FixedLayouts.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Unicode.h"

namespace suborno::engine {
namespace {

// Bengali code points this converter reasons about directly.
constexpr char32_t kCandrabindu = U'\u0981';
constexpr char32_t kAakar = U'\u09BE';                 // া
constexpr char32_t kIkar = U'\u09BF';                  // ি
constexpr char32_t kEkar = U'\u09C7';                  // ে
constexpr char32_t kOikar = U'\u09C8';                 // ৈ
constexpr char32_t kOkar = U'\u09CB';                  // ো
constexpr char32_t kOukar = U'\u09CC';                 // ৌ
constexpr char32_t kOuLengthMark = U'\u09D7';          // ৗ
constexpr char32_t kRa = U'\u09B0';                    // র
constexpr char32_t kVirama = unicode::kBengaliHasanta; // ্

// Private-use placeholder standing in for a typed reph until the reph pass
// decides where the র্ belongs. It never survives into the output.
constexpr char32_t kRephPlaceholder = U'\uE001';

// One typed key sequence and the Bengali text it stands for.
struct Binding {
  std::string_view keys;
  std::u32string_view text;
};

constexpr std::array<Binding, 98> kNationalBindings = {{
    {"\"", U"`"}, {"$", U"৳"},         {"&", U"ঁ"},   {"0", U"০"},  {"1", U"১"},       {"2", U"২"},
    {"3", U"৩"},  {"4", U"৪"},         {"5", U"৫"},  {"6", U"৬"},  {"7", U"৭"},       {"8", U"৮"},
    {"9", U"৯"},  {"A", U"\uE001"},    {"B", U"ণ"},  {"C", U"ৈ"},  {"D", U"ী"},       {"E", U"ঢ"},
    {"F", U"অ"},  {"Ff", U"আ"},        {"G", U"।"},  {"H", U"ভ"},  {"I", U"ঞ"},       {"J", U"খ"},
    {"K", U"থ"},  {"L", U"ধ"},         {"M", U"শ"},  {"N", U"ষ"},  {"O", U"ঘ"},       {"P", U"ঢ়"},
    {"Q", U"ং"},  {"R", U"ফ"},         {"S", U"ূ"},   {"SZ", U"্যূ"}, {"Sz", U"্রূ"},      {"T", U"ঠ"},
    {"U", U"ঝ"},  {"V", U"ল"},         {"W", U"য়"},  {"X", U"ৗ"},  {"Y", U"ছ"},       {"Z", U"্য"},
    {"\\", U"ৎ"}, {"a", U"ৃ"},          {"b", U"ন"},  {"c", U"ে"},  {"d", U"ি"},       {"e", U"ড"},
    {"f", U"া"},  {"g", U"্"},          {"g!", U"ঀ"}, {"g#", U"ঽ"}, {"g%", U"ৄ"},       {"g(", U"ৢ"},
    {"g)", U"৽"}, {"g*", U"ৣ"},         {"g,", U"ৰ"}, {"g-", U"×"}, {"g.", U"ৱ"},      {"gC", U"ঐ"},
    {"gD", U"ঈ"}, {"gG", U"॥"},        {"gS", U"ঊ"}, {"gX", U"ঔ"}, {"g^", U"ৠ"},      {"g_", U"÷"},
    {"ga", U"ঋ"}, {"gc", U"এ"},        {"gd", U"ই"}, {"gf", U"আ"}, {"gg", U"্\u200C"}, {"gs", U"উ"},
    {"gx", U"ো"}, {"g~", U"~\u200C"},  {"h", U"ব"},  {"i", U"হ"},  {"j", U"ক"},       {"k", U"ত"},
    {"l", U"দ"},  {"m", U"ম"},         {"n", U"স"},  {"o", U"গ"},  {"p", U"ড়"},       {"q", U"ঙ"},
    {"r", U"প"},  {"s", U"ু"},          {"sZ", U"্যু"}, {"sz", U"্রু"}, {"t", U"ট"},       {"u", U"জ"},
    {"v", U"র"},  {"vZ", U"র\u200D্য"}, {"w", U"য"},  {"x", U"ও"},  {"y", U"চ"},       {"z", U"্র"},
    {"|", U"ঃ"},  {"~", U"“"},
}};

constexpr std::array<Binding, 82> kProbhatBindings = {{
    {"\"", U"”"}, {"$", U"৳"},      {"&", U"ঁ"},   {"/", U"্"},   {"/,", U"ঋ"}, {"/[", U"এ"},
    {"/a", U"আ"}, {"/e", U"ঈ"},     {"/i", U"ই"}, {"/o", U"ও"}, {"/u", U"উ"}, {"/w", U"ঊ"},
    {"/{", U"ঐ"}, {"/}", U"ঔ"},     {"0", U"০"},  {"1", U"১"},  {"2", U"২"},  {"3", U"৩"},
    {"4", U"৪"},  {"5", U"৫"},      {"6", U"৬"},  {"7", U"৭"},  {"8", U"৮"},  {"9", U"৯"},
    {"A", U"অ"},  {"Aa", U"আ"},     {"B", U"ভ"},  {"C", U"ছ"},  {"D", U"ী"},  {"E", U"ঈ"},
    {"G", U"ঘ"},  {"H", U"ঃ"},      {"I", U"ই"},  {"J", U"ঝ"},  {"K", U"খ"},  {"L", U"ং"},
    {"M", U"ঙ"},  {"N", U"ণ"},      {"O", U"ঔ"},  {"P", U"ফ"},  {"Q", U"ধ"},  {"R", U"ড়"},
    {"S", U"ষ"},  {"T", U"ঠ"},      {"U", U"উ"},  {"V", U"ঋ"},  {"W", U"ঊ"},  {"X", U"ঢ়"},
    {"Y", U"ঐ"},  {"Z", U"য"},      {"[", U"ে"},  {"]", U"ো"},  {"a", U"া"},  {"b", U"ব"},
    {"c", U"চ"},  {"d", U"ঢ"},      {"e", U"ী"},  {"f", U"ত"},  {"g", U"গ"},  {"h", U"হ"},
    {"i", U"ি"},  {"j", U"জ"},      {"k", U"ক"},  {"l", U"ল"},  {"m", U"ম"},  {"n", U"ন"},
    {"o", U"ও"},  {"p", U"প"},      {"q", U"দ"},  {"r", U"র"},  {"s", U"স"},  {"t", U"ট"},
    {"u", U"ু"},   {"v", U"আ"},      {"w", U"ূ"},   {"x", U"শ"},  {"y", U"এ"},  {"z", U"য়"},
    {"{", U"ৈ"},  {"|", U"\uE001"}, {"}", U"ৌ"},  {"~", U"“"},
}};

// A single emitted code point plus the key sequence that produced it. The
// origin matters: a few passes only fire for glyphs that came from specific
// keys, not for identical glyphs produced some other way.
struct Glyph {
  char32_t codePoint;
  std::string_view origin;
};

using Glyphs = std::vector<Glyph>;

// Which layout is being converted; the two differ in bindings, in the keys
// that count as "already a consonant" for the reordering passes, and in one
// extra sign swap that only National performs.
enum class Layout { National, Probhat };

// The set of single keys a pass treats specially, as a compile-time bitmask.
consteval std::bitset<128> KeySet(std::string_view keys) {
  std::bitset<128> bits;
  for (const char key : keys) {
    bits.set(static_cast<unsigned char>(key));
  }
  return bits;
}

bool InSet(const std::bitset<128> &set, std::string_view origin) {
  return origin.size() == 1 && set.test(static_cast<unsigned char>(origin.front()));
}

// Keys whose glyphs count as consonants when a Traditional pre-base kar
// looks at what follows it. Keys outside the set produce their consonant
// "too late" for that pass, so the kar stays in front of them.
constexpr std::bitset<128> kNationalEarlyKeys = KeySet("qQwWeErRtTyYuUiIoOpPhHjJkKlLvVbBnNmM");
constexpr std::bitset<128> kProbhatEarlyKeys = KeySet("qQwWeErRtTyYuUIoOpPhHjJkKlLvVbBnNmMzZGgf|");

// Same idea for the Probhat reph pass, with a slightly narrower key set.
constexpr std::bitset<128> kProbhatRephKeys = KeySet("qQwWeErRtTyYuUIoOpPhHjJkKlLvVbBnNmMzZGg");

// Keys that type a pre-base kar in Traditional style.
constexpr std::bitset<128> kNationalPreBaseKeys = KeySet("cCd");
constexpr std::bitset<128> kProbhatPreBaseKeys = KeySet("i[{");

// The binding tables are kept sorted by key, so lookup is a binary search.
const Binding *FindBinding(std::span<const Binding> table, std::string_view keys) {
  const auto hit = std::ranges::lower_bound(table, keys, {}, &Binding::keys);
  return hit == table.end() || hit->keys != keys ? nullptr : &*hit;
}

// Turn typed keys into glyphs, preferring a two-key binding over a one-key
// binding at every position. Unbound bytes pass through unchanged.
Glyphs DecodeKeys(std::string_view typed, std::span<const Binding> table) {
  Glyphs glyphs;
  glyphs.reserve(typed.size());
  std::size_t pos = 0;
  while (pos < typed.size()) {
    const Binding *binding = nullptr;
    std::size_t width = 0;
    for (const std::size_t candidate : {std::size_t{2}, std::size_t{1}}) {
      if (pos + candidate > typed.size()) {
        continue;
      }
      binding = FindBinding(table, typed.substr(pos, candidate));
      if (binding != nullptr) {
        width = candidate;
        break;
      }
    }
    if (binding == nullptr) {
      glyphs.push_back({static_cast<unsigned char>(typed[pos]), typed.substr(pos, 1)});
      ++pos;
      continue;
    }
    for (const char32_t cp : binding->text) {
      glyphs.push_back({cp, binding->keys});
    }
    pos += width;
  }
  return glyphs;
}

// Length of the conjunct cluster C(্C)* starting at `start`, or 0 when the
// glyph there is not a consonant.
std::size_t ClusterLengthAt(const Glyphs &glyphs, std::size_t start) {
  if (start >= glyphs.size() || !unicode::IsBengaliConsonant(glyphs[start].codePoint)) {
    return 0;
  }
  std::size_t length = 1;
  while (start + length + 1 < glyphs.size() && glyphs[start + length].codePoint == kVirama &&
         unicode::IsBengaliConsonant(glyphs[start + length + 1].codePoint)) {
    length += 2;
  }
  return length;
}

// Start index of the conjunct cluster that ends just before `end`, or `end`
// itself when no consonant sits there.
std::size_t ClusterStartBefore(const Glyphs &glyphs, std::size_t end) {
  if (end == 0 || !unicode::IsBengaliConsonant(glyphs[end - 1].codePoint)) {
    return end;
  }
  std::size_t start = end - 1;
  while (start >= 2 && glyphs[start - 1].codePoint == kVirama &&
         unicode::IsBengaliConsonant(glyphs[start - 2].codePoint)) {
    start -= 2;
  }
  return start;
}

bool IsPreBaseKar(char32_t cp) {
  return cp == kIkar || cp == kEkar || cp == kOikar;
}

// Traditional typing puts ি/ে/ৈ before the consonant cluster they belong
// to; Unicode order wants them after it. Move each such kar behind the
// following cluster, fusing ে + া/ৗ into ো/ৌ when the cluster is followed
// by the second half of the composite. A kar typed right before a reph
// placeholder instead wraps around the reph's র.
Glyphs MovePreBaseKars(const Glyphs &glyphs, Layout layout) {
  const std::bitset<128> &preBaseKeys =
      layout == Layout::Probhat ? kProbhatPreBaseKeys : kNationalPreBaseKeys;
  const std::bitset<128> &earlyKeys =
      layout == Layout::Probhat ? kProbhatEarlyKeys : kNationalEarlyKeys;
  const std::string_view rephKey = layout == Layout::Probhat ? "|" : "A";

  Glyphs result;
  result.reserve(glyphs.size());
  std::size_t i = 0;
  while (i < glyphs.size()) {
    const Glyph &glyph = glyphs[i];
    const bool typedAsPreBase = IsPreBaseKar(glyph.codePoint) && InSet(preBaseKeys, glyph.origin);
    if (typedAsPreBase && i + 1 < glyphs.size() && glyphs[i + 1].codePoint == kRephPlaceholder &&
        glyphs[i + 1].origin == rephKey) {
      result.push_back({kRa, glyphs[i + 1].origin});
      result.push_back(glyph);
      result.push_back({kVirama, glyphs[i + 1].origin});
      i += 2;
      continue;
    }
    const std::size_t cluster = typedAsPreBase ? ClusterLengthAt(glyphs, i + 1) : 0;
    if (cluster > 0 && InSet(earlyKeys, glyphs[i + 1].origin)) {
      const std::size_t afterCluster = i + 1 + cluster;
      result.insert(result.end(), glyphs.begin() + static_cast<std::ptrdiff_t>(i + 1),
                    glyphs.begin() + static_cast<std::ptrdiff_t>(afterCluster));
      const char32_t tail = afterCluster < glyphs.size() ? glyphs[afterCluster].codePoint : U'\0';
      if (glyph.codePoint == kEkar && (tail == kAakar || tail == kOuLengthMark)) {
        result.push_back({tail == kAakar ? kOkar : kOukar, glyph.origin});
        i = afterCluster + 1;
      } else {
        result.push_back(glyph);
        i = afterCluster;
      }
      continue;
    }
    result.push_back(glyph);
    ++i;
  }
  return result;
}

// ে followed by া or ৗ is really the single sign ো or ৌ, but only when it
// belongs to a consonant cluster; standing alone the pair stays split.
Glyphs FuseCompositeKars(const Glyphs &glyphs) {
  Glyphs result;
  result.reserve(glyphs.size());
  std::size_t i = 0;
  while (i < glyphs.size()) {
    const char32_t next = i + 1 < glyphs.size() ? glyphs[i + 1].codePoint : U'\0';
    if (glyphs[i].codePoint == kEkar && (next == kAakar || next == kOuLengthMark)) {
      const bool clusterBefore = ClusterStartBefore(glyphs, i) < i;
      const std::size_t afterNext = i + 1 + ClusterLengthAt(glyphs, i + 1);
      const bool clusterThenTail =
          afterNext > i + 1 && afterNext < glyphs.size() &&
          (glyphs[afterNext].codePoint == kAakar || glyphs[afterNext].codePoint == kOuLengthMark);
      if (clusterBefore || clusterThenTail) {
        result.push_back({next == kAakar ? kOkar : kOukar, glyphs[i].origin});
        i += 2;
        continue;
      }
    }
    result.push_back(glyphs[i]);
    ++i;
  }
  return result;
}

// National only: ঁ typed before া is written after it.
void SwapCandrabinduAfterAakar(Glyphs &glyphs) {
  for (std::size_t i = 0; i + 1 < glyphs.size(); ++i) {
    if (glyphs[i].codePoint == kCandrabindu && glyphs[i + 1].codePoint == kAakar) {
      std::swap(glyphs[i], glyphs[i + 1]);
    }
  }
}

// A typed reph belongs before the consonant cluster (and its kar) that
// precedes it: কর্ম typed as ক-ম-র্ comes out র্-ক-ম. When there is no
// cluster to attach to — or, in Probhat, when the preceding key produced
// its consonant too late for this pass — the র্ simply stays in place.
void PlaceRephs(Glyphs &glyphs, std::string_view typed, Layout layout) {
  // For Probhat, decide per typed '|' whether the key before it counts.
  std::vector<bool> probhatMayMove;
  if (layout == Layout::Probhat) {
    for (std::size_t i = 0; i < typed.size(); ++i) {
      if (typed[i] == '|') {
        probhatMayMove.push_back(i > 0 &&
                                 kProbhatRephKeys.test(static_cast<unsigned char>(typed[i - 1])));
      }
    }
  }

  std::size_t rephSeen = 0;
  std::size_t i = 0;
  while (i < glyphs.size()) {
    if (glyphs[i].codePoint != kRephPlaceholder) {
      ++i;
      continue;
    }
    const bool mayMove = layout == Layout::National ||
                         (rephSeen < probhatMayMove.size() && probhatMayMove[rephSeen]);
    ++rephSeen;

    std::size_t anchor = i;
    if (anchor > 0 && unicode::IsBengaliKarSign(glyphs[anchor - 1].codePoint)) {
      --anchor;
    }
    const std::size_t clusterStart = ClusterStartBefore(glyphs, anchor);
    if (!mayMove || clusterStart == anchor) {
      glyphs[i] = {kRa, glyphs[i].origin};
      glyphs.insert(glyphs.begin() + static_cast<std::ptrdiff_t>(i + 1),
                    {kVirama, glyphs[i].origin});
      i += 2;
      continue;
    }
    const std::string_view origin = glyphs[i].origin;
    glyphs.erase(glyphs.begin() + static_cast<std::ptrdiff_t>(i));
    glyphs.insert(glyphs.begin() + static_cast<std::ptrdiff_t>(clusterStart),
                  {{kRa, origin}, {kVirama, origin}});
    i += 2;
  }
}

// A kar typed before a র-ফলা or য-ফলা belongs after the phala:
// ক-ি-্র is written ক্রি. The ৗ sign is exempt from this swap.
bool KarSwapsPastPhala(char32_t cp) {
  switch (cp) {
  case kAakar:
  case kIkar:
  case U'\u09C0': // ী
  case U'\u09C1': // ু
  case U'\u09C2': // ূ
  case U'\u09C3': // ৃ
  case kEkar:
  case kOikar:
  case kOkar:
  case kOukar:
    return true;
  default:
    return false;
  }
}

void SwapKarPastPhala(Glyphs &glyphs) {
  std::size_t i = 0;
  while (i + 2 < glyphs.size()) {
    const char32_t phalaBase = glyphs[i + 2].codePoint;
    if (KarSwapsPastPhala(glyphs[i].codePoint) && glyphs[i + 1].codePoint == kVirama &&
        (phalaBase == kRa || phalaBase == unicode::kBengaliYa)) {
      const Glyph kar = glyphs[i];
      glyphs[i] = glyphs[i + 1];
      glyphs[i + 1] = glyphs[i + 2];
      glyphs[i + 2] = kar;
      i += 3;
    } else {
      ++i;
    }
  }
}

std::string Convert(std::string_view typed, TypingStyle style, Layout layout) {
  if (typed.empty()) {
    return {};
  }
  const std::span<const Binding> table = layout == Layout::Probhat
                                             ? std::span<const Binding>(kProbhatBindings)
                                             : std::span<const Binding>(kNationalBindings);
  Glyphs glyphs = DecodeKeys(typed, table);
  if (style == TypingStyle::Traditional) {
    glyphs = MovePreBaseKars(glyphs, layout);
  }
  glyphs = FuseCompositeKars(glyphs);
  if (layout == Layout::National) {
    SwapCandrabinduAfterAakar(glyphs);
  }
  PlaceRephs(glyphs, typed, layout);
  SwapKarPastPhala(glyphs);

  std::u32string text;
  text.reserve(glyphs.size());
  for (const Glyph &glyph : glyphs) {
    text.push_back(glyph.codePoint);
  }
  return unicode::Utf32ToUtf8(text);
}

} // namespace

std::string FixedLayouts::ConvertNational(std::string_view asciiInput, TypingStyle style) {
  return Convert(asciiInput, style, Layout::National);
}

std::string FixedLayouts::ConvertProbhat(std::string_view asciiInput, TypingStyle style) {
  return Convert(asciiInput, style, Layout::Probhat);
}

} // namespace suborno::engine
