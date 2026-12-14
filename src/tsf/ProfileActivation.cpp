// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "ProfileActivation.h"
#include "Globals.h"

#include <msctf.h>
#include <objbase.h>

namespace suborno::tsf {
namespace {

const GUID* ProfileGuidForLayout(suborno::engine::LayoutId layout) noexcept {
  using suborno::engine::LayoutId;
  switch (layout) {
    case LayoutId::BornoPhonetic: return &GuidProfileSuborno;
    case LayoutId::AvroPhonetic: return &GuidProfileAvroPhonetic;
    case LayoutId::Khipro: return &GuidProfileKhipro;
    case LayoutId::National: return &GuidProfileNational;
    case LayoutId::Probhat: return &GuidProfileProbhat;
    default: return nullptr;
  }
}

HRESULT CreateProfileManager(ITfInputProcessorProfileMgr** manager) noexcept {
  if (!manager) return E_POINTER;
  *manager = nullptr;
  const HRESULT result = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(manager));
  if (SUCCEEDED(result) && !*manager) return E_UNEXPECTED;
  return result;
}

HRESULT GetCurrentInputLanguage(LANGID* languageId) noexcept {
  if (!languageId) return E_POINTER;
  *languageId = 0;
  ITfInputProcessorProfiles* profiles = nullptr;
  HRESULT result = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
  if (SUCCEEDED(result) && profiles) {
    result = profiles->GetCurrentLanguage(languageId);
  } else if (SUCCEEDED(result)) {
    result = E_UNEXPECTED;
  }
  if (profiles) profiles->Release();
  return result;
}

DWORD GetActivationFailureInjectionMode() noexcept {
#if defined(SUBORNO_TSF_TESTING)
  wchar_t value[2]{};
  const DWORD length = GetEnvironmentVariableW(
      L"SUBORNO_TSF_TEST_FAIL_ACTIVATION", value, ARRAYSIZE(value));
  if (length > 0 && value[0] >= L'1' && value[0] <= L'2') {
    return static_cast<DWORD>(value[0] - L'0');
  }
#endif
  return 0;
}

bool IsSameInputProfile(
    const TF_INPUTPROCESSORPROFILE& left,
    const TF_INPUTPROCESSORPROFILE& right) noexcept {
  if (left.dwProfileType != right.dwProfileType ||
      left.langid != right.langid) {
    return false;
  }
  if (left.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR) {
    return IsEqualCLSID(left.clsid, right.clsid) &&
        IsEqualGUID(left.guidProfile, right.guidProfile);
  }
  if (left.dwProfileType == TF_PROFILETYPE_KEYBOARDLAYOUT) {
    return left.hkl == right.hkl;
  }
  return false;
}

HRESULT QueryActiveInputProfile(
    ITfInputProcessorProfileMgr* manager,
    TF_INPUTPROCESSORPROFILE& profile) noexcept {
  if (!manager) return E_POINTER;
  profile = {};
  return manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &profile);
}

HRESULT QueryActiveInputProfileFresh(
    TF_INPUTPROCESSORPROFILE& profile) noexcept {
  ITfInputProcessorProfileMgr* freshManager = nullptr;
  HRESULT result = CreateProfileManager(&freshManager);
  if (SUCCEEDED(result) && freshManager) {
    result = QueryActiveInputProfile(freshManager, profile);
  }
  if (freshManager) freshManager->Release();
  return result;
}

bool IsExpectedActiveSubornoProfile(
    const TF_INPUTPROCESSORPROFILE& profile,
    REFGUID expectedProfile) noexcept {
  return profile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
      profile.langid == TEXTSERVICE_LANGID &&
      IsEqualCLSID(profile.clsid, SubornoTSFCLSID) &&
      IsEqualGUID(profile.guidProfile, expectedProfile) &&
      (profile.dwFlags & TF_IPP_FLAG_ACTIVE) != 0 &&
      (profile.dwFlags & TF_IPP_FLAG_ENABLED) != 0;
}

