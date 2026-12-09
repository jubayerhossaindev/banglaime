// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF Compartment (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include "Private.h"

namespace suborno::tsf {

class Compartment {
 public:
  Compartment(IUnknown* punk, TfClientId tfClientId, REFGUID guidCompartment);
  ~Compartment();

  HRESULT GetBool(BOOL& value) const;
  HRESULT SetBool(BOOL value) const;
  HRESULT GetDword(DWORD& value) const;
  HRESULT SetDword(DWORD value) const;

 private:
  HRESULT AcquireCompartment(ITfCompartment** ppCompartment) const;

  IUnknown* punk_ = nullptr;
  TfClientId tfClientId_ = TF_CLIENTID_NULL;
  GUID guidCompartment_{};
};

using CompartmentCallbackFn = HRESULT (*)(void* pv, REFGUID guidCompartment);

class CompartmentEventSink final : public ITfCompartmentEventSink {
 public:
  CompartmentEventSink(CompartmentCallbackFn callback, void* pv);
  ~CompartmentEventSink() = default;

  STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void** ppvObj) override;
  STDMETHODIMP_(ULONG) AddRef() override;
  STDMETHODIMP_(ULONG) Release() override;
  STDMETHODIMP OnChange(_In_ REFGUID rguid) override;

  HRESULT Advise(IUnknown* punk, REFGUID guidCompartment);
  HRESULT Unadvise();

 private:
  ITfCompartment* pCompartment_ = nullptr;
  DWORD dwCookie_ = TF_INVALID_COOKIE;
  CompartmentCallbackFn callback_ = nullptr;
  void* pv_ = nullptr;
  LONG refCount_ = 1;
};

}  // namespace suborno::tsf
