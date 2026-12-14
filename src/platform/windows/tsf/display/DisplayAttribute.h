// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF DisplayAttribute (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include "Private.h"

namespace suborno::tsf {

class DisplayAttributeInfo final : public ITfDisplayAttributeInfo {
 public:
  DisplayAttributeInfo(REFGUID guid, const wchar_t* desc, const TF_DISPLAYATTRIBUTE& attr);
  ~DisplayAttributeInfo() = default;

  STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void** ppvObj) override;
  STDMETHODIMP_(ULONG) AddRef() override;
  STDMETHODIMP_(ULONG) Release() override;

  STDMETHODIMP GetGUID(_Out_ GUID* pguid) override;
  STDMETHODIMP GetDescription(_Out_ BSTR* pbstrDesc) override;
  STDMETHODIMP GetAttributeInfo(_Out_ TF_DISPLAYATTRIBUTE* pda) override;
  STDMETHODIMP SetAttributeInfo(_In_ const TF_DISPLAYATTRIBUTE* pda) override;
  STDMETHODIMP Reset() override;

 private:
  GUID guid_{};
  const wchar_t* desc_ = L"";
  TF_DISPLAYATTRIBUTE defaultAttr_{};
  TF_DISPLAYATTRIBUTE currentAttr_{};
  LONG refCount_ = 1;
};

class EnumDisplayAttributeInfo final : public IEnumTfDisplayAttributeInfo {
 public:
  EnumDisplayAttributeInfo();
  ~EnumDisplayAttributeInfo() = default;

  STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void** ppvObj) override;
  STDMETHODIMP_(ULONG) AddRef() override;
  STDMETHODIMP_(ULONG) Release() override;

  STDMETHODIMP Clone(_Out_ IEnumTfDisplayAttributeInfo** ppEnum) override;
  STDMETHODIMP Next(ULONG ulCount,
                    _Out_writes_to_(ulCount, *pcFetched) ITfDisplayAttributeInfo** rgInfo,
                    _Out_opt_ ULONG* pcFetched) override;
  STDMETHODIMP Reset() override;
  STDMETHODIMP Skip(ULONG ulCount) override;

 private:
  ULONG index_ = 0;
  LONG refCount_ = 1;
};

extern const TF_DISPLAYATTRIBUTE kInputDisplayAttr;
extern const TF_DISPLAYATTRIBUTE kConvertedDisplayAttr;

}  // namespace suborno::tsf
