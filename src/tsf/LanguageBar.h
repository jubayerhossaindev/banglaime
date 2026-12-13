// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Ported from BornoTSF infra/LanguageBar.h (reference commit 2a4c96f).

#pragma once

#include "Private.h"
#include "../engine/Types.h"

#include <functional>

namespace suborno::tsf {

class CompartmentEventSink;

class LanguageBarItem final : public ITfLangBarItemButton, public ITfSource {
 public:
  using SettingsProvider = std::function<suborno::engine::SettingsState()>;
  using LayoutSelector = std::function<void(suborno::engine::LayoutId)>;
  using ImeToggle = std::function<void()>;

  LanguageBarItem(SettingsProvider settingsProvider,
                  LayoutSelector layoutSelector,
                  ImeToggle imeToggle);
  ~LanguageBarItem();

  HRESULT Initialize(ITfThreadMgr* threadManager, TfClientId clientId);
  void CleanUp() noexcept;

  void SetStatus(DWORD status, BOOL enabled);
  void UpdateIcon();

  // IUnknown
  STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void** ppvObj) override;
  STDMETHODIMP_(ULONG) AddRef() override;
  STDMETHODIMP_(ULONG) Release() override;

  // ITfLangBarItem
  STDMETHODIMP GetInfo(_Out_ TF_LANGBARITEMINFO* info) override;
  STDMETHODIMP GetStatus(_Out_ DWORD* status) override;
  STDMETHODIMP Show(BOOL show) override;
  STDMETHODIMP GetTooltipString(_Out_ BSTR* tooltip) override;

  // ITfLangBarItemButton
  STDMETHODIMP OnClick(TfLBIClick click, POINT point,
                       _In_ const RECT* area) override;
  STDMETHODIMP InitMenu(_In_ ITfMenu* menu) override;
  STDMETHODIMP OnMenuSelect(UINT menuId) override;
  STDMETHODIMP GetIcon(_Out_ HICON* icon) override;
  STDMETHODIMP GetText(_Out_ BSTR* text) override;

  // ITfSource
  STDMETHODIMP AdviseSink(__RPC__in REFIID riid,
                          __RPC__in_opt IUnknown* punk,
                          __RPC__out DWORD* cookie) override;
  STDMETHODIMP UnadviseSink(DWORD cookie) override;

 private:
  static HRESULT OnCompartmentChanged(void* context, REFGUID compartment);
  HWND GetFocusedContextWindow() const noexcept;
  suborno::engine::LayoutId CurrentLayout() const;
  bool IsLayoutEnabled(suborno::engine::LayoutId layout) const;
  HICON CreateLayoutIcon(suborno::engine::LayoutId layout) const;
  void Notify(DWORD flags) noexcept;
  HRESULT AddItem(ITfThreadMgr* threadManager);
  HRESULT RemoveItem() noexcept;
  HRESULT RegisterCompartment(ITfThreadMgr* threadManager);
  void UnregisterCompartment() noexcept;

  SettingsProvider settingsProvider_;
  LayoutSelector layoutSelector_;
  ImeToggle imeToggle_;

  ITfLangBarItemSink* sink_ = nullptr;
  ITfThreadMgr* threadManager_ = nullptr;
  CompartmentEventSink* compartmentSink_ = nullptr;
  CompartmentEventSink* conversionCompartmentSink_ = nullptr;

  TF_LANGBARITEMINFO info_{};
  DWORD status_ = TF_LBI_STATUS_HIDDEN;
  DWORD cookie_ = 0;
  bool added_ = false;
  LONG refCount_ = 1;
};

}  // namespace suborno::tsf
