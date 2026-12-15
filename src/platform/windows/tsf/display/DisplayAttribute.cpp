// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF DisplayAttribute (Copyright (C) 2026 Jayed Ahsan Saad)

#include "DisplayAttribute.h"
#include "Globals.h"

namespace suborno::tsf {

const TF_DISPLAYATTRIBUTE kInputDisplayAttr = [] {
  TF_DISPLAYATTRIBUTE attr{};
  attr.crText.type = TF_CT_NONE;
  attr.crText.cr = 0;
  attr.crBk.type = TF_CT_NONE;
  attr.crBk.cr = 0;
  attr.lsStyle = TF_LS_DOT;
  attr.fBoldLine = FALSE;
  attr.crLine.type = TF_CT_NONE;
  attr.crLine.cr = 0;
  attr.bAttr = TF_ATTR_INPUT;
  return attr;
}();

const TF_DISPLAYATTRIBUTE kConvertedDisplayAttr = [] {
  TF_DISPLAYATTRIBUTE attr{};
  attr.crText.type = TF_CT_NONE;
  attr.crText.cr = 0;
  attr.crBk.type = TF_CT_NONE;
  attr.crBk.cr = 0;
  attr.lsStyle = TF_LS_SOLID;
  attr.fBoldLine = FALSE;
  attr.crLine.type = TF_CT_NONE;
  attr.crLine.cr = 0;
  attr.bAttr = TF_ATTR_TARGET_CONVERTED;
  return attr;
}();

DisplayAttributeInfo::DisplayAttributeInfo(REFGUID guid, const wchar_t *desc,
                                           const TF_DISPLAYATTRIBUTE &attr)
    : guid_(guid), desc_(desc), defaultAttr_(attr), currentAttr_(attr) {
  DllAddRef();
}

STDMETHODIMP DisplayAttributeInfo::QueryInterface(REFIID riid, _Outptr_ void **ppvObj) {
  if (!ppvObj)
    return E_INVALIDARG;
  if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfDisplayAttributeInfo)) {
    *ppvObj = static_cast<ITfDisplayAttributeInfo *>(this);
    AddRef();
    return S_OK;
  }
  *ppvObj = nullptr;
  return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) DisplayAttributeInfo::AddRef() {
  return static_cast<ULONG>(InterlockedIncrement(&refCount_));
}

STDMETHODIMP_(ULONG) DisplayAttributeInfo::Release() {
  const LONG cr = InterlockedDecrement(&refCount_);
  if (cr == 0) {
    DllRelease();
    delete this;
  }
  return static_cast<ULONG>(cr);
}

STDMETHODIMP DisplayAttributeInfo::GetGUID(_Out_ GUID *pguid) {
  if (!pguid)
    return E_INVALIDARG;
  *pguid = guid_;
  return S_OK;
}

STDMETHODIMP DisplayAttributeInfo::GetDescription(_Out_ BSTR *pbstrDesc) {
  if (!pbstrDesc)
    return E_INVALIDARG;
  *pbstrDesc = SysAllocString(desc_);
  return (*pbstrDesc != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP DisplayAttributeInfo::GetAttributeInfo(_Out_ TF_DISPLAYATTRIBUTE *pda) {
  if (!pda)
    return E_INVALIDARG;
  *pda = currentAttr_;
  return S_OK;
}

STDMETHODIMP DisplayAttributeInfo::SetAttributeInfo(_In_ const TF_DISPLAYATTRIBUTE *pda) {
  if (!pda)
    return E_INVALIDARG;
  currentAttr_ = *pda;
  return S_OK;
}

STDMETHODIMP DisplayAttributeInfo::Reset() {
  currentAttr_ = defaultAttr_;
  return S_OK;
}

EnumDisplayAttributeInfo::EnumDisplayAttributeInfo() {
  DllAddRef();
}

STDMETHODIMP EnumDisplayAttributeInfo::QueryInterface(REFIID riid, _Outptr_ void **ppvObj) {
  if (!ppvObj)
    return E_INVALIDARG;
  if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IEnumTfDisplayAttributeInfo)) {
    *ppvObj = static_cast<IEnumTfDisplayAttributeInfo *>(this);
    AddRef();
    return S_OK;
  }
  *ppvObj = nullptr;
  return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) EnumDisplayAttributeInfo::AddRef() {
  return static_cast<ULONG>(InterlockedIncrement(&refCount_));
}

STDMETHODIMP_(ULONG) EnumDisplayAttributeInfo::Release() {
  const LONG cr = InterlockedDecrement(&refCount_);
  if (cr == 0) {
    DllRelease();
    delete this;
  }
  return static_cast<ULONG>(cr);
}

STDMETHODIMP EnumDisplayAttributeInfo::Clone(_Out_ IEnumTfDisplayAttributeInfo **ppEnum) {
  if (!ppEnum)
    return E_INVALIDARG;
  auto *clone = new (std::nothrow) EnumDisplayAttributeInfo();
  if (!clone)
    return E_OUTOFMEMORY;
  clone->index_ = index_;
  *ppEnum = clone;
  return S_OK;
}

STDMETHODIMP EnumDisplayAttributeInfo::Next(ULONG ulCount,
                                            _Out_writes_to_(ulCount, *pcFetched)
                                                ITfDisplayAttributeInfo **rgInfo,
                                            _Out_opt_ ULONG *pcFetched) {
  if (pcFetched)
    *pcFetched = 0;
  if (!rgInfo && ulCount > 0)
    return E_INVALIDARG;

  ULONG fetched = 0;
  while (fetched < ulCount && index_ < 2) {
    ITfDisplayAttributeInfo *info = nullptr;
    if (index_ == 0) {
      info = new (std::nothrow) DisplayAttributeInfo(GuidDisplayAttributeInput,
                                                     L"Suborno Composing Input", kInputDisplayAttr);
    } else {
      info = new (std::nothrow) DisplayAttributeInfo(
          GuidDisplayAttributeConverted, L"Suborno Converted Text", kConvertedDisplayAttr);
    }
    if (!info)
      return E_OUTOFMEMORY;
    rgInfo[fetched++] = info;
    ++index_;
  }
  if (pcFetched)
    *pcFetched = fetched;
  return (fetched == ulCount) ? S_OK : S_FALSE;
}

STDMETHODIMP EnumDisplayAttributeInfo::Reset() {
  index_ = 0;
  return S_OK;
}

STDMETHODIMP EnumDisplayAttributeInfo::Skip(ULONG ulCount) {
  index_ = (index_ + ulCount > 2) ? 2 : (index_ + ulCount);
  return (index_ < 2) ? S_OK : S_FALSE;
}

} // namespace suborno::tsf
