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
// Diagnosis of the calling thread's active keyboard profile, read with
// ITfInputProcessorProfileMgr::GetActiveProfile. This separates the two
// failure families: Suborno not active (Windows TIP selection/default
// problem) versus Suborno active but Roman output (key-event/composition
// problem inside the TIP, which default-TIP repair cannot fix).
enum class ActiveProfileDiagnosis {
  SubornoActive,
  OtherProfileActive,
  NoActiveProfile,
  QueryFailed,
};
ActiveProfileDiagnosis DiagnoseActiveKeyboardProfile() noexcept;

// State-aware repair, not routine activation. When
// requestForegroundActivation is true: verify the single profile is
// enabled for this user (EnableLanguageProfile when needed), make Suborno
// the default input method (EnsureSubornoIsDefaultTip, a no-op when it
// already is) so newly started app threads begin on this profile even in
// per-app input-method mode, then diagnose the active profile.
// ActivateProfile(TF_IPPMF_FORSESSION) affects every thread on the
// desktop and OtherProfileActive is not automatically a failure (the
// user may have chosen another input method), so session repair runs
// only when explicitSessionRepair marks an explicit user action
// (layout/mode selection), followed by GetActiveProfile verification of
// the exact Suborno identity. FORSESSION is never run on every app
// switch or layout change: the internal layout is registry state that TSF
// instances reload on focus (ITfKeyEventSink::OnSetFocus), on registry
// change notification, and before each keystroke. Pass
// requestForegroundActivation=false when Bangla mode is off and the
// foreground app must not be pulled away from its current input method.
// refreshIfAlreadyActive is kept for call-site compatibility; a layout
// switch no longer cycles the profile.
HRESULT ActivateLayoutProfile(suborno::engine::LayoutId layout,
                              bool requestForegroundActivation = true,
                              bool refreshIfAlreadyActive = false,
                              bool explicitSessionRepair = false) noexcept;
// Layout-editor refresh: diagnose only. When Suborno is active, instances
// pick the new configuration up via registry notification/focus/keystroke
// reload, so no deactivate/reactivate cycle is performed. S_FALSE when
// another input method is active (session left untouched).
HRESULT RefreshActiveSubornoProfile() noexcept;
// Enable the single Suborno profile for the user and set it as the default
// input method: InstallLayoutOrTip(completeList, 0) installs the complete
// merged configuration, then SetDefaultLayoutOrTip(exact profile, 0)
// selects the default (documented psz format
// "0x0409:{CLSID}{ProfileGUID}"; no ILOT_DEFPROFILE multi-item ordering
// assumption; Mozc-inspired separation, Suborno's complete merged list
// is its own adaptation). Default selection is an installation
// preference applied until configured once, or an explicit user action
// (explicitUserAction); a later deliberate user choice of another
// default is respected on automatic calls. False when Suborno is not
// the default afterwards.
bool EnsureSubornoIsDefaultTip(bool explicitUserAction = false) noexcept;

} // namespace suborno::tsf