bool WaitForActiveSubornoProfile(
    REFGUID expectedProfile, DWORD timeoutMilliseconds = 10000) noexcept {
  // Do not verify activation with GetActiveLanguageProfile from the caller's
  // own text-service context. Observe the actual active keyboard profile
  // through a fresh profile-manager instance, matching the independent
  // observer check used by Windows TSF clients.
  const ULONGLONG deadline = GetTickCount64() + timeoutMilliseconds;
  ULONGLONG firstMatchAt = 0;
  unsigned consecutiveMatches = 0;
  do {
    TF_INPUTPROCESSORPROFILE active{};
    const HRESULT queryResult = QueryActiveInputProfileFresh(active);
    const ULONGLONG now = GetTickCount64();
    if (queryResult == S_OK &&
        IsExpectedActiveSubornoProfile(active, expectedProfile)) {
      if (consecutiveMatches == 0) firstMatchAt = now;
      ++consecutiveMatches;
      if (consecutiveMatches >= 3 && now - firstMatchAt >= 1000ULL) {
        return true;
      }
    } else {
      consecutiveMatches = 0;
      firstMatchAt = 0;
    }

    if (now >= deadline) break;
    const DWORD remaining = static_cast<DWORD>(
        (deadline - now) > 100ULL ? 100ULL : (deadline - now));
    MsgWaitForMultipleObjectsEx(0, nullptr, remaining, QS_ALLINPUT,
                                MWMO_INPUTAVAILABLE);
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
      if (message.message == WM_QUIT) {
        PostQuitMessage(static_cast<int>(message.wParam));
        return false;
      }
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
  } while (GetTickCount64() <= deadline);
  return false;
}

bool WaitForActiveInputProfile(
    const TF_INPUTPROCESSORPROFILE& expected,
    DWORD timeoutMilliseconds = 3000) noexcept {
  const ULONGLONG deadline = GetTickCount64() + timeoutMilliseconds;
  ULONGLONG firstMatchAt = 0;
  unsigned consecutiveMatches = 0;
  do {
    TF_INPUTPROCESSORPROFILE actual{};
    const HRESULT queryResult = QueryActiveInputProfileFresh(actual);
    const ULONGLONG now = GetTickCount64();
    if (queryResult == S_OK && IsSameInputProfile(actual, expected)) {
      // Require a sustained series of independent observations. A single
      // ActivateProfile S_OK or a brief intermediate profile is not recovery.
      if (consecutiveMatches == 0) firstMatchAt = now;
      ++consecutiveMatches;
      if (consecutiveMatches >= 5 && now - firstMatchAt >= 300ULL) {
        return true;
      }
    } else {
      consecutiveMatches = 0;
      firstMatchAt = 0;
    }

    // TSF profile-change notifications can be delivered through the STA queue.
    // Pump only this thread's queued messages while waiting for stable state.
    if (now >= deadline) break;
    const DWORD remaining = static_cast<DWORD>(
        (deadline - now) > 75ULL ? 75ULL : (deadline - now));
    MsgWaitForMultipleObjectsEx(0, nullptr, remaining, QS_ALLINPUT,
                                MWMO_INPUTAVAILABLE);
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
      if (message.message == WM_QUIT) {
        PostQuitMessage(static_cast<int>(message.wParam));
        return false;
      }
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
  } while (GetTickCount64() <= deadline);
  return false;
}

bool WaitForActiveInputProfileChange(
    const TF_INPUTPROCESSORPROFILE& previous,
    DWORD timeoutMilliseconds = 2000) noexcept {
  const ULONGLONG deadline = GetTickCount64() + timeoutMilliseconds;
  ULONGLONG firstChangeAt = 0;
  unsigned consecutiveChanges = 0;
  do {
    TF_INPUTPROCESSORPROFILE actual{};
    const HRESULT queryResult = QueryActiveInputProfileFresh(actual);
    const ULONGLONG now = GetTickCount64();
    if (queryResult == S_FALSE) return true;
    if (queryResult == S_OK && !IsSameInputProfile(actual, previous)) {
      if (consecutiveChanges == 0) firstChangeAt = now;
      ++consecutiveChanges;
      if (consecutiveChanges >= 3 && now - firstChangeAt >= 100ULL) {
        return true;
      }
    } else {
      consecutiveChanges = 0;
      firstChangeAt = 0;
    }

    if (now >= deadline) break;
    const DWORD remaining = static_cast<DWORD>(
        (deadline - now) > 75ULL ? 75ULL : (deadline - now));
    MsgWaitForMultipleObjectsEx(0, nullptr, remaining, QS_ALLINPUT,
                                MWMO_INPUTAVAILABLE);
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
      if (message.message == WM_QUIT) {
        PostQuitMessage(static_cast<int>(message.wParam));
        return false;
      }
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
  } while (GetTickCount64() <= deadline);
  return false;
}

