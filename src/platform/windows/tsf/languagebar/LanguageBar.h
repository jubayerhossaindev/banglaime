// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Private.h"
#include "com/ComPtr.h"

#include <atomic>

namespace suborno::tsf {

class SubornoTSF;

// The single button Suborno contributes to the Windows language bar. It is a
// plain tray-visible button: it never registers as a language indicator and
// carries no menu-button or text-button style, so the shell shows only its
// icon and tooltip. Clicks are forwarded to the owning text service, which
// stays alive for at least as long as the button is registered.
class LangBarItemButton final : public ITfLangBarItemButton, public ITfSource {
public:
  LangBarItemButton(SubornoTSF *owner, REFGUID guidLangBar, const wchar_t *description);
  ~LangBarItemButton() = default;

  LangBarItemButton(const LangBarItemButton &) = delete;
  LangBarItemButton &operator=(const LangBarItemButton &) = delete;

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

  // Ask the shell to redraw icon, status and tooltip after a state change.
  void UpdateUI();
  // Set or clear status bits and notify the shell of the change.
  void SetStatus(DWORD status, BOOL set);

private:
  SubornoTSF *owner_;
  TF_LANGBARITEMINFO info_{};
  com::ComPtr<ITfLangBarItemSink> sink_;
  DWORD status_ = 0;
  std::atomic<LONG> refCount_{1};
};

} // namespace suborno::tsf
