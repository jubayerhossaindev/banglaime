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
}
HRESULT ActivateLayoutProfile(suborno::engine::LayoutId layout) noexcept {
  const GUID* guid = ProfileGuidForLayout(layout);
  if (!guid) return E_INVALIDARG;
  const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const bool ownsCom = comResult == S_OK || comResult == S_FALSE;
  if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE) return comResult;
  ITfInputProcessorProfileMgr* manager = nullptr;
  HRESULT result = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
      CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfileMgr,
      reinterpret_cast<void**>(&manager));
  if (SUCCEEDED(result) && !manager) result = E_UNEXPECTED;
  if (SUCCEEDED(result)) {
    // Activating the already-active profile is a no-op on some Windows builds.
    // Suborno's Top Bar also uses profile activation to publish a changed IME
    // enabled state to the in-process TSF service. Force a real transition when
    // the requested profile is already active so OnActivated reloads the
    // persisted settings instead of leaving the service with a stale mode.
    TF_INPUTPROCESSORPROFILE activeProfile{};
    const HRESULT activeProfileResult =
        manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile);
    const bool isAlreadyActive =
        activeProfileResult == S_OK &&
        activeProfile.langid == TEXTSERVICE_LANGID &&
        IsEqualCLSID(activeProfile.clsid, SubornoTSFCLSID) &&
        IsEqualGUID(activeProfile.guidProfile, *guid);

    if (isAlreadyActive) {
      result = manager->DeactivateProfile(
          TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID,
          SubornoTSFCLSID, *guid, nullptr, TF_IPPMF_FORSESSION);
    }

    if (SUCCEEDED(result)) {
      constexpr DWORD flags = TF_IPPMF_ENABLEPROFILE | TF_IPPMF_FORSESSION |
          TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE;
      result = manager->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR,
          TEXTSERVICE_LANGID, SubornoTSFCLSID, *guid, nullptr, flags);
    }
  }
  if (manager) manager->Release();
  if (ownsCom) CoUninitialize();
  return result;
}
}  // namespace suborno::tsf
