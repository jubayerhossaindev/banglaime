// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#include "LanguageBar.h"

#include "Define.h"
#include "Globals.h"
#include "SettingsStore.h"
#include "SubornoTSF.h"
#include "com/ComBoundary.h"

#include <array>
#include <memory>
#include <shellapi.h>
#include <string>
#include <strsafe.h>

namespace suborno::tsf {
namespace {

using suborno::engine::LayoutId;
using suborno::engine::TypingStyle;

// One row per selectable layout. Menu order, command ids, labels and the
// per-layout tray icon all come from this table so the popup menu, the TSF
// menu and the icon can never drift apart.
struct LayoutEntry {
  UINT menuId = 0;
  LayoutId layout = LayoutId::BornoPhonetic;
  const wchar_t *label = nullptr;
  UINT iconResource = 0;
};

constexpr std::array<LayoutEntry, 5> kLayouts{{
    {.menuId = MENU_ITEM_LAYOUT_BORNO,
     .layout = LayoutId::BornoPhonetic,
     .label = L"Borno Phonetic",
     .iconResource = IDI_ICON_BORNO},
    {.menuId = MENU_ITEM_LAYOUT_AVRO,
     .layout = LayoutId::AvroPhonetic,
     .label = L"Avro Phonetic",
     .iconResource = IDI_ICON_AVRO},
    {.menuId = MENU_ITEM_LAYOUT_KHIPRO,
     .layout = LayoutId::Khipro,
     .label = L"Khipro",
     .iconResource = IDI_ICON_KHIPRO},
    {.menuId = MENU_ITEM_LAYOUT_JATIYO,
     .layout = LayoutId::National,
     .label = L"National (Jatiyo)",
     .iconResource = IDI_ICON_JATIYO},
    {.menuId = MENU_ITEM_LAYOUT_PROBHAT,
     .layout = LayoutId::Probhat,
     .label = L"Probhat",
     .iconResource = IDI_ICON_PROBHAT},
}};

constexpr const wchar_t *kToggleLabel = L"Bangla Mode (Ctrl+Alt+B)";
constexpr const wchar_t *kSettingsLabel = L"Open Suborno Settings...";
// The one cookie this object ever hands out; it accepts a single sink.
constexpr DWORD kSinkCookie = 1;

[[nodiscard]] bool IsActiveLayout(const LayoutEntry &entry, DWORD currentLayout) {
  return currentLayout == static_cast<DWORD>(entry.layout);
}

// Allocate a BSTR for the shell, mapping allocation failure to E_OUTOFMEMORY.
[[nodiscard]] HRESULT AllocBstr(const wchar_t *text, BSTR *out) {
  if (out == nullptr) {
    return E_INVALIDARG;
  }
  *out = SysAllocString(text);
  return (*out != nullptr) ? S_OK : E_OUTOFMEMORY;
}

struct MenuDeleter {
  void operator()(HMENU menu) const noexcept {
    DestroyMenu(menu);
  }
};
using MenuHandle = std::unique_ptr<std::remove_pointer_t<HMENU>, MenuDeleter>;

void AppendEntry(HMENU menu, UINT id, const wchar_t *label, bool checked) {
  AppendMenuW(menu, MF_STRING | (checked ? MF_CHECKED : 0u), id, label);
}

void AppendSeparator(HMENU menu) {
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
}

void AddTsfEntry(ITfMenu *menu, UINT id, const wchar_t *label, bool checked) {
  size_t length = 0;
  StringCchLengthW(label, 128, &length);
  menu->AddMenuItem(id, checked ? TF_LBMENUF_CHECKED : 0u, nullptr, nullptr, label,
                    static_cast<ULONG>(length), nullptr);
}

void AddTsfSeparator(ITfMenu *menu) {
  menu->AddMenuItem(0, TF_LBMENUF_SEPARATOR, nullptr, nullptr, nullptr, 0, nullptr);
}

} // namespace

LangBarItemButton::LangBarItemButton(SubornoTSF *owner, REFGUID guidLangBar,
                                     const wchar_t *description)
    : owner_(owner) {
  DllAddRef();
  info_.clsidService = SubornoTSFCLSID;
  info_.guidItem = guidLangBar;
  // Button shown in the tray only. Deliberately no indicator, menu-button or
  // text-button style: the language indicator stays the shell's own.
  info_.dwStyle = TF_LBI_STYLE_BTN_BUTTON | TF_LBI_STYLE_SHOWNINTRAY;
  info_.ulSort = 0;
  const HRESULT copyResult =
      StringCchCopyW(info_.szDescription, ARRAYSIZE(info_.szDescription),
                     (description != nullptr) ? description : L"Suborno IME");
  if (FAILED(copyResult) && copyResult != STRSAFE_E_INSUFFICIENT_BUFFER) {
    // Truncation still leaves a usable null-terminated description;
    // any other failure may not, so fall back to an empty one rather
    // than handing the shell an unterminated buffer.
    info_.szDescription[0] = L'\0';
  }
}

STDMETHODIMP LangBarItemButton::QueryInterface(REFIID riid, _Outptr_ void **ppvObj) {
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfLangBarItem) ||
      IsEqualIID(riid, IID_ITfLangBarItemButton)) {
    *ppvObj = static_cast<ITfLangBarItemButton *>(this);
  } else if (IsEqualIID(riid, IID_ITfSource)) {
    *ppvObj = static_cast<ITfSource *>(this);
  } else {
    *ppvObj = nullptr;
    return E_NOINTERFACE;
  }
  AddRef();
  return S_OK;
}

