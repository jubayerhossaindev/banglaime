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

bool WaitForActiveInputProfile(
    const TF_INPUTPROCESSORPROFILE& expected,
    DWORD timeoutMilliseconds = 1500) noexcept {
  const ULONGLONG deadline = GetTickCount64() + timeoutMilliseconds;
  unsigned consecutiveMatches = 0;
  do {
    TF_INPUTPROCESSORPROFILE actual{};
    const HRESULT queryResult = QueryActiveInputProfileFresh(actual);
    if (queryResult == S_OK && IsSameInputProfile(actual, expected)) {
      // Require three independent COM observations. A single successful
      // ActivateProfile call or a transient profile-manager view is not proof
      // that the desktop's active input profile has actually changed.
      if (++consecutiveMatches >= 3) return true;
    } else {
      consecutiveMatches = 0;
    }

    // TSF profile-change notifications can be delivered through the STA queue.
    // Pump only this thread's queued messages while waiting for the independent
    // profile-manager observations to converge; the timeout remains bounded.
    const ULONGLONG now = GetTickCount64();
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

HRESULT RestoreWithManager(
    ITfInputProcessorProfileMgr* manager,
    const TF_INPUTPROCESSORPROFILE& profile) noexcept {
  if (!manager) return E_POINTER;
  DWORD flags = TF_IPPMF_FORSESSION;
  if (profile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR) {
    flags |= TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE;
    return manager->ActivateProfile(
        TF_PROFILETYPE_INPUTPROCESSOR, profile.langid, profile.clsid,
        profile.guidProfile, nullptr, flags);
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
  if (SUCCEEDED(result)) {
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
      // First ask TSF to activate the captured profile directly. Verify through
      // fresh profile-manager instances rather than trusting a possibly stale
      // view held by the manager that performed ActivateProfile.
      result = RestoreWithManager(manager, snapshot.profile);
      if (result == S_OK &&
          WaitForActiveInputProfile(snapshot.profile)) {
        result = S_OK;
      } else {
        if (result == S_OK) result = HRESULT_FROM_WIN32(ERROR_RETRY);

        TF_INPUTPROCESSORPROFILE currentProfile{};
        const HRESULT currentQuery = QueryActiveInputProfileFresh(currentProfile);
        const bool canRetryAfterDeactivation =
            snapshot.profile.dwProfileType == TF_PROFILETYPE_KEYBOARDLAYOUT &&
            currentQuery == S_OK &&
            currentProfile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR;

        bool deactivatedCurrentProcessor = false;
        if (canRetryAfterDeactivation) {
          const HRESULT deactivateResult = manager->DeactivateProfile(
              TF_PROFILETYPE_INPUTPROCESSOR,
              currentProfile.langid,
              currentProfile.clsid,
              currentProfile.guidProfile,
              nullptr,
              TF_IPPMF_FORSESSION);
          deactivatedCurrentProcessor = deactivateResult == S_OK;
          if (FAILED(deactivateResult) || deactivateResult == S_FALSE) {
            result = deactivateResult;
          }
        }

        if (deactivatedCurrentProcessor) {
          const HRESULT retryResult = RestoreWithManager(manager, snapshot.profile);
          if (retryResult == S_OK &&
              WaitForActiveInputProfile(snapshot.profile)) {
            result = S_OK;
          } else {
            result = retryResult == S_OK
                ? HRESULT_FROM_WIN32(ERROR_RETRY)
                : retryResult;
            if (hadInitialProfile) {
              const HRESULT rollbackResult =
                  RestoreWithManager(manager, initialProfile);
              if (rollbackResult != S_OK ||
                  !WaitForActiveInputProfile(initialProfile)) {
                OutputDebugStringW(
                    L"Suborno: failed to reactivate the original input profile after keyboard-layout restore failed.\n");
              }
            }
          }
        }
      }
    }

    // Final independent confirmation before reporting success to the caller.
    if (result == S_OK && !WaitForActiveInputProfile(snapshot.profile)) {
      result = HRESULT_FROM_WIN32(ERROR_RETRY);
    }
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
  if (SUCCEEDED(result)) {
    TF_INPUTPROCESSORPROFILE previousProfile{};
    const HRESULT captureResult =
        manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &previousProfile);
    const bool hadPreviousProfile = captureResult == S_OK;

    if (FAILED(captureResult) && captureResult != S_FALSE) {
      result = captureResult;
    } else {
      const bool isAlreadyActive =
          hadPreviousProfile &&
          previousProfile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
          previousProfile.langid == TEXTSERVICE_LANGID &&
          IsEqualCLSID(previousProfile.clsid, SubornoTSFCLSID) &&
          IsEqualGUID(previousProfile.guidProfile, *guid);

      bool deactivatedPrevious = false;
      if (isAlreadyActive) {
        result = manager->DeactivateProfile(
            TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID,
            SubornoTSFCLSID, *guid, nullptr, TF_IPPMF_FORSESSION);
        deactivatedPrevious = SUCCEEDED(result);
      }

      if (SUCCEEDED(result)) {
        const DWORD injectionMode = GetActivationFailureInjectionMode();
        if (injectionMode == 1) {
          // Fail before activation (used to verify same-profile recovery after
          // DeactivateProfile has already succeeded).
          result = E_FAIL;
        } else {
          constexpr DWORD flags = TF_IPPMF_ENABLEPROFILE | TF_IPPMF_FORSESSION |
              TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE;
          result = manager->ActivateProfile(
              TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID,
              SubornoTSFCLSID, *guid, nullptr, flags);
          if (injectionMode == 2 && SUCCEEDED(result)) {
            // Simulate a failure reported after Windows switched profiles so
            // the caller's rollback must restore its captured active profile.
            result = E_FAIL;
          }
        }
      }

      if (result != S_OK && deactivatedPrevious && hadPreviousProfile) {
        const HRESULT restoreResult = RestoreWithManager(manager, previousProfile);
        if (restoreResult != S_OK) {
          OutputDebugStringW(
              L"Suborno: failed to restore the previously active TSF profile after activation failure.\n");
        }
      }
    }
  }

  if (manager) manager->Release();
  if (ownsCom) CoUninitialize();
  return result;
}

}  // namespace suborno::tsf
