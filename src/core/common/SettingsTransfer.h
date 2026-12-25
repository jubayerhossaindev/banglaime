// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Portable settings export/import format: plain UTF-8 "key=value" lines
// (never JSON). Import is strict and bounded: a wrong header, an
// oversized file, a malformed number or an unknown layout rejects the
// whole file instead of half-applying it. Unknown keys are ignored so a
// newer build's export still imports into an older build.

#ifndef SUBORNO_CORE_COMMON_SETTINGS_TRANSFER_H
#define SUBORNO_CORE_COMMON_SETTINGS_TRANSFER_H

#include "Types.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace suborno::engine {

inline std::string ExportSettingsText(const SettingsState &input) {
  SettingsState st = input;
  ClampSettings(st);
  std::string out = "suborno-settings\t1\n";
  const auto num = [&out](std::string_view key, long long value) {
    out += key;
    out += '=';
    out += std::to_string(value);
    out += '\n';
  };
  const auto boolean = [&num](std::string_view key, bool value) { num(key, value ? 1 : 0); };
  num("currentLayout", static_cast<long long>(st.currentLayout));
  num("defaultLayout", static_cast<long long>(st.defaultLayout));
  num("typingStyle", static_cast<long long>(st.typingStyle));
  boolean("phoneticAutoCorrect", st.phoneticAutoCorrect);
  boolean("imeEnabled", st.imeEnabled);
  out += "enabledLayouts=";
  for (std::size_t i = 0; i < st.enabledLayouts.size(); ++i) {
    if (i != 0) {
      out += ',';
    }
    out += std::to_string(static_cast<unsigned>(st.enabledLayouts[i]));
  }
  out += '\n';
  boolean("rememberLastLayout", st.rememberLastLayout);
  boolean("hideLanguageIndicator", st.hideLanguageIndicator);
  num("startAs", static_cast<long long>(st.startAs));
  num("theme", static_cast<long long>(st.theme));
  boolean("showCandidateWindow", st.showCandidateWindow);
  boolean("nextWordPrediction", st.nextWordPrediction);
  boolean("suggestionCandidates", st.suggestionCandidates);
  num("orientation", static_cast<long long>(st.orientation));
  boolean("fixedHeight", st.fixedHeight);
  boolean("useOsDefaultBanglaFont", st.useOsDefaultBanglaFont);
  boolean("enableSlidingEffect", st.enableSlidingEffect);
  boolean("followMousePointer", st.followMousePointer);
  boolean("rememberTopbarPosition", st.rememberTopbarPosition);
  boolean("topbarVisible", st.topbarVisible);
  num("topbarX", st.topbarX);
  num("topbarY", st.topbarY);
  boolean("enableIdleDimming", st.enableIdleDimming);
  num("idleOpacityPercent", st.idleOpacityPercent);
  num("idleTimeSeconds", st.idleTimeSeconds);
  num("layoutShortcut", static_cast<long long>(st.layoutShortcut));
  boolean("disableEncodingShortcut", st.disableEncodingShortcut);
  boolean("mapNumpadToBanglaNumbers", st.mapNumpadToBanglaNumbers);
  boolean("changeLocaleToBnBD", st.changeLocaleToBnBD);
  boolean("ignoreCapsLock", st.ignoreCapsLock);
  boolean("selectCandidateWithNumbers", st.selectCandidateWithNumbers);
  num("candidateCount", st.candidateCount);
  num("oskSizePercent", st.oskSizePercent);
  boolean("largeText", st.largeText);
  boolean("reduceAnimation", st.reduceAnimation);
  boolean("hideTaskbarIndicatorExperimental", st.hideTaskbarIndicatorExperimental);
  return out;
}