STDMETHODIMP_(ULONG) LangBarItemButton::AddRef() {
  return static_cast<ULONG>(refCount_.fetch_add(1) + 1);
}

STDMETHODIMP_(ULONG) LangBarItemButton::Release() {
  const LONG remaining = refCount_.fetch_sub(1) - 1;
  if (remaining == 0) {
    sink_.reset();
    DllRelease();
    delete this;
  }
  return static_cast<ULONG>(remaining);
}

STDMETHODIMP LangBarItemButton::GetInfo(_Out_ TF_LANGBARITEMINFO *pInfo) {
  if (pInfo == nullptr) {
    return E_INVALIDARG;
  }
  *pInfo = info_;
  return S_OK;
}

STDMETHODIMP LangBarItemButton::GetStatus(_Out_ DWORD *pdwStatus) {
  if (pdwStatus == nullptr) {
    return E_INVALIDARG;
  }
  *pdwStatus = status_;
  return S_OK;
}

STDMETHODIMP LangBarItemButton::Show(BOOL fShow) {
  SetStatus(TF_LBI_STATUS_HIDDEN, (fShow != FALSE) ? FALSE : TRUE);
  return S_OK;
}

STDMETHODIMP LangBarItemButton::GetTooltipString(_Out_ BSTR *pbstrToolTip) {
  const wchar_t *tip = g_isImeEnabled.load()
                           ? L"Suborno IME (Bangla) - Ctrl+Alt+B to toggle"
                           : L"Suborno IME (English Passthrough) - Ctrl+Alt+B to toggle";
  return AllocBstr(tip, pbstrToolTip);
}

STDMETHODIMP LangBarItemButton::OnClick(TfLBIClick click, POINT pt, _In_ const RECT *prcArea) {
  return com::InvokeComBoundary(
      [this, click, pt, prcArea] { return OnClickImpl(click, pt, prcArea); });
}

HRESULT LangBarItemButton::OnClickImpl(TfLBIClick click, POINT pt, const RECT * /*prcArea*/) {
  if (click == TF_LBI_CLK_LEFT) {
    if (SubornoTSF *owner = owner_.load(std::memory_order_acquire)) {
      owner->ToggleImeFromUi();
      UpdateUI();
    }
    return S_OK;
  }
  if (click != TF_LBI_CLK_RIGHT) {
    return S_OK;
  }

  MenuHandle menu{CreatePopupMenu()};
  if (!menu) {
    return E_OUTOFMEMORY;
  }
  const DWORD currentLayout = g_currentLayout.load();
  for (const LayoutEntry &entry : kLayouts) {
    AppendEntry(menu.get(), entry.menuId, entry.label, IsActiveLayout(entry, currentLayout));
  }
  AppendSeparator(menu.get());
  AppendEntry(menu.get(), MENU_ITEM_TOGGLE_IME, kToggleLabel, g_isImeEnabled.load());
  AppendEntry(menu.get(), MENU_ITEM_AUTOCORRECT, L"Phonetic Auto-Correct",
              g_phoneticCorrection.load());
  AppendEntry(menu.get(), MENU_ITEM_STYLE_TRAD, L"Traditional Typing Style",
              g_typingStyle.load() == static_cast<DWORD>(TypingStyle::Traditional));
  AppendSeparator(menu.get());
  AppendEntry(menu.get(), MENU_ITEM_OPEN_HOST, kSettingsLabel, false);

  const HWND foreground = GetForegroundWindow();
  SetForegroundWindow(foreground);
  const UINT command = TrackPopupMenu(menu.get(), TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0,
                                      foreground, nullptr);
  if (command != 0) {
    OnMenuSelect(command);
  }
  return S_OK;
}

STDMETHODIMP LangBarItemButton::InitMenu(_In_ ITfMenu *pMenu) {
  if (pMenu == nullptr) {
    return E_INVALIDARG;
  }
  const DWORD currentLayout = g_currentLayout.load();
  for (const LayoutEntry &entry : kLayouts) {
    AddTsfEntry(pMenu, entry.menuId, entry.label, IsActiveLayout(entry, currentLayout));
  }
  AddTsfSeparator(pMenu);
  AddTsfEntry(pMenu, MENU_ITEM_TOGGLE_IME, kToggleLabel, g_isImeEnabled.load());
  AddTsfEntry(pMenu, MENU_ITEM_OPEN_HOST, kSettingsLabel, false);
  return S_OK;
}

