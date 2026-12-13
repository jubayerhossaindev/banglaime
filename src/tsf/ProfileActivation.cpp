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

bool ShouldInjectActivationFailure() noexcept {
#if defined(SUBORNO_TSF_TESTING)
  wchar_t value[2]{};
  const DWORD length = GetEnvironmentVariableW(
      L"SUBORNO_TSF_TEST_FAIL_ACTIVATION", value, ARRAYSIZE(value));
  return length > 0 && value[0] != L'0';
#else
  return false;
#endif
}

HRESULT RestoreWithManager(
    ITfInputProcessorProfileMgr* manager,
    const TF_INPUTPROCESSORPROFILE& profile) noexcept {
  if (!manager) return E_POINTER;
  const DWORD flags = TF_IPPMF_FORSESSION |
      (profile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR
           ? TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE : 0);
  if (profile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR) {
    return manager->ActivateProfile(
        TF_PROFILETYPE_INPUTPROCESSOR, profile.langid, profile.clsid,
        profile.guidProfile, nullptr, flags);
  }
  if (profile.dwProfileType == TF_PROFILETYPE_KEYBOARDLAYOUT) {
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
  if (SUCCEEDED(result)) result = RestoreWithManager(manager, snapshot.profile);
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
        if (ShouldInjectActivationFailure()) {
          result = E_FAIL;
        } else {
          constexpr DWORD flags = TF_IPPMF_ENABLEPROFILE | TF_IPPMF_FORSESSION |
              TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE;
          result = manager->ActivateProfile(
              TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID,
              SubornoTSFCLSID, *guid, nullptr, flags);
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
