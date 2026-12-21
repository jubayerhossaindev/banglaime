// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF LanguageBar (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include "Private.h"
#include "com/ComPtr.h"

namespace suborno::tsf {

class SubornoTSF;

class LangBarItemButton final : public ITfLangBarItemButton, public ITfSource {
public:
  LangBarItemButton(SubornoTSF *owner, REFGUID guidLangBar, const wchar_t *description);
  ~LangBarItemButton() = default;

  // IUnknown
  STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void **ppvObj) override;
  STDMETHODIMP_(ULONG) AddRef() override;
  STDMETHODIMP_(ULONG) Release() override;

  // ITfLangBarItem
  STDMETHODIMP GetInfo(_Out_ TF_LANGBARITEMINFO *pInfo) override;
  STDMETHODIMP GetStatus(_Out_ DWORD *pdwStatus) override;
  STDMETHODIMP Show(BOOL fShow) override;
  STDMETHODIMP GetTooltipString(_Out_ BSTR *pbstrToolTip) override;

  // ITfLangBarItemButton
  STDMETHODIMP OnClick(TfLBIClick click, POINT pt, _In_ const RECT *prcArea) override;
  STDMETHODIMP InitMenu(_In_ ITfMenu *pMenu) override;
  STDMETHODIMP OnMenuSelect(UINT wID) override;
  STDMETHODIMP GetIcon(_Out_ HICON *phIcon) override;
  STDMETHODIMP GetText(_Out_ BSTR *pbstrText) override;

  // ITfSource
  STDMETHODIMP AdviseSink(_In_ REFIID riid, _In_ IUnknown *punk, _Out_ DWORD *pdwCookie) override;
  STDMETHODIMP UnadviseSink(DWORD dwCookie) override;

  void UpdateUI();
  void SetStatus(DWORD status, BOOL set);

private:
  SubornoTSF *owner_ = nullptr;
  TF_LANGBARITEMINFO info_{};
  com::ComPtr<ITfLangBarItemSink> sink_;
  DWORD status_ = 0;
  LONG refCount_ = 1;
};

} // namespace suborno::tsf
