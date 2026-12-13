// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF LanguageBar (Copyright (C) 2026 Jayed Ahsan Saad)

#include "LanguageBar.h"
#include "Define.h"
#include "Globals.h"
#include "SettingsStore.h"
#include "SubornoTSF.h"

#include <shellapi.h>

namespace suborno::tsf {

LangBarItemButton::LangBarItemButton(SubornoTSF* owner,
                                     REFGUID guidLangBar,
                                     const wchar_t* description)
    : owner_(owner) {
  DllAddRef();
  info_.clsidService = SubornoTSFCLSID;
  info_.guidItem = guidLangBar;
  info_.dwStyle = TF_LBI_STYLE_BTN_BUTTON | TF_LBI_STYLE_SHOWNINTRAY;
  info_.ulSort = 0;
  StringCchCopyW(info_.szDescription, ARRAYSIZE(info_.szDescription),
                 description ? description : L"Suborno IME");
}

STDMETHODIMP LangBarItemButton::QueryInterface(REFIID riid, _Outptr_ void** ppvObj) {
  if (!ppvObj) return E_INVALIDARG;
  if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfLangBarItem) ||
      IsEqualIID(riid, IID_ITfLangBarItemButton)) {
    *ppvObj = static_cast<ITfLangBarItemButton*>(this);
    AddRef();
    return S_OK;
  }
  if (IsEqualIID(riid, IID_ITfSource)) {
    *ppvObj = static_cast<ITfSource*>(this);
    AddRef();
    return S_OK;
  }
  *ppvObj = nullptr;
  return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) LangBarItemButton::AddRef() {
  return static_cast<ULONG>(InterlockedIncrement(&refCount_));
}

STDMETHODIMP_(ULONG) LangBarItemButton::Release() {
  const LONG cr = InterlockedDecrement(&refCount_);
  if (cr == 0) {
    if (sink_) {
      sink_->Release();
      sink_ = nullptr;
    }
    DllRelease();
    delete this;
  }
  return static_cast<ULONG>(cr);
}

STDMETHODIMP LangBarItemButton::GetInfo(_Out_ TF_LANGBARITEMINFO* pInfo) {
  if (!pInfo) return E_INVALIDARG;
  *pInfo = info_;
  return S_OK;
}

STDMETHODIMP LangBarItemButton::GetStatus(_Out_ DWORD* pdwStatus) {
  if (!pdwStatus) return E_INVALIDARG;
  *pdwStatus = status_;
  return S_OK;
}

STDMETHODIMP LangBarItemButton::Show(BOOL fShow) {
  SetStatus(TF_LBI_STATUS_HIDDEN, fShow ? FALSE : TRUE);
  return S_OK;
}

