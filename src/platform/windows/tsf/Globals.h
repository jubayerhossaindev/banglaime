// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

#include "../../../core/common/Types.h"
#include "Define.h"
#include "Private.h"

#include <atomic>
#include <string>

// The single Suborno profile is registered under Bangla (Bangladesh)
// 0x0845; the layout choice is carried by registry settings.
static_assert(TEXTSERVICE_LANGID == 0x0845,
              "Suborno profile LANGID is Bangla (Bangladesh) 0x0845.");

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

// State-aware verification, not routine activation. When
// requestForegroundActivation is true: verify the single profile is
// enabled for this user (EnableLanguageProfile when needed), make Suborno
// the default input method (EnsureSubornoIsDefaultTip, a no-op when it
// already is) so newly started app threads begin on this profile even in
// per-thread (Local) input-method mode, then diagnose the active profile.
// Ordinary internal layout selection and mode switching are explicit
// actions. The foreground watcher has its own entry point below: while
// Bangla mode is on, a newly foreground application receives hidden
// session activation so one Top Bar selection works across apps; while
// English/mode-off is selected it must not activate Suborno. Layout is
// HKCU registry state that TSF instances reload on focus
// (ITfKeyEventSink::OnSetFocus), on registry change notification, and
// before each keystroke. Pass requestForegroundActivation=false when
// Bangla mode is off and the foreground app must not be pulled away from
// its current input method. refreshIfAlreadyActive is kept for call-site
// compatibility; a layout switch never cycles the profile.
// explicitUserAction is true only when the user personally picked a
// layout/mode in the Top Bar (or an equivalent explicit command): that
// choice repairs the default input method even when the version marker
// already matches. Startup and foreground-watcher calls pass false, so a
// deliberate later user default choice is respected.
HRESULT ActivateLayoutProfile(suborno::engine::LayoutId layout,
                              bool requestForegroundActivation = true,
                              bool refreshIfAlreadyActive = false,
                              bool explicitUserAction = false) noexcept;
