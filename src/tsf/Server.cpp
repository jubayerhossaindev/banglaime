// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF Server.cpp (Copyright (C) 2026 Jayed Ahsan Saad)

#include "Private.h"
#include "Globals.h"
#include "SubornoTSF.h"

#include <new>

namespace suborno::tsf {
BOOL RegisterServer();
void WriteTsfRegistrationDiagnostic(const char* stage, HRESULT status);
void UnregisterServer();
BOOL RemoveAllWindowsInputProfiles();
void UnregisterProfiles();
BOOL RegisterCategories();
void UnregisterCategories();
}  // namespace suborno::tsf

void DllAddRef() {
  suborno::tsf::g_dllRefCount.fetch_add(1, std::memory_order_relaxed);
}

class CClassFactory final : public IClassFactory {
 public:
  CClassFactory(REFCLSID rclsid, HRESULT (*pfnCreate)(IUnknown*, REFIID, void**))
      : rclsid_(rclsid), pfnCreate_(pfnCreate) {}

  STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void** ppvObj) override {
    if (!ppvObj) return E_INVALIDARG;
    if (IsEqualIID(riid, IID_IClassFactory) || IsEqualIID(riid, IID_IUnknown)) {
      *ppvObj = static_cast<IClassFactory*>(this);
      DllAddRef();
      return S_OK;
    }
    *ppvObj = nullptr;
    return E_NOINTERFACE;
  }

  STDMETHODIMP_(ULONG) AddRef() override {
    DllAddRef();
    return static_cast<ULONG>(suborno::tsf::g_dllRefCount.load() + 1);
  }

  STDMETHODIMP_(ULONG) Release() override {
    DllRelease();
    return static_cast<ULONG>(suborno::tsf::g_dllRefCount.load() + 1);
  }

  STDMETHODIMP CreateInstance(_In_opt_ IUnknown* pUnkOuter,
                              _In_ REFIID riid,
                              _COM_Outptr_ void** ppvObj) override {
    return pfnCreate_(pUnkOuter, riid, ppvObj);
  }

  STDMETHODIMP LockServer(BOOL fLock) override {
    if (fLock) {
      DllAddRef();
    } else {
      DllRelease();
    }
    return S_OK;
  }

  CLSID rclsid_;
  HRESULT (*pfnCreate_)(IUnknown*, REFIID, void**);
};

static CClassFactory* g_classFactory = nullptr;

void DllRelease() {
  if (suborno::tsf::g_dllRefCount.fetch_sub(1, std::memory_order_acq_rel) - 1 < 0) {
    EnterCriticalSection(&suborno::tsf::g_cs);
    if (g_classFactory != nullptr && suborno::tsf::g_dllRefCount.load() < 0) {
      delete g_classFactory;
      g_classFactory = nullptr;
    }
    LeaveCriticalSection(&suborno::tsf::g_cs);
  }
}

_Check_return_ STDAPI DllGetClassObject(_In_ REFCLSID rclsid,
                                         _In_ REFIID riid,
                                         _Outptr_ void** ppv) {
  if (!ppv) return E_INVALIDARG;
  *ppv = nullptr;

  if (!IsEqualGUID(rclsid, suborno::tsf::SubornoTSFCLSID)) {
    return CLASS_E_CLASSNOTAVAILABLE;
  }

  // Keep the factory protected until QueryInterface has taken its reference.
  // Otherwise the final Release can delete the shared factory between the
  // pointer read and QueryInterface, leaving this call with a dangling pointer.
  EnterCriticalSection(&suborno::tsf::g_cs);
  if (g_classFactory == nullptr) {
    g_classFactory = new (std::nothrow)
        CClassFactory(suborno::tsf::SubornoTSFCLSID, suborno::tsf::SubornoTSF::CreateInstance);
  }
  if (g_classFactory == nullptr) {
    LeaveCriticalSection(&suborno::tsf::g_cs);
    return E_OUTOFMEMORY;
  }
  const HRESULT hr = g_classFactory->QueryInterface(riid, ppv);
  LeaveCriticalSection(&suborno::tsf::g_cs);
  return hr;
}

STDAPI DllCanUnloadNow() {
  return (suborno::tsf::g_dllRefCount.load(std::memory_order_acquire) >= 0) ? S_FALSE : S_OK;
}

STDAPI DllUnregisterServer() {
  suborno::tsf::UnregisterProfiles();
  suborno::tsf::UnregisterCategories();
  suborno::tsf::UnregisterServer();
  return S_OK;
}

STDAPI DllRegisterServer() {
  const BOOL serverRegistered = suborno::tsf::RegisterServer();
  suborno::tsf::WriteTsfRegistrationDiagnostic(
      "DllRegisterServer.RegisterServer", serverRegistered ? S_OK : E_FAIL);
  if (!serverRegistered) {
    DllUnregisterServer();
    return E_FAIL;
  }

  const BOOL profilesRemoved = suborno::tsf::RemoveAllWindowsInputProfiles();
  suborno::tsf::WriteTsfRegistrationDiagnostic(
      "DllRegisterServer.RemoveAllWindowsInputProfiles", profilesRemoved ? S_OK : E_FAIL);
  if (!profilesRemoved) {
    DllUnregisterServer();
    return E_FAIL;
  }

  const BOOL categoriesRegistered = suborno::tsf::RegisterCategories();
  suborno::tsf::WriteTsfRegistrationDiagnostic(
      "DllRegisterServer.RegisterCategories", categoriesRegistered ? S_OK : E_FAIL);
  if (!categoriesRegistered) {
    DllUnregisterServer();
    return E_FAIL;
  }

  suborno::tsf::WriteTsfRegistrationDiagnostic("DllRegisterServer.Success", S_OK);
  return S_OK;
}
