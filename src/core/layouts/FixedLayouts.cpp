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
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Types.h"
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

constexpr auto kNationalBindings = std::to_array<Binding>({
    {.keys = "\"", .text = U"`"}, {.keys = "$", .text = U"৳"},         {.keys = "&", .text = U"ঁ"},
    {.keys = "0", .text = U"০"},  {.keys = "1", .text = U"১"},         {.keys = "2", .text = U"২"},
    {.keys = "3", .text = U"৩"},  {.keys = "4", .text = U"৪"},         {.keys = "5", .text = U"৫"},
    {.keys = "6", .text = U"৬"},  {.keys = "7", .text = U"৭"},         {.keys = "8", .text = U"৮"},
    {.keys = "9", .text = U"৯"},  {.keys = "A", .text = U"\uE001"},    {.keys = "B", .text = U"ণ"},
    {.keys = "C", .text = U"ৈ"},  {.keys = "D", .text = U"ী"},         {.keys = "E", .text = U"ঢ"},
    {.keys = "F", .text = U"অ"},  {.keys = "Ff", .text = U"আ"},        {.keys = "G", .text = U"।"},
    {.keys = "H", .text = U"ভ"},  {.keys = "I", .text = U"ঞ"},         {.keys = "J", .text = U"খ"},
    {.keys = "K", .text = U"থ"},  {.keys = "L", .text = U"ধ"},         {.keys = "M", .text = U"শ"},
    {.keys = "N", .text = U"ষ"},  {.keys = "O", .text = U"ঘ"},         {.keys = "P", .text = U"ঢ়"},
    {.keys = "Q", .text = U"ং"},  {.keys = "R", .text = U"ফ"},         {.keys = "S", .text = U"ূ"},
    {.keys = "SZ", .text = U"্যূ"}, {.keys = "Sz", .text = U"্রূ"},        {.keys = "T", .text = U"ঠ"},
    {.keys = "U", .text = U"ঝ"},  {.keys = "V", .text = U"ল"},         {.keys = "W", .text = U"য়"},
    {.keys = "X", .text = U"ৗ"},  {.keys = "Y", .text = U"ছ"},         {.keys = "Z", .text = U"্য"},
    {.keys = "\\", .text = U"ৎ"}, {.keys = "a", .text = U"ৃ"},          {.keys = "b", .text = U"ন"},
    {.keys = "c", .text = U"ে"},  {.keys = "d", .text = U"ি"},         {.keys = "e", .text = U"ড"},
    {.keys = "f", .text = U"া"},  {.keys = "g", .text = U"্"},          {.keys = "g!", .text = U"ঀ"},
    {.keys = "g#", .text = U"ঽ"}, {.keys = "g%", .text = U"ৄ"},         {.keys = "g(", .text = U"ৢ"},
    {.keys = "g)", .text = U"৽"}, {.keys = "g*", .text = U"ৣ"},         {.keys = "g,", .text = U"ৰ"},
    {.keys = "g-", .text = U"×"}, {.keys = "g.", .text = U"ৱ"},        {.keys = "gC", .text = U"ঐ"},
    {.keys = "gD", .text = U"ঈ"}, {.keys = "gG", .text = U"॥"},        {.keys = "gS", .text = U"ঊ"},
    {.keys = "gX", .text = U"ঔ"}, {.keys = "g^", .text = U"ৠ"},        {.keys = "g_", .text = U"÷"},
    {.keys = "ga", .text = U"ঋ"}, {.keys = "gc", .text = U"এ"},        {.keys = "gd", .text = U"ই"},
    {.keys = "gf", .text = U"আ"}, {.keys = "gg", .text = U"্\u200C"},   {.keys = "gs", .text = U"উ"},
    {.keys = "gx", .text = U"ো"}, {.keys = "g~", .text = U"~\u200C"},  {.keys = "h", .text = U"ব"},
    {.keys = "i", .text = U"হ"},  {.keys = "j", .text = U"ক"},         {.keys = "k", .text = U"ত"},
    {.keys = "l", .text = U"দ"},  {.keys = "m", .text = U"ম"},         {.keys = "n", .text = U"স"},
    {.keys = "o", .text = U"গ"},  {.keys = "p", .text = U"ড়"},         {.keys = "q", .text = U"ঙ"},
    {.keys = "r", .text = U"প"},  {.keys = "s", .text = U"ু"},          {.keys = "sZ", .text = U"্যু"},
    {.keys = "sz", .text = U"্রু"}, {.keys = "t", .text = U"ট"},         {.keys = "u", .text = U"জ"},
    {.keys = "v", .text = U"র"},  {.keys = "vZ", .text = U"র\u200D্য"}, {.keys = "w", .text = U"য"},
    {.keys = "x", .text = U"ও"},  {.keys = "y", .text = U"চ"},         {.keys = "z", .text = U"্র"},
    {.keys = "|", .text = U"ঃ"},  {.keys = "~", .text = U"“"},
});