inline std::optional<SettingsState> ImportSettingsText(std::string_view text) {
  constexpr std::size_t kMaxBytes = std::size_t{64} * 1024;
  if (text.size() > kMaxBytes) {
    return std::nullopt;
  }
  SettingsState st;
  bool headerSeen = false;
  const auto parseInt = [](std::string_view value, long long &out) {
    if (value.empty() || value.size() > 11) {
      return false;
    }
    const bool negative = value.front() == '-';
    if (negative) {
      value.remove_prefix(1);
    }
    if (value.empty()) {
      return false;
    }
    long long result = 0;
    for (const char c : value) {
      if (c < '0' || c > '9') {
        return false;
      }
      result = (result * 10) + (c - '0');
      if (result > 1000000000LL) {
        return false;
      }
    }
    out = negative ? -result : result;
    return true;
  };
  std::size_t pos = 0;
  while (pos < text.size()) {
    std::size_t end = text.find('\n', pos);
    if (end == std::string_view::npos) {
      end = text.size();
    }
    std::string_view line = text.substr(pos, end - pos);
    pos = end + 1;
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    if (line.empty()) {
      continue;
    }
    if (!headerSeen) {
      if (line != "suborno-settings\t1") {
        return std::nullopt;
      }
      headerSeen = true;
      continue;
    }
    const std::size_t eq = line.find('=');
    if (eq == std::string_view::npos || eq == 0) {
      return std::nullopt;
    }
    const std::string_view key = line.substr(0, eq);
    const std::string_view value = line.substr(eq + 1);
    if (key == "enabledLayouts") {
      st.enabledLayouts.clear();
      std::size_t start = 0;
      while (start <= value.size()) {
        const std::size_t comma = value.find(',', start);
        const std::string_view part = value.substr(
            start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
        long long parsed = 0;
        if (!parseInt(part, parsed) || parsed < 0 || parsed > 255 ||
            !IsKnownLayout(static_cast<LayoutId>(parsed))) {
          return std::nullopt;
        }
        st.enabledLayouts.push_back(static_cast<LayoutId>(parsed));
        if (comma == std::string_view::npos) {
          break;
        }
        start = comma + 1;
      }
      continue;
    }
    constexpr auto kKnown = std::to_array<std::string_view>({
        "currentLayout",
        "defaultLayout",
        "typingStyle",
        "phoneticAutoCorrect",
        "imeEnabled",
        "rememberLastLayout",
        "hideLanguageIndicator",
        "startAs",
        "theme",
        "showCandidateWindow",
        "nextWordPrediction",
        "suggestionCandidates",
        "orientation",
        "fixedHeight",
        "useOsDefaultBanglaFont",
        "enableSlidingEffect",
        "followMousePointer",
        "rememberTopbarPosition",
        "topbarVisible",
        "topbarX",
        "topbarY",
        "enableIdleDimming",
        "idleOpacityPercent",
        "idleTimeSeconds",
        "layoutShortcut",
        "disableEncodingShortcut",
        "mapNumpadToBanglaNumbers",
        "changeLocaleToBnBD",
        "ignoreCapsLock",
        "selectCandidateWithNumbers",
        "candidateCount",
        "oskSizePercent",
        "largeText",
        "reduceAnimation",
        "hideTaskbarIndicatorExperimental",
    });
    const bool known =
        std::ranges::any_of(kKnown, [key](std::string_view candidate) { return candidate == key; });
    if (!known) {
      continue;
    }
    long long parsed = 0;
    if (!parseInt(value, parsed)) {
      return std::nullopt;
    }
    const auto setBool = [&parsed](bool &target) { target = parsed != 0; };
    if (key == "currentLayout") {
      if (parsed < 0 || parsed > 255 || !IsKnownLayout(static_cast<LayoutId>(parsed))) {
        return std::nullopt;
      }
      st.currentLayout = static_cast<LayoutId>(parsed);
    } else if (key == "defaultLayout") {
      if (parsed < 0 || parsed > 255 || !IsKnownLayout(static_cast<LayoutId>(parsed))) {
        return std::nullopt;
      }
      st.defaultLayout = static_cast<LayoutId>(parsed);
    } else if (key == "typingStyle") {
      if (parsed < 0 || parsed > 1) {
        return std::nullopt;
      }
      st.typingStyle = static_cast<TypingStyle>(parsed);
    } else if (key == "phoneticAutoCorrect") {
      setBool(st.phoneticAutoCorrect);
    } else if (key == "imeEnabled") {
      setBool(st.imeEnabled);
    } else if (key == "rememberLastLayout") {
      setBool(st.rememberLastLayout);
    } else if (key == "hideLanguageIndicator") {
      setBool(st.hideLanguageIndicator);
    } else if (key == "startAs") {
      if (parsed < 0 || parsed > 2) {
        return std::nullopt;
      }
      st.startAs = static_cast<StartAsMode>(parsed);
    } else if (key == "theme") {
      if (parsed < 0 || parsed > 10) {
        return std::nullopt;
      }
      st.theme = static_cast<ThemeId>(parsed);
    } else if (key == "showCandidateWindow") {
      setBool(st.showCandidateWindow);
    } else if (key == "nextWordPrediction") {
      setBool(st.nextWordPrediction);
    } else if (key == "suggestionCandidates") {
      setBool(st.suggestionCandidates);
    } else if (key == "orientation") {
      if (parsed < 0 || parsed > 1) {
        return std::nullopt;
      }
      st.orientation = static_cast<CandidateOrientation>(parsed);
    } else if (key == "fixedHeight") {
      setBool(st.fixedHeight);
    } else if (key == "useOsDefaultBanglaFont") {
      setBool(st.useOsDefaultBanglaFont);
    } else if (key == "enableSlidingEffect") {
      setBool(st.enableSlidingEffect);
    } else if (key == "followMousePointer") {
      setBool(st.followMousePointer);
    } else if (key == "rememberTopbarPosition") {
      setBool(st.rememberTopbarPosition);
    } else if (key == "topbarVisible") {
      setBool(st.topbarVisible);
    } else if (key == "topbarX") {
      st.topbarX = static_cast<int32_t>(parsed);
    } else if (key == "topbarY") {
      st.topbarY = static_cast<int32_t>(parsed);
    } else if (key == "enableIdleDimming") {
      setBool(st.enableIdleDimming);
    } else if (key == "idleOpacityPercent") {
      st.idleOpacityPercent = static_cast<int32_t>(parsed);
    } else if (key == "idleTimeSeconds") {
      st.idleTimeSeconds = static_cast<int32_t>(parsed);
    } else if (key == "layoutShortcut") {
      if (parsed < 0 || parsed > 9) {
        return std::nullopt;
      }
      st.layoutShortcut = static_cast<LayoutShortcut>(parsed);
    } else if (key == "disableEncodingShortcut") {
      setBool(st.disableEncodingShortcut);
    } else if (key == "mapNumpadToBanglaNumbers") {
      setBool(st.mapNumpadToBanglaNumbers);
    } else if (key == "changeLocaleToBnBD") {
      setBool(st.changeLocaleToBnBD);
    } else if (key == "ignoreCapsLock") {
      setBool(st.ignoreCapsLock);
    } else if (key == "selectCandidateWithNumbers") {
      setBool(st.selectCandidateWithNumbers);
    } else if (key == "candidateCount") {
      st.candidateCount = static_cast<int32_t>(parsed);
    } else if (key == "oskSizePercent") {
      st.oskSizePercent = static_cast<int32_t>(parsed);
    } else if (key == "largeText") {
      setBool(st.largeText);
    } else if (key == "reduceAnimation") {
      setBool(st.reduceAnimation);
    } else if (key == "hideTaskbarIndicatorExperimental") {
      setBool(st.hideTaskbarIndicatorExperimental);
    }
    // Unknown keys are ignored for forward compatibility.
  }
  if (!headerSeen) {
    return std::nullopt;
  }
  ClampSettings(st);
  return st;
}

} // namespace suborno::engine

#endif // SUBORNO_CORE_COMMON_SETTINGS_TRANSFER_H