STDMETHODIMP LangBarItemButton::GetTooltipString(_Out_ BSTR* pbstrToolTip) {
  if (!pbstrToolTip) return E_INVALIDARG;
  const wchar_t* tip = g_isImeEnabled.load() ? L"Suborno IME (Bangla) - Ctrl+Alt+B to toggle"
                                             : L"Suborno IME (English Passthrough) - Ctrl+Alt+B to toggle";
  *pbstrToolTip = SysAllocString(tip);
  return (*pbstrToolTip != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP LangBarItemButton::OnClick(TfLBIClick click, POINT pt, _In_ const RECT* /*prcArea*/) {
  if (click == TF_LBI_CLK_LEFT && owner_) {
    owner_->ToggleImeFromUi();
    UpdateUI();
    return S_OK;
  }

  if (click == TF_LBI_CLK_RIGHT) {
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return E_OUTOFMEMORY;

    const DWORD cur = g_currentLayout.load();
    AppendMenuW(hMenu, MF_STRING | (cur == 1 ? MF_CHECKED : 0), MENU_ITEM_LAYOUT_BORNO, L"Borno Phonetic");
    AppendMenuW(hMenu, MF_STRING | (cur == 3 ? MF_CHECKED : 0), MENU_ITEM_LAYOUT_AVRO, L"Avro Phonetic");
    AppendMenuW(hMenu, MF_STRING | (cur == 2 ? MF_CHECKED : 0), MENU_ITEM_LAYOUT_KHIPRO, L"Khipro");
    AppendMenuW(hMenu, MF_STRING | (cur == 5 ? MF_CHECKED : 0), MENU_ITEM_LAYOUT_JATIYO, L"National (Jatiyo)");
    AppendMenuW(hMenu, MF_STRING | (cur == 6 ? MF_CHECKED : 0), MENU_ITEM_LAYOUT_PROBHAT, L"Probhat");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING | (g_isImeEnabled.load() ? MF_CHECKED : 0),
                MENU_ITEM_TOGGLE_IME, L"Bangla Mode (Ctrl+Alt+B)");
    AppendMenuW(hMenu, MF_STRING | (g_phoneticCorrection.load() ? MF_CHECKED : 0),
                MENU_ITEM_AUTOCORRECT, L"Phonetic Auto-Correct");
    AppendMenuW(hMenu, MF_STRING | (g_typingStyle.load() == 1 ? MF_CHECKED : 0),
                MENU_ITEM_STYLE_TRAD, L"Traditional Typing Style");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, MENU_ITEM_OPEN_HOST, L"Open Suborno Settings...");

    HWND hwndHost = GetForegroundWindow();
    SetForegroundWindow(hwndHost);
    const UINT cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwndHost, nullptr);
    DestroyMenu(hMenu);
    if (cmd != 0) {
      OnMenuSelect(cmd);
    }
  }
  return S_OK;
}

STDMETHODIMP LangBarItemButton::InitMenu(_In_ ITfMenu* pMenu) {
  if (!pMenu) return E_INVALIDARG;
  const DWORD cur = g_currentLayout.load();
  auto addItem = [&](UINT id, const wchar_t* text, bool checked) {
    size_t len = 0;
    StringCchLengthW(text, 128, &len);
    pMenu->AddMenuItem(id, checked ? TF_LBMENUF_CHECKED : 0, nullptr, nullptr, text,
                       static_cast<ULONG>(len), nullptr);
  };
  addItem(MENU_ITEM_LAYOUT_BORNO, L"Borno Phonetic", cur == 1);
  addItem(MENU_ITEM_LAYOUT_AVRO, L"Avro Phonetic", cur == 3);
  addItem(MENU_ITEM_LAYOUT_KHIPRO, L"Khipro", cur == 2);
  addItem(MENU_ITEM_LAYOUT_JATIYO, L"National (Jatiyo)", cur == 5);
  addItem(MENU_ITEM_LAYOUT_PROBHAT, L"Probhat", cur == 6);
  pMenu->AddMenuItem(0, TF_LBMENUF_SEPARATOR, nullptr, nullptr, nullptr, 0, nullptr);
  addItem(MENU_ITEM_TOGGLE_IME, L"Bangla Mode (Ctrl+Alt+B)", g_isImeEnabled.load());
  addItem(MENU_ITEM_OPEN_HOST, L"Open Suborno Settings...", false);
  return S_OK;
}

