// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived in part from BornoTSF (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace suborno::engine {

enum class LayoutId : uint32_t {
  BornoPhonetic = 1,
  Khipro = 2,
  AvroPhonetic = 3,
  National = 5,
  Probhat = 6,
};

enum class TypingStyle : uint32_t {
  Normal = 0,       // Modern Unicode post-base kar order
  Traditional = 1,  // Pre-base kar reordering (ি, ে, ৈ typed before consonant)
};

enum class ThemeId : uint32_t {
  Default = 0,
  Air = 1,
  Blue = 2,
  Classic = 3,
  Cream = 4,
  Glass = 5,
  Light = 6,
  Mist = 7,
  Pearl = 8,
  Silk = 9,
};

enum class StartAsMode : uint32_t {
  LastState = 0,
  English = 1,
  Bangla = 2,
};

enum class SwitchingMode : uint32_t {
  PerApp = 0,
  Global = 1,
};

enum class CandidateOrientation : uint32_t {
  Vertical = 0,
  Horizontal = 1,
};

enum class LayoutShortcut : uint32_t {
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

struct SettingsState {
  // Core layout & IME state
  LayoutId currentLayout = LayoutId::BornoPhonetic;
  TypingStyle typingStyle = TypingStyle::Normal;
  bool phoneticAutoCorrect = true;
  bool imeEnabled = true;
  std::vector<LayoutId> enabledLayouts = {
      LayoutId::BornoPhonetic,
      LayoutId::AvroPhonetic,
      LayoutId::Khipro,
      LayoutId::National,
      LayoutId::Probhat,
  };

  // General tab
  bool rememberLastLayout = true;
  StartAsMode startAs = StartAsMode::LastState;
  SwitchingMode switchingMode = SwitchingMode::Global;

  // Interface tab
  ThemeId theme = ThemeId::Default;
  bool showCandidateWindow = true;
  bool nextWordPrediction = true;
  CandidateOrientation orientation = CandidateOrientation::Vertical;
  bool fixedHeight = true;
  bool useOsDefaultBanglaFont = true;
  bool enableSlidingEffect = true;
  bool followMousePointer = true;
  bool rememberTopbarPosition = true;

  // Topbar tab & persisted geometry
  bool topbarVisible = true;
  int32_t topbarX = -1;
  int32_t topbarY = -1;
  bool enableIdleDimming = true;
  int32_t idleOpacityPercent = 50;
  int32_t idleTimeSeconds = 10;

