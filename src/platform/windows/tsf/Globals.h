// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

#include "../../../core/common/Types.h"
#include "Define.h"
#include "Private.h"

#include <atomic>
#include <string>

// The single Suborno profile is registered under English (United States);
// the layout choice is carried by registry settings, never by the language id.
static_assert(TEXTSERVICE_LANGID == 0x0409,
              "All Suborno TSF profiles must use English (United States) only.");

// DLL-wide COM lifetime counters, defined by the server translation unit.
void DllAddRef();
void DllRelease();

namespace suborno::tsf {

// Release a COM interface pointer when one is actually held.
inline void SafeRelease(IUnknown *punk) noexcept {
  if (punk != nullptr) {
    punk->Release();
  }
}

// Process-wide state shared by the TSF objects in this DLL.
extern HINSTANCE g_dllInstance;
extern std::atomic<LONG> g_dllRefCount;
extern CRITICAL_SECTION g_cs;
extern UINT g_wmSettingsChanged;

// Settings mirrored into atomics so key handling can read them lock-free.
extern std::atomic<bool> g_isImeEnabled;
extern std::atomic<bool> g_phoneticCorrection;
extern std::atomic<DWORD> g_typingStyle;
extern std::atomic<DWORD> g_currentLayout;

// Identity of the text service and of each registered profile/item.
extern const CLSID SubornoTSFCLSID;
// The one and only registered TSF profile. The internal layout is selected
// from the per-user registry settings, not from the profile GUID.
extern const GUID GuidProfileSuborno;
// Legacy per-layout profile GUIDs (…E502–…E505). These are kept only so
// registration/unregistration can clean up profiles left behind by older
// installs; they must never be registered or activated again.
extern const GUID GuidProfileAvroPhonetic;
extern const GUID GuidProfileKhipro;
extern const GUID GuidProfileNational;
extern const GUID GuidProfileProbhat;
extern const GUID GuidToggleImePreserveKey;
extern const GUID GuidLangBarIMEMode;
extern const GUID GuidDisplayAttributeInput;
extern const GUID GuidDisplayAttributeConverted;

// Format a GUID as "{...}" text; false when the buffer cannot hold it.
bool CLSIDToString(REFGUID refGUID, wchar_t *pchA, size_t cchMax);
// Directory containing the module, or empty when it cannot be determined.
std::wstring GetModuleDirectory(HINSTANCE hInst);
// First existing file for a relative asset path, searching the per-user
// override, the install directory, then the machine-wide folder.
std::wstring ResolveAssetPath(HINSTANCE hInst, const wchar_t *relativeSubPath);
// Activates the single Suborno profile (GuidProfileSuborno) for the session,
// whatever internal layout is selected; the layout itself comes from the
// registry settings. When requestForegroundActivation is true, Suborno is
// also made the default input method (EnsureSubornoIsDefaultTip) so newly
// started app threads begin on this profile even in per-app input-method
// mode. This is the hybrid sequence: InstallLayoutOrTip default first,
// then ActivateProfile(TF_IPPMF_FORSESSION), then GetActiveProfile
// verification of the exact Suborno identity; failure of any step is
// reported, not claimed as success. Pass false when
// Bangla mode is off and the foreground app must not be pulled away from its
// current input method. When refreshIfAlreadyActive is true (a layout switch,
// not a focus/startup restore) and the single profile is already the active
// session profile, it is deactivated and reactivated: ActivateProfile alone
// is a no-op in that state, so already-running apps would keep the previous
// internal layout instead of re-reading CurrentLayout from the registry.
HRESULT ActivateLayoutProfile(suborno::engine::LayoutId layout,
                              bool requestForegroundActivation = true,
                              bool refreshIfAlreadyActive = false) noexcept;
HRESULT RefreshActiveSubornoProfile() noexcept;
// Enable the single Suborno profile for the user and set it as the default
// input method (InstallLayoutOrTip with ILOT_DEFPROFILE, documented psz
// format "0x0409:{CLSID}{ProfileGUID}"). False when Windows did not accept
// it. Safe to call repeatedly; app startup verifies the result.
bool EnsureSubornoIsDefaultTip() noexcept;

} // namespace suborno::tsf
