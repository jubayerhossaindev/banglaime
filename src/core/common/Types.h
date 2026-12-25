// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Shared vocabulary for the Suborno engine: the identifiers that name a
// keyboard layout, a visual theme and the various user-facing modes, the
// persisted settings record, the result of feeding one key through a
// composition session, and the small pure helpers that label those values
// for the UI and repair a settings record read back from storage.
//
// The numeric values of every enumerator below are part of the on-disk
// settings format. They must never be renumbered; new values are appended
// with fresh numbers instead.

#ifndef SUBORNO_CORE_COMMON_TYPES_H
#define SUBORNO_CORE_COMMON_TYPES_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace suborno::engine {

// Which keyboard layout produces Bangla text. The gaps in the numbering are
// historical: retired layouts keep their numbers reserved so that an old
// settings file can never be misread as a different layout.
enum class LayoutId : std::uint8_t {
  BornoPhonetic = 1, // Roman-letter phonetic typing, Borno flavour
  Khipro = 2,        // Fixed layout
  AvroPhonetic = 3,  // Roman-letter phonetic typing, Avro flavour
  National = 5,      // Fixed layout (Jatiyo)
  Probhat = 6,       // Fixed layout
};

// Layouts offered to the user, in menu/cycle order. Owner decision
// 2026-12-25: Borno Phonetic code stays in the engine (enum value 1 is
// reserved forever so old settings still parse), but Borno is no longer
// offered anywhere user-facing. A saved Borno state migrates to Avro in
// ClampSettings below.
inline constexpr std::array<LayoutId, 4> kUserFacingLayouts{
    LayoutId::AvroPhonetic,
    LayoutId::Khipro,
    LayoutId::National,
    LayoutId::Probhat,
};

constexpr bool IsUserFacingLayout(LayoutId id) noexcept {
  return std::ranges::any_of(kUserFacingLayouts, [id](LayoutId layout) { return layout == id; });
}

// Order in which a pre-base vowel sign (kar) is keyed relative to its
// consonant in the fixed layouts.
enum class TypingStyle : std::uint8_t {
  Normal = 0,      // Consonant first, then the kar (Unicode logical order)
  Traditional = 1, // Kar keyed before its consonant, as on a typewriter
};

// Colour scheme for every Suborno surface. Only Light, Dark (the
// historical Default value) and Green are offered (owner decision
// 2026-12-25); the other values are legacy themes from older builds,
// kept so saved settings migrate instead of breaking. Enum values
// never change.
enum class ThemeId : std::uint8_t {
  Default = 0, // Dark
  Air = 1,     // legacy, migrates to Dark
  Blue = 2,    // legacy, migrates to Dark
  Classic = 3, // legacy, migrates to Dark
  Cream = 4,   // legacy, migrates to Light
  Glass = 5,   // legacy, migrates to Dark
  Light = 6,
  Mist = 7,  // legacy, migrates to Light
  Pearl = 8, // legacy, migrates to Light
  Silk = 9,  // legacy, migrates to Dark
  Green = 10,
};

// Largest Theme DWORD SettingsStore may accept. Derived from the
// enum so a newly added theme can never be silently dropped on load
// (Green = 10 was rejected by a hard-coded <= 9 bound).
inline constexpr std::uint32_t kMaxStoredThemeValue = static_cast<std::uint32_t>(ThemeId::Green);

// The themes the user can pick, in display order.
inline constexpr std::array<ThemeId, 3> kUserFacingThemes{
    ThemeId::Light,
    ThemeId::Default,
    ThemeId::Green,
};

constexpr bool IsUserFacingTheme(ThemeId id) noexcept {
  return std::ranges::any_of(kUserFacingThemes, [id](ThemeId theme) { return theme == id; });
}

// Nearest offered theme for any saved value: light legacy themes go to
// Light, dark legacy themes and unknown values go to Dark.
constexpr ThemeId MigrateTheme(ThemeId id) noexcept {
  switch (id) {
  case ThemeId::Light:
  case ThemeId::Cream:
  case ThemeId::Mist:
  case ThemeId::Pearl:
    return ThemeId::Light;
  case ThemeId::Green:
    return ThemeId::Green;
  case ThemeId::Default:
  case ThemeId::Air:
  case ThemeId::Blue:
  case ThemeId::Classic:
  case ThemeId::Glass:
  case ThemeId::Silk:
  default:
    return ThemeId::Default;
  }
}