constexpr auto kProbhatBindings = std::to_array<Binding>({
    {.keys = "\"", .text = U"”"}, {.keys = "$", .text = U"৳"},      {.keys = "&", .text = U"ঁ"},
    {.keys = "/", .text = U"্"},   {.keys = "/,", .text = U"ঋ"},     {.keys = "/[", .text = U"এ"},
    {.keys = "/a", .text = U"আ"}, {.keys = "/e", .text = U"ঈ"},     {.keys = "/i", .text = U"ই"},
    {.keys = "/o", .text = U"ও"}, {.keys = "/u", .text = U"উ"},     {.keys = "/w", .text = U"ঊ"},
    {.keys = "/{", .text = U"ঐ"}, {.keys = "/}", .text = U"ঔ"},     {.keys = "0", .text = U"০"},
    {.keys = "1", .text = U"১"},  {.keys = "2", .text = U"২"},      {.keys = "3", .text = U"৩"},
    {.keys = "4", .text = U"৪"},  {.keys = "5", .text = U"৫"},      {.keys = "6", .text = U"৬"},
    {.keys = "7", .text = U"৭"},  {.keys = "8", .text = U"৮"},      {.keys = "9", .text = U"৯"},
    {.keys = "A", .text = U"অ"},  {.keys = "Aa", .text = U"আ"},     {.keys = "B", .text = U"ভ"},
    {.keys = "C", .text = U"ছ"},  {.keys = "D", .text = U"ী"},      {.keys = "E", .text = U"ঈ"},
    {.keys = "G", .text = U"ঘ"},  {.keys = "H", .text = U"ঃ"},      {.keys = "I", .text = U"ই"},
    {.keys = "J", .text = U"ঝ"},  {.keys = "K", .text = U"খ"},      {.keys = "L", .text = U"ং"},
    {.keys = "M", .text = U"ঙ"},  {.keys = "N", .text = U"ণ"},      {.keys = "O", .text = U"ঔ"},
    {.keys = "P", .text = U"ফ"},  {.keys = "Q", .text = U"ধ"},      {.keys = "R", .text = U"ড়"},
    {.keys = "S", .text = U"ষ"},  {.keys = "T", .text = U"ঠ"},      {.keys = "U", .text = U"উ"},
    {.keys = "V", .text = U"ঋ"},  {.keys = "W", .text = U"ঊ"},      {.keys = "X", .text = U"ঢ়"},
    {.keys = "Y", .text = U"ঐ"},  {.keys = "Z", .text = U"য"},      {.keys = "[", .text = U"ে"},
    {.keys = "]", .text = U"ো"},  {.keys = "a", .text = U"া"},      {.keys = "b", .text = U"ব"},
    {.keys = "c", .text = U"চ"},  {.keys = "d", .text = U"ঢ"},      {.keys = "e", .text = U"ী"},
    {.keys = "f", .text = U"ত"},  {.keys = "g", .text = U"গ"},      {.keys = "h", .text = U"হ"},
    {.keys = "i", .text = U"ি"},  {.keys = "j", .text = U"জ"},      {.keys = "k", .text = U"ক"},
    {.keys = "l", .text = U"ল"},  {.keys = "m", .text = U"ম"},      {.keys = "n", .text = U"ন"},
    {.keys = "o", .text = U"ও"},  {.keys = "p", .text = U"প"},      {.keys = "q", .text = U"দ"},
    {.keys = "r", .text = U"র"},  {.keys = "s", .text = U"স"},      {.keys = "t", .text = U"ট"},
    {.keys = "u", .text = U"ু"},   {.keys = "v", .text = U"আ"},      {.keys = "w", .text = U"ূ"},
    {.keys = "x", .text = U"শ"},  {.keys = "y", .text = U"এ"},      {.keys = "z", .text = U"য়"},
    {.keys = "{", .text = U"ৈ"},  {.keys = "|", .text = U"\uE001"}, {.keys = "}", .text = U"ৌ"},
    {.keys = "~", .text = U"“"},
});

