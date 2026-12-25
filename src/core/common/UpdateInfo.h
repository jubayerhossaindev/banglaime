// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
#ifndef SUBORNO_CORE_COMMON_UPDATE_INFO_H
#define SUBORNO_CORE_COMMON_UPDATE_INFO_H
#include "SubornoVersion.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace suborno::engine {

// Update notification model. No network here and never in the TSF DLL:
// the host may fetch a small manifest later; until a real update
// server exists nothing claims an update is available.
struct UpdateInfo {
  std::string currentVersion = std::string{version::kString};
  std::string latestVersion;
  std::uint64_t sizeBytes = 0;
  std::vector<std::string> whatsNew;
  std::vector<std::string> fixes;
  bool restartRequired = false;
  bool settingsKept = true;
  std::string downloadUrl;
};

inline std::vector<long long> ParseVersionParts(std::string_view v) {
  if (!v.empty() && (v.front() == 'v' || v.front() == 'V')) {
    v.remove_prefix(1);
  }
  std::vector<long long> parts;
  std::size_t i = 0;
  while (i <= v.size()) {
    std::size_t dot = v.find('.', i);
    if (dot == std::string_view::npos) {
      dot = v.size();
    }
    if (dot == i) {
      return {};
    }
    long long n = 0;
    for (std::size_t j = i; j < dot; ++j) {
      if (v[j] < '0' || v[j] > '9') {
        return {};
      }
      n = (n * 10) + (v[j] - '0');
    }
    parts.push_back(n);
    if (dot == v.size()) {
      break;
    }
    i = dot + 1;
  }
  return parts;
}

inline int CompareVersions(std::string_view a, std::string_view b) {
  const auto pa = ParseVersionParts(a);
  const auto pb = ParseVersionParts(b);
  if (pa.empty() && pb.empty()) {
    return 0;
  }
  if (pa.empty()) {
    return -1;
  }
  if (pb.empty()) {
    return 1;
  }
  const std::size_t n = pa.size() > pb.size() ? pa.size() : pb.size();
  for (std::size_t i = 0; i < n; ++i) {
    const long long x = i < pa.size() ? pa[i] : 0;
    const long long y = i < pb.size() ? pb[i] : 0;
    if (x != y) {
      return x < y ? -1 : 1;
    }
  }
  return 0;
}

inline bool IsUpdateAvailable(const UpdateInfo &u) {
  return !u.latestVersion.empty() && CompareVersions(u.latestVersion, u.currentVersion) > 0;
}

// Quiet rules: offline means silence, "পরে মনে করাও" snooze is honoured,
// and nothing is ever downloaded or installed without the user choosing.
inline bool ShouldNotifyUpdate(const UpdateInfo &u, bool online, std::int64_t nowEpoch,
                               std::int64_t snoozedUntilEpoch) {
  return online && IsUpdateAvailable(u) && nowEpoch >= snoozedUntilEpoch;
}

inline std::string FormatSizeBangla(std::uint64_t bytes) {
  if (bytes == 0) {
    return "আকার এখনো জানা নেই";
  }
  if (bytes < 1024ULL * 1024ULL) {
    return std::to_string((bytes + 1023) / 1024) + " KB";
  }
  const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
  const auto whole = std::lround(mb);
  return std::to_string(whole) + " MB";
}

inline std::string UpdateSummaryBangla(const UpdateInfo &u) {
  if (!IsUpdateAvailable(u)) {
    return "আপনার সুবর্ণ হালনাগাদ আছে (" + u.currentVersion + ")।";
  }
  return "সুবর্ণের নতুন সংস্করণ এসেছে: " + u.currentVersion + " থেকে " + u.latestVersion +
         "। চাইলে এখন নিতে পারেন, না চাইলে পরে।";
}