// Input mode the IME starts in when a session begins.
enum class StartAsMode : std::uint8_t {
  LastState = 0, // Whatever mode was active when the session last ended
  English = 1,
  Bangla = 2,
};

// The one place StartAs is resolved: host/session startup only. LastState
// means the last persisted mode, in both directions -- it must never force
// Bangla on after a deliberate English choice, nor English off after
// Bangla. An unknown value (newer build) also keeps the last state. After
// startup an explicit user choice wins; no activation path re-applies this.
constexpr bool ResolveStartAsImeEnabled(StartAsMode mode, bool lastImeEnabled) noexcept {
  switch (mode) {
  case StartAsMode::English:
    return false;
  case StartAsMode::Bangla:
    return true;
  case StartAsMode::LastState:
  default:
    return lastImeEnabled;
  }
}

// Whether the Bangla/English toggle is shared by every application or kept
// separately per application. Persisted for compatibility; see
// ClampSettings, which always normalises this to Global.
enum class SwitchingMode : std::uint8_t {
  PerApp = 0,
  Global = 1,
};

// Direction in which the candidate list grows.
enum class CandidateOrientation : std::uint8_t {
  Vertical = 0,
  Horizontal = 1,
};

// Key combination the user can assign to cycle through the enabled layouts.
enum class LayoutShortcut : std::uint8_t {
  F1 = 0,
  F2 = 1,
  F3 = 2,
  F4 = 3,
  F10 = 4,
  F12 = 5,
  CtrlSpace = 6,
  AltShift = 7,
  WinSpace = 8,
  CtrlAltB = 9,
};

// Everything the settings UI can change, in one plain record. The defaults
// here are what a first run (or a deleted settings file) starts from, and
// the field order is relied on by aggregate initialisation at call sites,
// so fields are only ever appended within their group.
struct SettingsState {
  LayoutId currentLayout = LayoutId::AvroPhonetic;
  TypingStyle typingStyle = TypingStyle::Normal;
  bool phoneticAutoCorrect = true;
  bool imeEnabled = true;
  // Layouts offered for cycling, in cycle order.
  std::vector<LayoutId> enabledLayouts = {
      LayoutId::AvroPhonetic,
      LayoutId::Khipro,
      LayoutId::National,
      LayoutId::Probhat,
  };

  bool rememberLastLayout = true;
  // Optional: hide the Windows taskbar language indicator (ENG/বাং).
  // Default OFF: Windows state is touched only after the user ticks
  // the Settings checkbox (explicit opt-in).
  bool hideLanguageIndicator = false;
  StartAsMode startAs = StartAsMode::LastState;
  SwitchingMode switchingMode = SwitchingMode::Global;

  ThemeId theme = ThemeId::Default;
  bool showCandidateWindow = true;
  bool nextWordPrediction = true;
  // Lexicon/WFST suggestion candidates below the rule conversion.
  // Only active when suggestion data is loaded; never replaces the
  // primary conversion (no silent autocorrect).
  bool suggestionCandidates = true;
  CandidateOrientation orientation = CandidateOrientation::Vertical;
  bool fixedHeight = true;
  bool useOsDefaultBanglaFont = true;
  bool enableSlidingEffect = true;
  bool followMousePointer = true;
  bool rememberTopbarPosition = true;

  bool topbarVisible = true;
  int32_t topbarX = -1; // -1: no remembered position yet
  int32_t topbarY = -1;
  bool enableIdleDimming = true;
  int32_t idleOpacityPercent = 50;
  int32_t idleTimeSeconds = 10;

  LayoutShortcut layoutShortcut = LayoutShortcut::F10;
  bool disableEncodingShortcut = false;
  bool mapNumpadToBanglaNumbers = true;
  bool changeLocaleToBnBD = true;
  bool ignoreCapsLock = false;
  bool selectCandidateWithNumbers = true;

