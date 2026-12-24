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
// icon and tooltip. Clicks are forwarded to the owning text service until
// DetachOwner() is called: the shell may keep this button alive (and keep
// calling it) after the owner has deactivated or been destroyed, so the
// owner pointer must be severable instead of assumed valid for the
// button's whole lifetime. After detach, clicks become no-ops.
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

  // Sever the owner pointer. The owner calls this before unregistering
  // the button and before it can be destroyed, so a click delivered to a
  // shell-held button afterwards cannot dereference a dead owner.
  void DetachOwner() noexcept {
    owner_.store(nullptr, std::memory_order_release);
  }

  // Ask the shell to redraw icon, status and tooltip after a state change.
  void UpdateUI();
  // Set or clear status bits and notify the shell of the change.
  void SetStatus(DWORD status, BOOL set);

private:
  // Bodies of the COM entry points that can reach throwing code (settings
  // load/save, owner calls); the public methods run them behind the COM
  // exception boundary so nothing escapes into the shell.
  HRESULT OnClickImpl(TfLBIClick click, POINT pt, const RECT *prcArea);
  HRESULT OnMenuSelectImpl(UINT wID);

  std::atomic<SubornoTSF *> owner_;
  TF_LANGBARITEMINFO info_{};
  com::ComPtr<ITfLangBarItemSink> sink_;
  DWORD status_ = 0;
  std::atomic<LONG> refCount_{1};
};

} // namespace suborno::tsf