  // Input tab
  LayoutShortcut layoutShortcut = LayoutShortcut::F10;
  bool disableEncodingShortcut = false;
  bool mapNumpadToBanglaNumbers = true;
  bool changeLocaleToBnBD = true;
  bool ignoreCapsLock = false;
  bool selectCandidateWithNumbers = true;
};

struct CompositionUpdate {
  bool handled = false;
  bool composing = false;
  std::string rawKeysUtf8;
  std::string composedUtf8;
  std::string committedUtf8;
  std::vector<std::string> candidatesUtf8;
};

inline const char* LayoutDisplayName(LayoutId id) noexcept {
  switch (id) {
    case LayoutId::BornoPhonetic: return "Borno Phonetic";
    case LayoutId::AvroPhonetic:  return "Avro Phonetic";
    case LayoutId::Khipro:        return "Khipro";
    case LayoutId::National:      return "National (Jatiyo)";
    case LayoutId::Probhat:       return "Probhat";
    default:                      return "Borno Phonetic";
  }
}

inline const char* LayoutShortName(LayoutId id) noexcept {
  switch (id) {
    case LayoutId::BornoPhonetic: return "Borno";
    case LayoutId::AvroPhonetic:  return "Avro";
    case LayoutId::Khipro:        return "Khipro";
    case LayoutId::National:      return "National";
    case LayoutId::Probhat:       return "Probhat";
    default:                      return "Borno";
  }
}

inline const char* ThemeDisplayName(ThemeId id) noexcept {
  switch (id) {
    case ThemeId::Default: return "Suborno";
    case ThemeId::Air:     return "Suborno Air";
    case ThemeId::Blue:    return "Suborno Blue";
    case ThemeId::Classic: return "Suborno Classic";
    case ThemeId::Cream:   return "Suborno Cream";
    case ThemeId::Glass:   return "Suborno Glass";
    case ThemeId::Light:   return "Suborno Light";
    case ThemeId::Mist:    return "Suborno Mist";
    case ThemeId::Pearl:   return "Suborno Pearl";
    case ThemeId::Silk:    return "Suborno Silk";
    default:               return "Suborno";
  }
}

inline const char* StartAsDisplayName(StartAsMode mode) noexcept {
  switch (mode) {
    case StartAsMode::LastState: return "Last State";
    case StartAsMode::English:   return "English";
    case StartAsMode::Bangla:    return "Bangla";
    default:                     return "Last State";
  }
}

inline const char* SwitchingModeDisplayName(SwitchingMode mode) noexcept {
  switch (mode) {
    case SwitchingMode::PerApp: return "Per Application/Window";
    case SwitchingMode::Global: return "Global (All Windows)";
    default:                    return "Per Application/Window";
  }
}

inline const char* OrientationDisplayName(CandidateOrientation ori) noexcept {
  switch (ori) {
    case CandidateOrientation::Vertical:   return "Vertical";
    case CandidateOrientation::Horizontal: return "Horizontal";
    default:                               return "Vertical";
  }
}

inline const char* ShortcutDisplayName(LayoutShortcut sc) noexcept {
  switch (sc) {
    case LayoutShortcut::F1:        return "F1";
    case LayoutShortcut::F2:        return "F2";
    case LayoutShortcut::F3:        return "F3";
    case LayoutShortcut::F4:        return "F4";
    case LayoutShortcut::F10:       return "F10 (Default)";
    case LayoutShortcut::F12:       return "F12";
    case LayoutShortcut::CtrlSpace: return "Ctrl + Space";
    case LayoutShortcut::AltShift:  return "Alt + Shift";
    case LayoutShortcut::WinSpace:  return "Win + Space";
    case LayoutShortcut::CtrlAltB:  return "Ctrl + Alt + B";
    default:                        return "F10 (Default)";
  }
}

inline bool IsPhoneticLayout(LayoutId id) noexcept {
  return id == LayoutId::BornoPhonetic || id == LayoutId::AvroPhonetic;
}

inline const char* MapAsciiDigitToBanglaUtf8(char asciiDigit) noexcept {
  switch (asciiDigit) {
    case '0': return "০";
    case '1': return "১";
    case '2': return "২";
    case '3': return "৩";
    case '4': return "৪";
    case '5': return "৫";
    case '6': return "৬";
    case '7': return "৭";
    case '8': return "৮";
    case '9': return "৯";
    default:  return nullptr;
  }
}

inline void ClampSettings(SettingsState& st) noexcept {
  std::vector<LayoutId> validLayouts;
  validLayouts.reserve(st.enabledLayouts.size());
  for (const LayoutId layout : st.enabledLayouts) {
    switch (layout) {
      case LayoutId::BornoPhonetic:
      case LayoutId::AvroPhonetic:
      case LayoutId::Khipro:
      case LayoutId::National:
      case LayoutId::Probhat:
        if (std::find(validLayouts.begin(), validLayouts.end(), layout) == validLayouts.end()) {
          validLayouts.push_back(layout);
        }
        break;
      default:
        break;
    }
  }
  if (validLayouts.empty()) {
    validLayouts.push_back(LayoutId::BornoPhonetic);
  }
  st.enabledLayouts = std::move(validLayouts);
  if (std::find(st.enabledLayouts.begin(), st.enabledLayouts.end(), st.currentLayout) ==
      st.enabledLayouts.end()) {
    st.currentLayout = st.enabledLayouts.front();
  }
  if (static_cast<uint32_t>(st.typingStyle) > static_cast<uint32_t>(TypingStyle::Traditional)) {
    st.typingStyle = TypingStyle::Normal;
  }
  st.idleOpacityPercent = std::clamp(st.idleOpacityPercent, 10, 100);
  st.idleTimeSeconds = std::clamp(st.idleTimeSeconds, 1, 60);
  if (static_cast<uint32_t>(st.theme) > static_cast<uint32_t>(ThemeId::Silk)) {
    st.theme = ThemeId::Default;
  }
  if (static_cast<uint32_t>(st.startAs) > static_cast<uint32_t>(StartAsMode::Bangla)) {
    st.startAs = StartAsMode::LastState;
  }
  // TSF profile activation is desktop-session global; discard legacy per-app mode.
  st.switchingMode = SwitchingMode::Global;
  if (static_cast<uint32_t>(st.orientation) > static_cast<uint32_t>(CandidateOrientation::Horizontal)) {
    st.orientation = CandidateOrientation::Vertical;
  }
  if (static_cast<uint32_t>(st.layoutShortcut) > static_cast<uint32_t>(LayoutShortcut::CtrlAltB)) {
    st.layoutShortcut = LayoutShortcut::F10;
  }
}

}  // namespace suborno::engine