  // MVP settings (appended; defaults preserve previous behaviour).
  LayoutId defaultLayout = LayoutId::AvroPhonetic;
  int32_t candidateCount = 6;   // offered: 6 or 9
  int32_t oskSizePercent = 100; // offered: 75..150
  bool largeText = false;
  bool reduceAnimation = false;
  // Experimental, off by default, UNTESTED hypothesis: legacy desktop
  // language bar ON with ShowStatus=Hidden may also hide the taskbar
  // ENG/বাং indicator. No documented API promises that; the host (never
  // the TSF DLL) applies it and the saved previous Windows state is
  // restored on opt-out or uninstall.
  bool hideTaskbarIndicatorExperimental = false;
};

// Outcome of offering one keystroke to the composition engine. All text is
// UTF-8. `handled` says the key was consumed; `composing` says an unfinished
// composition is on screen; `committedUtf8` is finalised text the host
// should insert, while `composedUtf8` is the in-progress preview and
// `candidatesUtf8` the alternatives for it.
struct CompositionUpdate {
  bool handled = false;
  bool composing = false;
  std::string rawKeysUtf8;
  std::string composedUtf8;
  std::string committedUtf8;
  std::vector<std::string> candidatesUtf8;
};

namespace detail {

// Label lookup for enumerations whose values run contiguously from zero:
// the label sits at the index equal to the enumerator's numeric value, and
// any value outside the table (for example one written by a newer build)
// falls back to `fallback`.
template <typename Enum, std::size_t Count>
constexpr const char *LabelAt(const std::array<const char *, Count> &labels, Enum value,
                              const char *fallback) noexcept {
  const auto index = static_cast<std::size_t>(static_cast<uint32_t>(value));
  return index < Count ? labels[index] : fallback;
}

// Label lookup for enumerations with gaps in their numbering, where each
// label is paired with the exact value it belongs to.
template <typename Enum, std::size_t Count>
constexpr const char *LabelFor(const std::array<std::pair<Enum, const char *>, Count> &entries,
                               Enum value, const char *fallback) noexcept {
  for (const auto &[candidate, label] : entries) {
    if (candidate == value) {
      return label;
    }
  }
  return fallback;
}

} // namespace detail

inline const char *LayoutDisplayName(LayoutId id) noexcept {
  constexpr auto kNames = std::to_array<std::pair<LayoutId, const char *>>({
      {LayoutId::AvroPhonetic, "Avro Phonetic"},
      {LayoutId::Khipro, "Khipro"},
      {LayoutId::National, "National (Jatiyo)"},
      {LayoutId::Probhat, "Probhat"},
  });
  return detail::LabelFor(kNames, id, "Avro Phonetic");
}

inline const char *LayoutShortName(LayoutId id) noexcept {
  constexpr auto kNames = std::to_array<std::pair<LayoutId, const char *>>({
      {LayoutId::AvroPhonetic, "Avro"},
      {LayoutId::Khipro, "Khipro"},
      {LayoutId::National, "National"},
      {LayoutId::Probhat, "Probhat"},
  });
  return detail::LabelFor(kNames, id, "Avro");
}

inline const char *ThemeDisplayName(ThemeId id) noexcept {
  switch (MigrateTheme(id)) {
  case ThemeId::Light:
    return "Light";
  case ThemeId::Green:
    return "Green";
  case ThemeId::Default:
  default:
    return "Dark";
  }
}

inline const char *StartAsDisplayName(StartAsMode mode) noexcept {
  constexpr std::array<const char *, 3> kNames{"Last State", "English", "Bangla"};
  return detail::LabelAt(kNames, mode, "Last State");
}

inline const char *SwitchingModeDisplayName(SwitchingMode mode) noexcept {
  constexpr std::array<const char *, 2> kNames{"Per Application/Window", "Global (All Windows)"};
  return detail::LabelAt(kNames, mode, "Per Application/Window");
}

inline const char *OrientationDisplayName(CandidateOrientation ori) noexcept {
  constexpr std::array<const char *, 2> kNames{"Vertical", "Horizontal"};
  return detail::LabelAt(kNames, ori, "Vertical");
}

inline const char *ShortcutDisplayName(LayoutShortcut sc) noexcept {
  constexpr std::array<const char *, 10> kNames{
      "F1",  "F2",           "F3",          "F4",          "F10 (Default)",
      "F12", "Ctrl + Space", "Alt + Shift", "Win + Space", "Ctrl + Alt + B",
  };
  return detail::LabelAt(kNames, sc, "F10 (Default)");
}

