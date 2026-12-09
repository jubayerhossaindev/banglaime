// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF Compartment (Copyright (C) 2026 Jayed Ahsan Saad)

#include "Compartment.h"

namespace suborno::tsf {

Compartment::Compartment(IUnknown* punk, TfClientId tfClientId, REFGUID guidCompartment)
    : punk_(punk), tfClientId_(tfClientId), guidCompartment_(guidCompartment) {
  if (punk_) punk_->AddRef();
}

Compartment::~Compartment() {
  if (punk_) {
    punk_->Release();
    punk_ = nullptr;
  }
}

HRESULT Compartment::AcquireCompartment(ITfCompartment** ppCompartment) const {
  if (!ppCompartment) return E_INVALIDARG;
  *ppCompartment = nullptr;
  if (!punk_) return E_FAIL;

  ITfCompartmentMgr* pMgr = nullptr;
  HRESULT hr = punk_->QueryInterface(IID_ITfCompartmentMgr, reinterpret_cast<void**>(&pMgr));
  if (FAILED(hr) || !pMgr) return hr;

  hr = pMgr->GetCompartment(guidCompartment_, ppCompartment);
  pMgr->Release();
  return hr;
}

HRESULT Compartment::GetBool(BOOL& value) const {
  value = FALSE;
  ITfCompartment* pComp = nullptr;
  HRESULT hr = AcquireCompartment(&pComp);
  if (FAILED(hr) || !pComp) return hr;

  VARIANT var{};
  VariantInit(&var);
  hr = pComp->GetValue(&var);
  if (hr == S_OK && var.vt == VT_I4) {
    value = (var.lVal != 0) ? TRUE : FALSE;
  } else if (hr == S_FALSE) {
    value = FALSE;
  }
  VariantClear(&var);
  pComp->Release();
  return hr;
}

HRESULT Compartment::SetBool(BOOL value) const {
  ITfCompartment* pComp = nullptr;
  HRESULT hr = AcquireCompartment(&pComp);
  if (FAILED(hr) || !pComp) return hr;

  VARIANT var{};
  var.vt = VT_I4;
  var.lVal = value ? 1 : 0;
  hr = pComp->SetValue(tfClientId_, &var);
  pComp->Release();
  return hr;
}

HRESULT Compartment::GetDword(DWORD& value) const {
  value = 0;
  ITfCompartment* pComp = nullptr;
  HRESULT hr = AcquireCompartment(&pComp);
  if (FAILED(hr) || !pComp) return hr;

  VARIANT var{};
  VariantInit(&var);
  hr = pComp->GetValue(&var);
  if (hr == S_OK && var.vt == VT_I4) {
    value = static_cast<DWORD>(var.lVal);
  }
  VariantClear(&var);
  pComp->Release();
  return hr;
}

HRESULT Compartment::SetDword(DWORD value) const {
  ITfCompartment* pComp = nullptr;
  HRESULT hr = AcquireCompartment(&pComp);
  if (FAILED(hr) || !pComp) return hr;

  VARIANT var{};
  var.vt = VT_I4;
  var.lVal = static_cast<LONG>(value);
  hr = pComp->SetValue(tfClientId_, &var);
  pComp->Release();
  return hr;
}

CompartmentEventSink::CompartmentEventSink(CompartmentCallbackFn callback, void* pv)
    : callback_(callback), pv_(pv) {}

STDMETHODIMP CompartmentEventSink::QueryInterface(REFIID riid, _Outptr_ void** ppvObj) {
  if (!ppvObj) return E_INVALIDARG;
  if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfCompartmentEventSink)) {
    *ppvObj = static_cast<ITfCompartmentEventSink*>(this);
    AddRef();
    return S_OK;
  }
  *ppvObj = nullptr;
  return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) CompartmentEventSink::AddRef() {
  return static_cast<ULONG>(InterlockedIncrement(&refCount_));
}

STDMETHODIMP_(ULONG) CompartmentEventSink::Release() {
  const LONG cr = InterlockedDecrement(&refCount_);
  if (cr == 0) {
    delete this;
  }
  return static_cast<ULONG>(cr);
}

STDMETHODIMP CompartmentEventSink::OnChange(_In_ REFGUID rguid) {
  if (callback_) {
    return callback_(pv_, rguid);
  }
  return S_OK;
}

HRESULT CompartmentEventSink::Advise(IUnknown* punk, REFGUID guidCompartment) {
  if (!punk) return E_INVALIDARG;
  ITfCompartmentMgr* pMgr = nullptr;
  HRESULT hr = punk->QueryInterface(IID_ITfCompartmentMgr, reinterpret_cast<void**>(&pMgr));
  if (FAILED(hr) || !pMgr) return hr;

  hr = pMgr->GetCompartment(guidCompartment, &pCompartment_);
  pMgr->Release();
  if (FAILED(hr) || !pCompartment_) return hr;

  ITfSource* pSource = nullptr;
  hr = pCompartment_->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&pSource));
  if (SUCCEEDED(hr) && pSource) {
    hr = pSource->AdviseSink(IID_ITfCompartmentEventSink,
                             static_cast<ITfCompartmentEventSink*>(this), &dwCookie_);
    pSource->Release();
  }
  if (FAILED(hr)) {
    pCompartment_->Release();
    pCompartment_ = nullptr;
  }
  return hr;
}

HRESULT CompartmentEventSink::Unadvise() {
  if (!pCompartment_) return S_OK;
  if (dwCookie_ != TF_INVALID_COOKIE) {
    ITfSource* pSource = nullptr;
    if (SUCCEEDED(pCompartment_->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&pSource))) &&
        pSource) {
      pSource->UnadviseSink(dwCookie_);
      pSource->Release();
    }
    dwCookie_ = TF_INVALID_COOKIE;
  }
  pCompartment_->Release();
  pCompartment_ = nullptr;
  return S_OK;
}

}  // namespace suborno::tsf
