// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
//
// COM in-process server surface of the Suborno TSF text service: the class
// factory handed out by DllGetClassObject, the DLL-wide reference count that
// drives DllCanUnloadNow, and the DllRegisterServer/DllUnregisterServer pair
// that sequences COM registration with TSF profile/category registration.
//
// Reference-count convention: g_dllRefCount starts at -1 (see Globals.cpp).
// Every live object and every server lock raises it by one, so the DLL may
// unload exactly while the count is negative again.

#include "Globals.h"
#include "Private.h"
#include "SubornoTSF.h"
#include "com/ComBoundary.h"

#include <new>

namespace suborno::tsf {
// Implemented in Register.cpp; declared here because this translation unit
// is the one that sequences them for (un)registration.
BOOL RegisterServer();
HRESULT UnregisterServer();
HRESULT RegisterProfiles();
HRESULT UnregisterProfiles();
HRESULT RegisterCategories();
HRESULT UnregisterCategories();
} // namespace suborno::tsf

namespace {

using CreatorFn = HRESULT (*)(IUnknown *, REFIID, void **);

// Scope guard for the DLL-wide critical section that serializes access to
// the shared class factory below.
class CriticalSectionGuard final {
public:
  CriticalSectionGuard() noexcept {
    EnterCriticalSection(&suborno::tsf::g_cs);
  }
  ~CriticalSectionGuard() {
    LeaveCriticalSection(&suborno::tsf::g_cs);
  }
  CriticalSectionGuard(const CriticalSectionGuard &) = delete;
  CriticalSectionGuard &operator=(const CriticalSectionGuard &) = delete;
};

// The single IClassFactory for the text service class. It owns no reference
// count of its own: AddRef/Release feed straight into the DLL-wide count,
// which is also what keeps the factory alive (see DestroyFactoryIfIdle).
class TextServiceClassFactory final : public IClassFactory {
public:
  explicit TextServiceClassFactory(CreatorFn creator) noexcept : creator_(creator) {}

  STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void **ppvObj) override {
    if (ppvObj == nullptr) {
      return E_INVALIDARG;
    }
    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IClassFactory)) {
      *ppvObj = static_cast<IClassFactory *>(this);
      DllAddRef();
      return S_OK;
    }
    *ppvObj = nullptr;
    return E_NOINTERFACE;
  }

  STDMETHODIMP_(ULONG) AddRef() override {
    DllAddRef();
    return ReportedRefCount();
  }

  STDMETHODIMP_(ULONG) Release() override {
    // DllRelease may destroy this factory once the count falls below zero,
    // so nothing may touch members after this call.
    DllRelease();
    return ReportedRefCount();
  }

  STDMETHODIMP CreateInstance(_In_opt_ IUnknown *pUnkOuter, _In_ REFIID riid,
                              _COM_Outptr_ void **ppvObj) override {
    return suborno::com::InvokeComBoundary(
        [this, pUnkOuter, riid, ppvObj] { return creator_(pUnkOuter, riid, ppvObj); });
  }

  STDMETHODIMP LockServer(BOOL fLock) override {
    if (fLock) {
      DllAddRef();
    } else {
      DllRelease();
    }
    return S_OK;
  }

private:
  // COM callers expect a count of live references; with the -1 idle
  // sentinel that is the raw DLL count plus one.
  static ULONG ReportedRefCount() {
    return static_cast<ULONG>(suborno::tsf::g_dllRefCount.load() + 1);
  }

  CreatorFn creator_;
};

// Created lazily by DllGetClassObject and destroyed by DllRelease once the
// DLL goes idle; both sides hold g_cs while touching this pointer.
TextServiceClassFactory *g_sharedFactory = nullptr;

void DestroyFactoryIfIdle() {
  const CriticalSectionGuard guard;
  // Re-check under the lock: another thread may have taken a fresh
  // reference (raising the count back to zero or above) in the meantime.
  if (g_sharedFactory != nullptr && suborno::tsf::g_dllRefCount.load() < 0) {
    delete g_sharedFactory;
    g_sharedFactory = nullptr;
  }
}