HRESULT DeactivateActiveSubornoProfilesForSession(
    ITfInputProcessorProfileMgr* manager) noexcept {
  if (!manager) return E_POINTER;

  // Suborno exposes five selectable GUID profiles under one CLSID. Windows
  // may choose a sibling Suborno profile immediately after the active one is
  // deactivated. Walk those session-wide transitions until no Suborno TIP is
  // active, then the captured built-in keyboard profile can become active.
  // Do not pass TF_IPPMF_DISABLEPROFILE: each profile must remain enabled.
  constexpr unsigned kMaximumSubornoProfiles = 5;
  for (unsigned attempt = 0; attempt < kMaximumSubornoProfiles; ++attempt) {
    TF_INPUTPROCESSORPROFILE active{};
    const HRESULT queryResult = QueryActiveInputProfileFresh(active);
    if (queryResult == S_FALSE) return S_OK;
    if (queryResult != S_OK) return queryResult;

    if (active.dwProfileType != TF_PROFILETYPE_INPUTPROCESSOR ||
        !IsEqualCLSID(active.clsid, SubornoTSFCLSID)) {
      return S_OK;
    }

    const HRESULT deactivateResult = manager->DeactivateProfile(
        TF_PROFILETYPE_INPUTPROCESSOR, active.langid, active.clsid,
        active.guidProfile, nullptr, TF_IPPMF_FORSESSION);
    if (deactivateResult != S_OK) {
      return FAILED(deactivateResult)
          ? deactivateResult
          : HRESULT_FROM_WIN32(ERROR_RETRY);
    }

    if (!WaitForActiveInputProfileChange(active)) {
      return HRESULT_FROM_WIN32(ERROR_RETRY);
    }
  }

  TF_INPUTPROCESSORPROFILE remaining{};
  const HRESULT finalQuery = QueryActiveInputProfileFresh(remaining);
  if (finalQuery == S_FALSE) return S_OK;
  if (finalQuery != S_OK) return finalQuery;
  if (remaining.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
      IsEqualCLSID(remaining.clsid, SubornoTSFCLSID)) {
    return HRESULT_FROM_WIN32(ERROR_RETRY);
  }
  return S_OK;
}

HRESULT RestoreWithManager(
    ITfInputProcessorProfileMgr* manager,
    const TF_INPUTPROCESSORPROFILE& profile) noexcept {
  if (!manager) return E_POINTER;
  DWORD flags = TF_IPPMF_FORSESSION;
  if (profile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR) {
    return manager->ActivateProfile(
        TF_PROFILETYPE_INPUTPROCESSOR, profile.langid, profile.clsid,
        profile.guidProfile, nullptr, flags | TF_IPPMF_ENABLEPROFILE);
  }
  if (profile.dwProfileType == TF_PROFILETYPE_KEYBOARDLAYOUT) {
    // The captured keyboard layout was already enabled, but explicitly keep
    // it enabled for this user when restoring it from a text-service profile.
    flags |= TF_IPPMF_ENABLEPROFILE;
    return manager->ActivateProfile(
        TF_PROFILETYPE_KEYBOARDLAYOUT, profile.langid, CLSID_NULL,
        GUID_NULL, profile.hkl, flags);
  }
  return E_INVALIDARG;
}


}  // namespace