// True for the layouts where Bangla is typed with Roman letters and
// transliterated, as opposed to the fixed key-to-character layouts.
inline bool IsPhoneticLayout(LayoutId id) noexcept {
  return id == LayoutId::BornoPhonetic || id == LayoutId::AvroPhonetic;
}

// UTF-8 spelling of the Bangla digit matching an ASCII digit, or nullptr
// when the character is not a digit at all.
inline const char *MapAsciiDigitToBanglaUtf8(char asciiDigit) noexcept {
  constexpr std::array<const char *, 10> kDigits{"০", "১", "২", "৩", "৪", "৫", "৬", "৭", "৮", "৯"};
  if (asciiDigit < '0' || asciiDigit > '9') {
    return nullptr;
  }
  return kDigits[static_cast<std::size_t>(asciiDigit - '0')];
}

namespace detail {

// Repair one persisted enumeration: a numeric value past the largest known
// enumerator cannot be trusted, so the field returns to `fallback`.
template <typename Enum>
constexpr void ResetIfBeyond(Enum &value, Enum largestKnown, Enum fallback) noexcept {
  if (static_cast<uint32_t>(value) > static_cast<uint32_t>(largestKnown)) {
    value = fallback;
  }
}

} // namespace detail

// True only for a layout this build actually implements. The numbering has
// gaps (0 and 4 are retired), so a range check is not enough: any value
// arriving from storage, a cast or another process must pass this before it
// may become the current layout.
constexpr bool IsKnownLayout(LayoutId id) noexcept {
  switch (id) {
  case LayoutId::BornoPhonetic:
  case LayoutId::Khipro:
  case LayoutId::AvroPhonetic:
  case LayoutId::National:
  case LayoutId::Probhat:
    return true;
  }
  return false;
}

// Storage key for a learnt candidate choice: "layout=<id>:<rawKeys>".
// The same raw keys mean different text in different layouts, so a choice
// learnt in one layout must never be promoted in another; scoping the key
// by layout is what keeps the learnt-choices store isolated per layout.
// The form contains no tab or newline of its own, so it survives the
// learnt-choices TSV verbatim. This spelling is on-disk format: the
// engine, the TSF persistence layer and any migration must all build and
// parse it through these helpers, never by hand.
inline std::string LearntChoiceStorageKey(LayoutId layout, std::string_view rawKeys) {
  std::string key = "layout=";
  key += std::to_string(static_cast<uint32_t>(layout));
  key.push_back(':');
  key += rawKeys;
  return key;
}

struct LearntChoiceStorageKeyParts {
  LayoutId layout = LayoutId::BornoPhonetic;
  std::string_view rawKeys;
};

// Parse a storage key built by LearntChoiceStorageKey. Returns nullopt
// for anything else -- in particular for a legacy unscoped raw key saved
// before layout isolation, and for a scoped-looking key naming a retired
// or unknown layout number, which must not be trusted as a layout.
inline std::optional<LearntChoiceStorageKeyParts>
ParseLearntChoiceStorageKey(std::string_view key) noexcept {
  constexpr std::string_view kPrefix = "layout=";
  if (!key.starts_with(kPrefix)) {
    return std::nullopt;
  }
  const std::string_view rest = key.substr(kPrefix.size());
  const std::size_t colon = rest.find(':');
  if (colon == std::string_view::npos || colon == 0 || colon + 1 >= rest.size()) {
    return std::nullopt;
  }
  uint32_t layoutValue = 0;
  for (const char digit : rest.substr(0, colon)) {
    if (digit < '0' || digit > '9') {
      return std::nullopt;
    }
    layoutValue = (layoutValue * 10U) + static_cast<uint32_t>(digit - '0');
    if (layoutValue > static_cast<uint32_t>(LayoutId::Probhat)) {
      return std::nullopt;
    }
  }
  // Map the number to a layout explicitly instead of casting first and
  // validating after: only the known enumerators can ever be produced,
  // so a retired or unknown number (0, 4, ...) is rejected here.
  LayoutId layout = LayoutId::BornoPhonetic;
  switch (layoutValue) {
  case static_cast<uint32_t>(LayoutId::BornoPhonetic):
    layout = LayoutId::BornoPhonetic;
    break;
  case static_cast<uint32_t>(LayoutId::Khipro):
    layout = LayoutId::Khipro;
    break;
  case static_cast<uint32_t>(LayoutId::AvroPhonetic):
    layout = LayoutId::AvroPhonetic;
    break;
  case static_cast<uint32_t>(LayoutId::National):
    layout = LayoutId::National;
    break;
  case static_cast<uint32_t>(LayoutId::Probhat):
    layout = LayoutId::Probhat;
    break;
  default:
    return std::nullopt;
  }
  return LearntChoiceStorageKeyParts{.layout = layout, .rawKeys = rest.substr(colon + 1)};
}