// Runs one registration step; on failure, undoes everything through
// DllUnregisterServer and reports the rollback failure if there was one,
// otherwise the step's own failure.
HRESULT RegisterStepOrRollback(HRESULT stepResult) {
  if (SUCCEEDED(stepResult)) {
    return S_OK;
  }
  const HRESULT rollbackResult = DllUnregisterServer();
  return FAILED(rollbackResult) ? rollbackResult : stepResult;
}

} // namespace

void DllAddRef() {
  suborno::tsf::g_dllRefCount.fetch_add(1, std::memory_order_relaxed);
}

void DllRelease() {
  const LONG remaining = suborno::tsf::g_dllRefCount.fetch_sub(1, std::memory_order_acq_rel) - 1;
  if (remaining < 0) {
    DestroyFactoryIfIdle();
  }
}

namespace {
HRESULT DllGetClassObjectImpl(REFCLSID rclsid, REFIID riid, void **ppv);
HRESULT DllUnregisterServerImpl();
HRESULT DllRegisterServerImpl();
} // namespace

_Check_return_ STDAPI DllGetClassObject(_In_ REFCLSID rclsid, _In_ REFIID riid,
                                        _Outptr_ void **ppv) {
  return suborno::com::InvokeComBoundary(
      [rclsid, riid, ppv] { return DllGetClassObjectImpl(rclsid, riid, ppv); });
}

namespace {
HRESULT DllGetClassObjectImpl(REFCLSID rclsid, REFIID riid, void **ppv) {
  if (ppv == nullptr) {
    return E_INVALIDARG;
  }
  *ppv = nullptr;

  if (!IsEqualGUID(rclsid, suborno::tsf::SubornoTSFCLSID)) {
    return CLASS_E_CLASSNOTAVAILABLE;
  }

  // Hold g_cs across creation and QueryInterface: the reference taken by
  // QueryInterface is what then keeps the shared factory alive, and without
  // the lock a concurrent final Release could destroy it in between.
  const CriticalSectionGuard guard;
  if (g_sharedFactory == nullptr) {
    g_sharedFactory =
        new (std::nothrow) TextServiceClassFactory(suborno::tsf::SubornoTSF::CreateInstance);
  }
  if (g_sharedFactory == nullptr) {
    return E_OUTOFMEMORY;
  }
  return g_sharedFactory->QueryInterface(riid, ppv);
}
} // namespace

STDAPI DllCanUnloadNow() {
  const LONG count = suborno::tsf::g_dllRefCount.load(std::memory_order_acquire);
  return count >= 0 ? S_FALSE : S_OK;
}

STDAPI DllUnregisterServer() {
  return suborno::com::InvokeComBoundary([] { return DllUnregisterServerImpl(); });
}

namespace {
HRESULT DllUnregisterServerImpl() {
  // Profiles and categories go first, COM registration last, stopping at
  // the first failure: if TSF data remains registered, the COM entry must
  // stay too so a later uninstall retry can still find and remove it.
  HRESULT hr = suborno::tsf::UnregisterProfiles();
  if (SUCCEEDED(hr)) {
    hr = suborno::tsf::UnregisterCategories();
  }
  if (SUCCEEDED(hr)) {
    hr = suborno::tsf::UnregisterServer();
  }
  return hr;
}
} // namespace

STDAPI DllRegisterServer() {
  return suborno::com::InvokeComBoundary([] { return DllRegisterServerImpl(); });
}

namespace {
HRESULT DllRegisterServerImpl() {
  if (!suborno::tsf::RegisterServer()) {
    return E_FAIL;
  }

  HRESULT hr = RegisterStepOrRollback(suborno::tsf::RegisterProfiles());
  if (FAILED(hr)) {
    return hr;
  }

  hr = RegisterStepOrRollback(suborno::tsf::RegisterCategories());
  if (FAILED(hr)) {
    return hr;
  }

  return S_OK;
}
} // namespace
