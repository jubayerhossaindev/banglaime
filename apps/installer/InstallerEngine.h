// SPDX-FileCopyrightText: 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SUBORNO_APPS_INSTALLER_INSTALLER_ENGINE_H
#define SUBORNO_APPS_INSTALLER_INSTALLER_ENGINE_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "../../src/core/common/SubornoVersion.h"

#include <functional>
#include <string>

namespace suborno::installer {

inline constexpr wchar_t kAppId[] = L"{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}";
inline constexpr const wchar_t *kProductVersion = version::kStringW.data();
inline constexpr int kExitRegistrationOrProvisioningFailed = 10;
inline constexpr int kExitRollbackIncomplete = 11;

struct Options {
  bool uninstall = false;
  bool silent = false;
  bool suppressMessageBoxes = false;
  bool deleteAllData = false;
  bool desktopIcon = false;
  bool desktopIconSpecified = false;
  std::wstring installDir;
  std::wstring logPath;
};

using ProgressCallback = std::function<void(int percent, const std::wstring &message)>;

[[nodiscard]] std::wstring OwnExecutablePath();
[[nodiscard]] std::wstring RecordedInstallDirectory();
[[nodiscard]] std::wstring RecordedInstalledVersion();
[[nodiscard]] bool IsDowngrade(const std::wstring &installedVersion);
[[nodiscard]] bool VerifyOwnPayload(std::wstring &version, std::wstring &error);
[[nodiscard]] bool IsCurrentProcessElevated();

// Original-user entry points. These own the custom UI process context:
// per-user provisioning/cleanup runs here, while machine work is sent
// to the same executable's elevated worker mode.
[[nodiscard]] int RunInstall(const Options &options, const ProgressCallback &progress,
                             std::wstring &error);
[[nodiscard]] int RunUninstall(const Options &options, const ProgressCallback &progress,
                               std::wstring &error);

// Elevated worker entry point. The worker re-verifies the embedded
// payload, elevation, install path and downgrade state; command-line
// values alone are never trusted for destructive work.
[[nodiscard]] int RunElevatedWorker(const Options &options, const std::wstring &statusId);

} // namespace suborno::installer

#endif // SUBORNO_APPS_INSTALLER_INSTALLER_ENGINE_H