STDMETHODIMP LangBarItemButton::OnMenuSelect(UINT wID) {
  using suborno::engine::LayoutId;
  using suborno::engine::TypingStyle;

  auto st = SettingsStore::Load();
  switch (wID) {
    case MENU_ITEM_LAYOUT_BORNO:   if (owner_) owner_->SwitchLayoutFromUi(LayoutId::BornoPhonetic); break;
    case MENU_ITEM_LAYOUT_AVRO:    if (owner_) owner_->SwitchLayoutFromUi(LayoutId::AvroPhonetic); break;
    case MENU_ITEM_LAYOUT_KHIPRO:  if (owner_) owner_->SwitchLayoutFromUi(LayoutId::Khipro); break;
    case MENU_ITEM_LAYOUT_JATIYO:  if (owner_) owner_->SwitchLayoutFromUi(LayoutId::National); break;
    case MENU_ITEM_LAYOUT_PROBHAT: if (owner_) owner_->SwitchLayoutFromUi(LayoutId::Probhat); break;
    case MENU_ITEM_TOGGLE_IME:     if (owner_) owner_->ToggleImeFromUi(); break;
    case MENU_ITEM_AUTOCORRECT:
      st.phoneticAutoCorrect = !st.phoneticAutoCorrect;
      SettingsStore::Save(st);
      SettingsStore::NotifySettingsChanged();
      break;
    case MENU_ITEM_STYLE_TRAD:
      st.typingStyle = (st.typingStyle == TypingStyle::Traditional) ? TypingStyle::Normal : TypingStyle::Traditional;
      SettingsStore::Save(st);
      SettingsStore::NotifySettingsChanged();
      break;
    case MENU_ITEM_OPEN_HOST: {
      const std::wstring exePath = GetModuleDirectory(g_dllInstance) + L"\\Suborno.exe";
      ShellExecuteW(nullptr, L"open", exePath.c_str(), L"--settings", nullptr, SW_SHOWNORMAL);
      break;
    }
    default:
      break;
  }
  UpdateUI();
  return S_OK;
}

STDMETHODIMP LangBarItemButton::GetIcon(_Out_ HICON* phIcon) {
  if (!phIcon) return E_INVALIDARG;
  UINT iconRes = IDIS_SUBORNO;
  if (g_isImeEnabled.load()) {
    switch (g_currentLayout.load()) {
      case 1: iconRes = IDI_ICON_BORNO; break;
      case 2: iconRes = IDI_ICON_KHIPRO; break;
      case 3: iconRes = IDI_ICON_AVRO; break;
      case 5: iconRes = IDI_ICON_JATIYO; break;
      case 6: iconRes = IDI_ICON_PROBHAT; break;
      default: iconRes = IDI_IME_MODE_ON; break;
    }
  }
  *phIcon = static_cast<HICON>(LoadImageW(g_dllInstance, MAKEINTRESOURCEW(iconRes),
                                          IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
  return (*phIcon != nullptr) ? S_OK : E_FAIL;
}

STDMETHODIMP LangBarItemButton::GetText(_Out_ BSTR* pbstrText) {
  if (!pbstrText) return E_INVALIDARG;

  const wchar_t* text = L"বর্ণ";
  switch (g_currentLayout.load()) {
    case 1: text = L"বর্ণ"; break;
    case 2: text = L"ক্ষিপ্র"; break;
    case 3: text = L"অভ্র"; break;
    case 5: text = L"জাতীয়"; break;
    case 6: text = L"প্রভাত"; break;
    default: text = L"বর্ণ"; break;
  }

  *pbstrText = SysAllocString(text);
  return (*pbstrText != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP LangBarItemButton::AdviseSink(_In_ REFIID riid,
                                           _In_ IUnknown* punk,
                                           _Out_ DWORD* pdwCookie) {
  if (!punk || !pdwCookie) return E_INVALIDARG;
  if (!IsEqualIID(riid, IID_ITfLangBarItemSink)) return CONNECT_E_CANNOTCONNECT;
  if (sink_) return CONNECT_E_ADVISELIMIT;

  HRESULT hr = punk->QueryInterface(IID_ITfLangBarItemSink, reinterpret_cast<void**>(&sink_));
  if (SUCCEEDED(hr)) {
    *pdwCookie = 1;
  }
  return hr;
}

STDMETHODIMP LangBarItemButton::UnadviseSink(DWORD dwCookie) {
  if (dwCookie != 1 || !sink_) return CONNECT_E_NOCONNECTION;
  sink_->Release();
  sink_ = nullptr;
  return S_OK;
}

void LangBarItemButton::UpdateUI() {
  if (sink_) {
    sink_->OnUpdate(TF_LBI_ICON | TF_LBI_STATUS | TF_LBI_TOOLTIP);
  }
}

void LangBarItemButton::SetStatus(DWORD status, BOOL set) {
  if (set) {
    status_ |= status;
  } else {
    status_ &= ~status;
  }
  if (sink_) {
    sink_->OnUpdate(TF_LBI_STATUS);
  }
}

}  // namespace suborno::tsf