STDMETHODIMP LangBarItemButton::OnMenuSelect(UINT wID) {
  return com::InvokeComBoundary([this, wID] { return OnMenuSelectImpl(wID); });
}

HRESULT LangBarItemButton::OnMenuSelectImpl(UINT wID) {
  // Settings are loaded up front for every command, including layout and
  // toggle commands that do not write them back.
  auto settings = SettingsStore::Load();

  const LayoutEntry *chosen = nullptr;
  for (const LayoutEntry &entry : kLayouts) {
    if (entry.menuId == wID) {
      chosen = &entry;
      break;
    }
  }

  SubornoTSF *owner = owner_.load(std::memory_order_acquire);
  if (chosen != nullptr) {
    if (owner != nullptr) {
      owner->SwitchLayoutFromUi(chosen->layout);
    }
  } else if (wID == MENU_ITEM_TOGGLE_IME) {
    if (owner != nullptr) {
      owner->ToggleImeFromUi();
    }
  } else if (wID == MENU_ITEM_AUTOCORRECT) {
    settings.phoneticAutoCorrect = !settings.phoneticAutoCorrect;
    SettingsStore::Save(settings);
    SettingsStore::NotifySettingsChanged();
  } else if (wID == MENU_ITEM_STYLE_TRAD) {
    settings.typingStyle = (settings.typingStyle == TypingStyle::Traditional)
                               ? TypingStyle::Normal
                               : TypingStyle::Traditional;
    SettingsStore::Save(settings);
    SettingsStore::NotifySettingsChanged();
  } else if (wID == MENU_ITEM_OPEN_HOST) {
    const std::wstring exePath = GetModuleDirectory(g_dllInstance) + L"\\Suborno.exe";
    ShellExecuteW(nullptr, L"open", exePath.c_str(), L"--settings", nullptr, SW_SHOWNORMAL);
  }

  UpdateUI();
  return S_OK;
}

STDMETHODIMP LangBarItemButton::GetIcon(_Out_ HICON *phIcon) {
  if (phIcon == nullptr) {
    return E_INVALIDARG;
  }
  UINT resource = IDIS_SUBORNO;
  if (g_isImeEnabled.load()) {
    resource = IDI_IME_MODE_ON;
    const DWORD currentLayout = g_currentLayout.load();
    for (const LayoutEntry &entry : kLayouts) {
      if (IsActiveLayout(entry, currentLayout)) {
        resource = entry.iconResource;
        break;
      }
    }
  }
  *phIcon = static_cast<HICON>(
      LoadImageW(g_dllInstance, MAKEINTRESOURCEW(resource), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
  return (*phIcon != nullptr) ? S_OK : E_FAIL;
}

STDMETHODIMP LangBarItemButton::GetText(_Out_ BSTR *pbstrText) {
  return AllocBstr(L"Suborno", pbstrText);
}

STDMETHODIMP LangBarItemButton::AdviseSink(_In_ REFIID riid, _In_ IUnknown *punk,
                                           _Out_ DWORD *pdwCookie) {
  if (punk == nullptr || pdwCookie == nullptr) {
    return E_INVALIDARG;
  }
  if (!IsEqualIID(riid, IID_ITfLangBarItemSink)) {
    return CONNECT_E_CANNOTCONNECT;
  }
  if (sink_ != nullptr) {
    return CONNECT_E_ADVISELIMIT;
  }
  const com::ComPtr<IUnknown> punkRef(punk);
  const HRESULT hr = punkRef.QueryInterface(IID_ITfLangBarItemSink, sink_);
  if (SUCCEEDED(hr)) {
    *pdwCookie = kSinkCookie;
  }
  return hr;
}

STDMETHODIMP LangBarItemButton::UnadviseSink(DWORD dwCookie) {
  if (dwCookie != kSinkCookie || sink_ == nullptr) {
    return CONNECT_E_NOCONNECTION;
  }
  sink_.reset();
  return S_OK;
}

void LangBarItemButton::UpdateUI() {
  if (sink_ != nullptr) {
    sink_->OnUpdate(TF_LBI_ICON | TF_LBI_STATUS | TF_LBI_TOOLTIP);
  }
}

void LangBarItemButton::SetStatus(DWORD status, BOOL set) {
  if (set != FALSE) {
    status_ |= status;
  } else {
    status_ &= ~status;
  }
  if (sink_ != nullptr) {
    sink_->OnUpdate(TF_LBI_STATUS);
  }
}

} // namespace suborno::tsf