// Bring a settings record back inside the ranges this build understands.
// Applied after loading from storage, where the values may have been
// written by another version or edited by hand: unknown or repeated
// layouts are dropped (keeping the user's order), at least one layout
// always stays enabled and the current layout is always among them,
// out-of-range enumerations return to their defaults, and the numeric
// topbar settings are clamped to the span the UI offers.
inline void ClampSettings(SettingsState &st) noexcept {
  std::vector<LayoutId> kept;
  kept.reserve(st.enabledLayouts.size());
  for (const LayoutId layout : st.enabledLayouts) {
    const bool alreadyKept = std::ranges::find(kept, layout) != kept.end();
    if (IsUserFacingLayout(layout) && !alreadyKept) {
      kept.push_back(layout);
    }
  }
  if (kept.empty()) {
    kept.push_back(LayoutId::AvroPhonetic);
  }
  st.enabledLayouts = std::move(kept);

  // Saved Borno (enum 1, no longer offered) migrates to Avro, never to a
  // Roman trap: Avro joins the enabled list if it was not there.
  if (st.currentLayout == LayoutId::BornoPhonetic) {
    st.currentLayout = LayoutId::AvroPhonetic;
    if (std::ranges::find(st.enabledLayouts, LayoutId::AvroPhonetic) == st.enabledLayouts.end()) {
      st.enabledLayouts.insert(st.enabledLayouts.begin(), LayoutId::AvroPhonetic);
    }
  }

  const bool currentIsEnabled =
      std::ranges::find(st.enabledLayouts, st.currentLayout) != st.enabledLayouts.end();
  if (!currentIsEnabled) {
    st.currentLayout = st.enabledLayouts.front();
  }

  detail::ResetIfBeyond(st.typingStyle, TypingStyle::Traditional, TypingStyle::Normal);
  detail::ResetIfBeyond(st.theme, ThemeId::Green, ThemeId::Default);
  st.theme = MigrateTheme(st.theme);
  detail::ResetIfBeyond(st.startAs, StartAsMode::Bangla, StartAsMode::LastState);
  detail::ResetIfBeyond(st.orientation, CandidateOrientation::Horizontal,
                        CandidateOrientation::Vertical);
  detail::ResetIfBeyond(st.layoutShortcut, LayoutShortcut::CtrlAltB, LayoutShortcut::F10);

  // The TSF profile is activated for the whole desktop session, so a
  // per-application choice stored by an older build has no meaning now.
  st.switchingMode = SwitchingMode::Global;

  st.idleOpacityPercent = std::clamp(st.idleOpacityPercent, 10, 100);
  st.idleTimeSeconds = std::clamp(st.idleTimeSeconds, 1, 60);
  if (!IsUserFacingLayout(st.defaultLayout)) {
    st.defaultLayout = LayoutId::AvroPhonetic;
  }
  if (std::ranges::find(st.enabledLayouts, st.defaultLayout) == st.enabledLayouts.end()) {
    // Never silently re-enable a layout the user turned off.
    st.defaultLayout = st.enabledLayouts.front();
  }
  st.candidateCount = st.candidateCount == 9 ? 9 : 6;
  st.oskSizePercent = std::clamp(st.oskSizePercent, 75, 150);
  st.topbarX = st.topbarX < 0 ? -1 : std::min(st.topbarX, 10000);
  st.topbarY = st.topbarY < 0 ? -1 : std::min(st.topbarY, 10000);
}

} // namespace suborno::engine

#endif // SUBORNO_CORE_COMMON_TYPES_H