// Full details in easy Bangla, no technical words, with an example.
inline std::string UpdateDetailsBangla(const UpdateInfo &u) {
  std::string out = "কোন সংস্করণ থেকে কোন সংস্করণ\n";
  out += "এখন আপনার কাছে আছে " + u.currentVersion + ", নতুনটি " + u.latestVersion + "।\n\n";
  out += "কী কী নতুন\n";
  if (u.whatsNew.empty()) {
    out += "• ছোটখাটো উন্নতি।\n";
  }
  for (const auto &item : u.whatsNew) {
    out += "• " + item + "\n";
  }
  out += "\nকী ঠিক হয়েছে\n";
  if (u.fixes.empty()) {
    out += "• আগের ছোট সমস্যাগুলো ঠিক করা হয়েছে।\n";
  }
  for (const auto &item : u.fixes) {
    out += "• " + item + "\n";
  }
  out += "\nআকার কত\nনতুনটি নামাতে প্রায় " + FormatSizeBangla(u.sizeBytes) +
         " জায়গা লাগবে। উদাহরণ: একটি সাধারণ ছবির মতোই ছোট।\n\n";
  out += "কম্পিউটার আবার চালু (restart) লাগবে কিনা\n";
  out += u.restartRequired ? "এবার restart লাগতে পারে, আমরা আগেই জানিয়ে দেব।\n"
                           : "restart লাগবে না। কাজের মাঝখানেও নিশ্চিন্তে নিতে পারেন।\n";
  out += "\nআপনার settings থাকবে কিনা\n";
  out += u.settingsKept ? "হ্যাঁ, আপনার settings আর শেখা শব্দ থাকবে। উদাহরণ: Avro বেছে "
                          "রেখে থাকলে Avro-ই থাকবে।\n"
                        : "settings আবার বেছে নিতে হতে পারে।\n";
  out += "\nপরে করলে কী হবে\nকিছুই হবে না। এখনকারটাই চলতে থাকবে, বাংলা লেখা বন্ধ হবে না। "
         "পরে মনে করিয়ে দেব, তখন চাইলে নেবেন।\n";
  return out;
}

// Local manifest framework (key=value lines). The host can feed this
// from a future update server; parsing alone never claims an update.
inline std::optional<UpdateInfo> ParseUpdateManifest(std::string_view text) {
  UpdateInfo u;
  std::size_t pos = 0;
  while (pos < text.size()) {
    std::size_t end = text.find('\n', pos);
    if (end == std::string_view::npos) {
      end = text.size();
    }
    std::string_view line = text.substr(pos, end - pos);
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    const std::size_t eq = line.find('=');
    if (eq != std::string_view::npos) {
      const std::string_view key = line.substr(0, eq);
      const std::string value(line.substr(eq + 1));
      if (key == "version") {
        u.latestVersion = value;
      }
      if (key == "new" && !value.empty()) {
        u.whatsNew.push_back(value);
      }
      if (key == "url") {
        u.downloadUrl = value;
      }
      if (key == "fix" && !value.empty()) {
        u.fixes.push_back(value);
      }
      if (key == "size") {
        try {
          u.sizeBytes = std::stoull(value);
        } catch (...) {
          u.sizeBytes = 0;
        }
      }
    }
    pos = end + 1;
  }
  if (u.latestVersion.empty() || ParseVersionParts(u.latestVersion).empty()) {
    return std::nullopt;
  }
  return u;
}

// Minimal GitHub Releases JSON reader (host-only use). Only the version
// is checked; nothing about the user or their typing is ever sent.
inline std::string JsonStringField(std::string_view json, std::string_view key) {
  const std::string needle = "\"" + std::string(key) + "\"";
  std::size_t pos = json.find(needle);
  if (pos == std::string_view::npos) {
    return {};
  }
  pos = json.find(':', pos + needle.size());
  if (pos == std::string_view::npos) {
    return {};
  }
  pos = json.find('"', pos);
  if (pos == std::string_view::npos) {
    return {};
  }
  std::string out;
  for (std::size_t i = pos + 1; i < json.size(); ++i) {
    if (json[i] == '\\' && i + 1 < json.size()) {
      const char n = json[++i];
      out += (n == 'n' ? '\n' : n);
    } else if (json[i] == '"') {
      return out;
    } else {
      out += json[i];
    }
  }
  return {};
}

inline std::optional<UpdateInfo> ParseGitHubReleaseJson(std::string_view json) {
  UpdateInfo u;
  u.latestVersion = JsonStringField(json, "tag_name");
  if (u.latestVersion.empty() || ParseVersionParts(u.latestVersion).empty()) {
    return std::nullopt;
  }
  u.downloadUrl = JsonStringField(json, "browser_download_url");
  const std::string body = JsonStringField(json, "body");
  std::size_t pos = 0;
  while (pos < body.size() && u.whatsNew.size() + u.fixes.size() < 8) {
    std::size_t end = body.find('\n', pos);
    if (end == std::string_view::npos) {
      end = body.size();
    }
    std::string line = body.substr(pos, end - pos);
    while (!line.empty() && (line.front() == '-' || line.front() == ' ' || line.front() == '#')) {
      line.erase(line.begin());
    }
    if (!line.empty()) {
      u.whatsNew.push_back(line);
    }
    pos = end + 1;
  }
  const std::size_t sp = json.find("\"size\"");
  if (sp != std::string_view::npos) {
    const std::size_t colon = json.find(':', sp);
    if (colon != std::string_view::npos) {
      try {
        u.sizeBytes = std::stoull(std::string(json.substr(colon + 1, 24)));
      } catch (...) {
        u.sizeBytes = 0;
      }
    }
  }
  return u;
}
} // namespace suborno::engine

#endif // SUBORNO_CORE_COMMON_UPDATE_INFO_H