// A single emitted code point plus the key sequence that produced it. The
// origin matters: a few passes only fire for glyphs that came from specific
// keys, not for identical glyphs produced some other way.
struct Glyph {
  char32_t codePoint = U'\0';
  std::string_view origin;
  // Probhat reph placeholders only: whether the key typed just before '|'
  // counts as a consonant for the reph pass. The decision is bound to the
  // placeholder itself at decode time, never recovered by counting '|'
  // keys later: the Traditional pre-base kar pass can consume a placeholder
  // (ি + | becomes রি্), and a count-based lookup would then hand that
  // consumed reph's decision to the next surviving placeholder.
  bool rephMayMove = false;
};

using Glyphs = std::vector<Glyph>;

// Which layout is being converted; the two differ in bindings, in the keys
// that count as "already a consonant" for the reordering passes, and in one
// extra sign swap that only National performs.
enum class Layout : std::uint8_t { National, Probhat };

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
Glyphs DecodeKeys(std::string_view typed, std::span<const Binding> table, Layout layout) {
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
      glyphs.push_back(
          {.codePoint = static_cast<unsigned char>(typed[pos]), .origin = typed.substr(pos, 1)});
      ++pos;
      continue;
    }
    for (const char32_t cp : binding->text) {
      bool rephMayMove = false;
      if (layout == Layout::Probhat && cp == kRephPlaceholder) {
        // The key typed just before the '|' inside this binding decides.
        const std::size_t rephKeyOffset = binding->keys.find('|');
        const std::size_t rephKeyAt =
            rephKeyOffset == std::string_view::npos ? 0 : pos + rephKeyOffset;
        rephMayMove = rephKeyAt > 0 &&
                      kProbhatRephKeys.test(static_cast<unsigned char>(typed[rephKeyAt - 1]));
      }
      glyphs.push_back({.codePoint = cp, .origin = binding->keys, .rephMayMove = rephMayMove});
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
      result.push_back({.codePoint = kRa, .origin = glyphs[i + 1].origin});
      result.push_back(glyph);
      result.push_back({.codePoint = kVirama, .origin = glyphs[i + 1].origin});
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
        result.push_back({.codePoint = tail == kAakar ? kOkar : kOukar, .origin = glyph.origin});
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
        result.push_back(
            {.codePoint = next == kAakar ? kOkar : kOukar, .origin = glyphs[i].origin});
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
void PlaceRephs(Glyphs &glyphs, Layout layout) {
  std::size_t i = 0;
  while (i < glyphs.size()) {
    if (glyphs[i].codePoint != kRephPlaceholder) {
      ++i;
      continue;
    }
    // Each Probhat placeholder carries its own decision (see Glyph), so a
    // placeholder already consumed by the pre-base kar pass cannot shift
    // the decision of the placeholders that follow it.
    const bool mayMove = layout == Layout::National || glyphs[i].rephMayMove;

    std::size_t anchor = i;
    if (anchor > 0 && unicode::IsBengaliKarSign(glyphs[anchor - 1].codePoint)) {
      --anchor;
    }
    const std::size_t clusterStart = ClusterStartBefore(glyphs, anchor);
    if (!mayMove || clusterStart == anchor) {
      glyphs[i] = {.codePoint = kRa, .origin = glyphs[i].origin};
      glyphs.insert(glyphs.begin() + static_cast<std::ptrdiff_t>(i + 1),
                    {.codePoint = kVirama, .origin = glyphs[i].origin});
      i += 2;
      continue;
    }
    const std::string_view origin = glyphs[i].origin;
    glyphs.erase(glyphs.begin() + static_cast<std::ptrdiff_t>(i));
    glyphs.insert(glyphs.begin() + static_cast<std::ptrdiff_t>(clusterStart),
                  {{.codePoint = kRa, .origin = origin}, {.codePoint = kVirama, .origin = origin}});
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
  Glyphs glyphs = DecodeKeys(typed, table, layout);
  if (style == TypingStyle::Traditional) {
    glyphs = MovePreBaseKars(glyphs, layout);
  }
  glyphs = FuseCompositeKars(glyphs);
  if (layout == Layout::National) {
    SwapCandrabinduAfterAakar(glyphs);
  }
  PlaceRephs(glyphs, layout);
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