HRESULT CaptureActiveInputProfile(ActiveInputProfile& snapshot) noexcept {
  snapshot = {};
  const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const bool ownsCom = comResult == S_OK || comResult == S_FALSE;
  if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE) return comResult;

  ITfInputProcessorProfileMgr* manager = nullptr;
  HRESULT result = CreateProfileManager(&manager);
  if (SUCCEEDED(result)) {
    result = manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &snapshot.profile);
    if (result == S_OK) {
      snapshot.valid = true;
    } else if (result == S_FALSE) {
      snapshot.valid = false;
    }
  }
  if (manager) manager->Release();
  if (ownsCom) CoUninitialize();
  return result;
}

HRESULT RestoreActiveInputProfile(const ActiveInputProfile& snapshot) noexcept {
  if (!snapshot.valid) return S_FALSE;

  const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const bool ownsCom = comResult == S_OK || comResult == S_FALSE;
  if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE) return comResult;

  ITfInputProcessorProfileMgr* manager = nullptr;
  HRESULT result = CreateProfileManager(&manager);
  if (SUCCEEDED(result) && manager) {
    TF_INPUTPROCESSORPROFILE initialProfile{};
    const HRESULT initialQuery = QueryActiveInputProfileFresh(initialProfile);
    const bool hadInitialProfile = initialQuery == S_OK;

    if (FAILED(initialQuery) && initialQuery != S_FALSE) {
      result = initialQuery;
    } else if (hadInitialProfile &&
               IsSameInputProfile(initialProfile, snapshot.profile) &&
               WaitForActiveInputProfile(snapshot.profile)) {
      result = S_OK;
    } else {
      // When leaving Suborno for a captured Windows keyboard layout, TSF can
      // activate another enabled Suborno GUID as soon as the current one is
      // deactivated. Deactivate the active Suborno profile transitions one at
      // a time for the whole desktop, without disabling or unregistering any
      // profile, before activating the exact captured keyboard layout.
      bool restored = false;
      HRESULT transitionResult = S_OK;
      if (snapshot.profile.dwProfileType == TF_PROFILETYPE_KEYBOARDLAYOUT &&
          hadInitialProfile &&
          initialProfile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
          IsEqualCLSID(initialProfile.clsid, SubornoTSFCLSID)) {
        transitionResult = DeactivateActiveSubornoProfilesForSession(manager);
      }
      if (transitionResult == S_OK) {
        transitionResult = RestoreWithManager(manager, snapshot.profile);
      }
      if (transitionResult == S_OK) {
        restored = WaitForActiveInputProfile(snapshot.profile);
        if (!restored) {
          transitionResult = HRESULT_FROM_WIN32(ERROR_RETRY);
        }
      }

      if (restored) {
        result = S_OK;
      } else {
        result = FAILED(transitionResult)
            ? transitionResult
            : HRESULT_FROM_WIN32(ERROR_RETRY);

        // A failed restore must never strand the user without their original
        // input method. Re-activate the exact profile observed before mutation.
        if (hadInitialProfile) {
          const HRESULT rollbackResult =
              RestoreWithManager(manager, initialProfile);
          if (rollbackResult != S_OK ||
              !WaitForActiveInputProfile(initialProfile)) {
            OutputDebugStringW(
                L"Suborno: failed to restore the original input profile after a recovery failure.\\n");
          }
        }
      }
    }

    // Confirm once more through fresh manager instances before returning S_OK.
    if (result == S_OK && !WaitForActiveInputProfile(snapshot.profile)) {
      result = HRESULT_FROM_WIN32(ERROR_RETRY);
    }
  } else if (SUCCEEDED(result)) {
    result = E_UNEXPECTED;
  }

  if (manager) manager->Release();
  if (ownsCom) CoUninitialize();
  return result;
}

