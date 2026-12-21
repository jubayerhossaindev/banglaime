// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <windows.h>

#include <msctf.h>

#include <atomic>

namespace suborno::tsf {

// Default appearance for text that is still being composed.
extern const TF_DISPLAYATTRIBUTE kInputDisplayAttr;
// Default appearance for text that has been converted.
extern const TF_DISPLAYATTRIBUTE kConvertedDisplayAttr;

// COM object describing one display attribute. The description text is
// borrowed: the caller must keep it alive for the object's whole lifetime.
class DisplayAttributeInfo final : public ITfDisplayAttributeInfo {
public:
  DisplayAttributeInfo(REFGUID guid, const wchar_t *desc, const TF_DISPLAYATTRIBUTE &attr);
  ~DisplayAttributeInfo();

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObj) override;
  ULONG STDMETHODCALLTYPE AddRef() override;
  ULONG STDMETHODCALLTYPE Release() override;

  HRESULT STDMETHODCALLTYPE GetGUID(GUID *pguid) override;
  HRESULT STDMETHODCALLTYPE GetDescription(BSTR *pbstrDesc) override;
  HRESULT STDMETHODCALLTYPE GetAttributeInfo(TF_DISPLAYATTRIBUTE *pda) override;
  HRESULT STDMETHODCALLTYPE SetAttributeInfo(const TF_DISPLAYATTRIBUTE *pda) override;
  HRESULT STDMETHODCALLTYPE Reset() override;

private:
  std::atomic<ULONG> refCount_{1};
  GUID guid_;
  const wchar_t *description_;
  TF_DISPLAYATTRIBUTE defaultAttr_;
  TF_DISPLAYATTRIBUTE currentAttr_;
};

// Enumerates the two display attributes Suborno offers, input first and
// converted second. Every element handed out is a freshly created object.
class EnumDisplayAttributeInfo final : public IEnumTfDisplayAttributeInfo {
public:
  EnumDisplayAttributeInfo();
  ~EnumDisplayAttributeInfo();

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObj) override;
  ULONG STDMETHODCALLTYPE AddRef() override;
  ULONG STDMETHODCALLTYPE Release() override;

  HRESULT STDMETHODCALLTYPE Clone(IEnumTfDisplayAttributeInfo **ppEnum) override;
  HRESULT STDMETHODCALLTYPE Next(ULONG ulCount, ITfDisplayAttributeInfo **rgInfo,
                                 ULONG *pcFetched) override;
  HRESULT STDMETHODCALLTYPE Reset() override;
  HRESULT STDMETHODCALLTYPE Skip(ULONG ulCount) override;

private:
  std::atomic<ULONG> refCount_{1};
  ULONG position_ = 0;
};

} // namespace suborno::tsf