// Explicit, separately labelled GLOBAL recovery command: activate Suborno
// on every thread of the current desktop (TF_IPPMF_FORSESSION). This is
// NOT a target-application activation mechanism and may replace other
// applications' active input method, so it is never called from layout
// selection or ordinary startup -- only from the
// explicit --activate-suborno-whole-desktop command and from the user
// personally toggling Bangla mode ON (Ctrl+Alt+B host hotkey or Top Bar
// shield), where the foreground app may still be on the US layout and a
// default-only repair would leave the toggle looking broken. The
// install-moment once-per-install activation is the separate function
// below.
HRESULT ActivateSubornoForWholeDesktopExplicitly() noexcept;
// Install provision (--provision-input): enable + verified default is
// the gate; session activation is attempted and recorded
// (ProvisionActivationHr) but deferred to first host startup when the
// provision thread cannot activate (green-baseline evidence in
// Globals.cpp). Failure only when enable/default cannot be verified.
HRESULT ProvisionSubornoForInstall() noexcept;
// Foreground-watcher activation for the one-select cross-app contract.
// Bangla mode on: while the target application is already foreground,
// ActivateProfile with TF_IPPMF_FORPROCESS|TF_IPPMF_FORSESSION from
// the hidden Suborno host, with no WM_INPUTLANGCHANGEREQUEST (the same
// unified mechanism explicit Top Bar selection uses; no foreground
// steal, no keyboard hook). English/mode-off: S_FALSE and
// no activation, so the foreground app keeps its current input method.
HRESULT ActivateSubornoForForegroundApp(bool banglaModeEnabled) noexcept;
// Deliberate English resolved by the host (pending same-pid): the
// watcher may already have reactivated Suborno in the foreground app
// before the pending choice matured, leaving the profile active with
// internal mode off -- then Win+Space back to Bangla selects an
// already-active profile, no ActivateEx fires, and mode never turns
// back on (CI proof 2026-12-25). Deactivate the profile for the
// session (no DISABLEPROFILE: it stays enabled/default) so Windows
// returns to the English layout and the next Bangla selection is a
// real activation again.
HRESULT DeactivateSubornoProfileForSession() noexcept;
// Switch the calling thread's current input language to Bangla (0x0845)
// with ITfInputProcessorProfiles::ChangeCurrentLanguage and log the
// HRESULT (plus GetCurrentLanguage before/after) via OutputDebugString.
// Explicit activation calls this immediately before ActivateProfile:
// without it, a thread whose current language is English (0x0409) can
// keep the US layout active (type 0x2) even though the 0x0845 profile is
// registered, enabled and default -- the CI E2E fresh-thread failure.
// The HRESULT is diagnostic; GetActiveProfile verification after
// ActivateProfile remains the acceptance gate.
HRESULT ChangeCurrentLanguageToSuborno() noexcept;
// Install-moment session activation (Mozc enable -> default -> session
// activation), once per install: the installer re-arms
// InstallSessionActivationPending on every install (same version too),
// and the first user-context Suborno.exe startup after it consumes the
// request when Bangla mode is on and the default verified. The version
// generation marker alone never gates a new install, because
// GetActiveProfile verifies only the calling thread. S_FALSE when no
// install is pending and this generation already activated, or Bangla
// mode is off (request not consumed); failure records
// DefaultTipLastResult step 14, never silent, and keeps the request
// pending. Layout, mode and ordinary startup paths never repeat this
// install-moment request; the foreground watcher above is the separate
// Bangla-mode cross-app mechanism.
HRESULT ActivateSubornoSessionOnceAtInstall(bool banglaModeEnabled) noexcept;
// First-run self-provision for the account that actually signs in.
// Setup normally provisions the original user in the original-user setup phase,
// but Setup started already elevated ("Run as administrator") has no
// original user to return to, so that provisioning lands on the admin
// account. On host startup this checks this user's own evidence: the
// DefaultTipConfigured generation marker AND IsEnabledLanguageProfile
// for the single profile. Both present means this user was already
// provisioned for this generation (S_FALSE; a later deliberate English
// default is respected, never force-repaired here). Missing evidence
// with Bangla mode on runs the same in-process provision path as
// --provision-input (enable -> InstallLayoutOrTip/SetDefaultLayoutOrTip
// with override -> session ActivateProfile verify) exactly once per
// startup, bounded by a persisted per-generation attempt cap so a
// permanently failing provision cannot loop on every sign-in; an
// explicit Top Bar layout/mode action remains the uncapped repair.
// Missing evidence with Bangla mode off (StartAs=English / deliberate
// English) only enables the profile so it is available in Win+Space:
// it never sets the default, never activates, and never writes the
// configured marker, so a later explicit Bangla choice can still
// provision the default. S_OK = provisioned now (session generation
// recorded, install-pending consumed, so startup must not repeat the
// session activation); S_FALSE = nothing to provision; FAILED = the
// bounded attempt failed or the cap is exhausted (startup must not
// immediately retry the same heavy repair this session).
HRESULT SelfProvisionInputForCurrentUserIfNeeded(bool banglaModeEnabled) noexcept;
// Layout-editor refresh: diagnose only. When Suborno is active, instances
// pick the new configuration up via registry notification/focus/keystroke
// reload, so no deactivate/reactivate cycle is performed. S_FALSE when
// another input method is active (session left untouched).
HRESULT RefreshActiveSubornoProfile() noexcept;
// Enable the single Suborno profile for the user and set it as the default
// input method: InstallLayoutOrTip(classicList, 0) installs the complete
// captured classic LANGID/KLID/TIP configuration, then
// SetDefaultLayoutOrTip(exact profile, 0) selects the default (documented psz
// format "0x0845:{CLSID}{ProfileGUID}"; no ILOT_DEFPROFILE multi-item ordering
// assumption; Mozc-inspired separation, Suborno's complete captured classic
// LANGID/KLID/TIP list is its own adaptation). Default selection is an
// installation preference applied until configured once, or an explicit user
// action (explicitUserAction); a later deliberate user choice of another
// default is respected on automatic calls. False when Suborno is not
// the default afterwards.
// forceReinstall re-runs InstallLayoutOrTip + SetDefaultLayoutOrTip even
// when enumeration already shows Suborno as default (install/provision
// and whole-desktop recovery only). Ordinary explicit layout selection
// passes false: reinstalling the default on every Top Bar click made
// layout switching visibly slow on a 4 GB PC.
bool EnsureSubornoIsDefaultTip(bool explicitUserAction = false,
                               bool forceReinstall = false) noexcept;

} // namespace suborno::tsf