HRESULT ActivateLayoutProfile(suborno::engine::LayoutId layout) noexcept {
  const GUID* guid = ProfileGuidForLayout(layout);
  if (!guid) return E_INVALIDARG;
  const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const bool ownsCom = comResult == S_OK || comResult == S_FALSE;
  if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE) return comResult;

  ITfInputProcessorProfileMgr* manager = nullptr;
  HRESULT result = CreateProfileManager(&manager);
  LANGID activationLanguageId = 0;
  if (SUCCEEDED(result)) {
    result = GetCurrentInputLanguage(&activationLanguageId);
    if (result == S_OK && activationLanguageId != TEXTSERVICE_LANGID) {
      // BornoTSF owns a Bengali (Bangladesh) profile. TSF cannot immediately
      // activate it while an unrelated input language (for example en-US)
      // is current. Do not synthesize a 0x0409 profile alias.
      result = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    }
  }
  if (SUCCEEDED(result)) {
    TF_INPUTPROCESSORPROFILE previousProfile{};
    const HRESULT captureResult =
        manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &previousProfile);
    const bool hadPreviousProfile = captureResult == S_OK;

    if (FAILED(captureResult) && captureResult != S_FALSE) {
      result = captureResult;
    } else {
      TF_INPUTPROCESSORPROFILE activeSubornoProfile{};
      const HRESULT activeSubornoResult =
          QueryActiveInputProfileFresh(activeSubornoProfile);
      const bool isAlreadyActive =
          activeSubornoResult == S_OK &&
          IsExpectedActiveSubornoProfile(activeSubornoProfile, *guid);

      if (FAILED(activeSubornoResult) && activeSubornoResult != S_FALSE) {
        result = activeSubornoResult;
      } else if (isAlreadyActive) {
        result = manager->DeactivateProfile(
            TF_PROFILETYPE_INPUTPROCESSOR, activationLanguageId,
            SubornoTSFCLSID, *guid, nullptr, TF_IPPMF_FORSESSION);
      }

      DWORD injectionMode = 0;
      if (SUCCEEDED(result)) {
        injectionMode = GetActivationFailureInjectionMode();
        if (injectionMode == 1) {
          // Fail before activation (used to verify same-profile recovery after
          // DeactivateProfile has already succeeded).
          result = E_FAIL;
        } else {
          // This profile belongs to Bengali (Bangladesh), while the
          // registered substitute is the built-in English (US) keyboard.
          // Allow TSF to defer activation for desktop threads whose current
          // input language has not switched to 0x0845 yet. The focused target
          // application receives WM_INPUTLANGCHANGEREQUEST when the user
          // selects the Bengali input method; TSF then activates this profile
          // there and keeps the registered US substitute HKL for physical keys.
          constexpr DWORD flags = TF_IPPMF_ENABLEPROFILE |
              TF_IPPMF_FORSESSION | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE;
          result = manager->ActivateProfile(
              TF_PROFILETYPE_INPUTPROCESSOR, activationLanguageId,
              SubornoTSFCLSID, *guid, nullptr, flags);
          if (injectionMode == 2 && SUCCEEDED(result)) {
            // Simulate a failure reported after Windows switched profiles so
            // the caller's rollback must restore its captured active profile.
            result = E_FAIL;
          }
        }
      }

      if (result == S_OK && injectionMode != 2 &&
          !WaitForActiveSubornoProfile(*guid)) {
        result = HRESULT_FROM_WIN32(ERROR_RETRY);
      }

      // Restore the exact previous profile after any real activation failure,
      // including partial transitions where ActivateProfile returned S_OK but
      // the requested profile never became stably active. Injection mode 2 is
      // deliberately excluded so caller-level rollback is exercised.
      if (result != S_OK && hadPreviousProfile && injectionMode != 2) {
        ActiveInputProfile previousSnapshot{};
        previousSnapshot.profile = previousProfile;
        previousSnapshot.valid = true;
        const HRESULT restoreResult = RestoreActiveInputProfile(previousSnapshot);
        if (restoreResult != S_OK ||
            !WaitForActiveInputProfile(previousProfile)) {
          OutputDebugStringW(
              L"Suborno: failed to restore the previously active input profile after activation failure.\n");
        }
      }
    }
  }

  if (manager) manager->Release();
  if (ownsCom) CoUninitialize();
  return result;
}

}  // namespace suborno::tsf
