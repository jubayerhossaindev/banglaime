// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Ported from BornoTSF infra/LanguageBar.cpp (reference commit 2a4c96f).

#include "LanguageBar.h"

#include "Compartment.h"
#include "Define.h"
#include "Globals.h"

#include <algorithm>
#include <array>
#include <strsafe.h>
#include <shellapi.h>

namespace suborno::tsf {
namespace {

struct LayoutMenuItem {
  suborno::engine::LayoutId layout;
  UINT command;
  const wchar_t* label;
  UINT iconResource;
};

constexpr std::array<LayoutMenuItem, 5> kLayoutMenuItems{{
    {suborno::engine::LayoutId::BornoPhonetic, MENU_ITEM_LAYOUT_BORNO,
     L"বর্ণ (Borno Phonetic)", IDI_ICON_BORNO},
    {suborno::engine::LayoutId::AvroPhonetic, MENU_ITEM_LAYOUT_AVRO,
     L"অভ্র (Avro Phonetic)", IDI_ICON_AVRO},
    {suborno::engine::LayoutId::Khipro, MENU_ITEM_LAYOUT_KHIPRO,
     L"ক্ষিপ্র (Khipro)", IDI_ICON_KHIPRO},
    {suborno::engine::LayoutId::National, MENU_ITEM_LAYOUT_JATIYO,
     L"জাতীয় (National)", IDI_ICON_JATIYO},
    {suborno::engine::LayoutId::Probhat, MENU_ITEM_LAYOUT_PROBHAT,
     L"প্রভাত (Probhat)", IDI_ICON_PROBHAT},
}};

const LayoutMenuItem* FindLayoutByCommand(UINT command) noexcept {
  const auto found = std::find_if(
      kLayoutMenuItems.begin(), kLayoutMenuItems.end(),
      [command](const LayoutMenuItem& item) { return item.command == command; });
  return found == kLayoutMenuItems.end() ? nullptr : &*found;
}

HRESULT LaunchSubornoHostCommand(HWND owner, const wchar_t* arguments) {
  const std::wstring moduleDirectory = GetModuleDirectory(g_dllInstance);
  if (moduleDirectory.empty()) return HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND);

  const std::wstring executablePath = moduleDirectory + L"\\Suborno.exe";
  const DWORD attributes = GetFileAttributesW(executablePath.c_str());
  if (attributes == INVALID_FILE_ATTRIBUTES ||
      (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
    return HRESULT_FROM_WIN32(
        GetLastError() == ERROR_SUCCESS ? ERROR_FILE_NOT_FOUND : GetLastError());
  }

  const HINSTANCE result = ShellExecuteW(
      owner, L"open", executablePath.c_str(), arguments, moduleDirectory.c_str(),
      SW_SHOWNORMAL);
  const INT_PTR code = reinterpret_cast<INT_PTR>(result);
  return code > 32 ? S_OK : HRESULT_FROM_WIN32(static_cast<DWORD>(code));
}

HRESULT OpenKeyboardLayoutGuide(HWND owner) {
  const std::wstring moduleDirectory = GetModuleDirectory(g_dllInstance);
  if (moduleDirectory.empty()) return HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND);

  const std::wstring guidePath =
      moduleDirectory + L"\\docs\\KEYBOARD_LAYOUTS.md";
  const DWORD attributes = GetFileAttributesW(guidePath.c_str());
  if (attributes == INVALID_FILE_ATTRIBUTES ||
      (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
    return HRESULT_FROM_WIN32(
        GetLastError() == ERROR_SUCCESS ? ERROR_FILE_NOT_FOUND : GetLastError());
  }

  const HINSTANCE result = ShellExecuteW(
      owner, L"open", guidePath.c_str(), nullptr, moduleDirectory.c_str(),
      SW_SHOWNORMAL);
  const INT_PTR code = reinterpret_cast<INT_PTR>(result);
  return code > 32 ? S_OK : HRESULT_FROM_WIN32(static_cast<DWORD>(code));
}

}  // namespace

LanguageBarItem::LanguageBarItem(
    SettingsProvider settingsProvider,
    LayoutSelector layoutSelector,
    ImeToggle imeToggle)
    : settingsProvider_(std::move(settingsProvider)),
      layoutSelector_(std::move(layoutSelector)),
      imeToggle_(std::move(imeToggle)) {
  DllAddRef();

  info_ = {};
  info_.clsidService = SubornoTSFCLSID;
  info_.guidItem = GUID_LBI_INPUTMODE;
  info_.dwStyle = TF_LBI_STYLE_BTN_BUTTON |
                   TF_LBI_STYLE_SHOWNINTRAY |
                   TF_LBI_STYLE_HIDDENSTATUSCONTROL;
  info_.ulSort = 0;
  StringCchCopyW(info_.szDescription, ARRAYSIZE(info_.szDescription),
                 L"Suborno Input Mode");
}

LanguageBarItem::~LanguageBarItem() {
  CleanUp();
  if (sink_) {
    sink_->Release();
    sink_ = nullptr;
  }
  DllRelease();
}

HRESULT LanguageBarItem::Initialize(
    ITfThreadMgr* threadManager, TfClientId clientId) {
  if (!threadManager) return E_INVALIDARG;

  HRESULT hr = AddItem(threadManager);
  if (FAILED(hr)) return hr;

  hr = RegisterCompartment(threadManager);
  if (FAILED(hr)) {
    (void)RemoveItem();
    return hr;
  }

  Compartment keyboardOpen(
      threadManager, clientId, GUID_COMPARTMENT_KEYBOARD_OPENCLOSE);
  const HRESULT openResult = keyboardOpen.SetBool(TRUE);

  Compartment conversion(
      threadManager, clientId,
      GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION);
  const HRESULT conversionResult = conversion.SetDword(
      TF_CONVERSIONMODE_NATIVE | TF_CONVERSIONMODE_ALPHANUMERIC);

  UpdateIcon();
  if (FAILED(openResult)) return openResult;
  if (FAILED(conversionResult)) return conversionResult;
  return S_OK;
}

void LanguageBarItem::CleanUp() noexcept {
  UnregisterCompartment();
  (void)RemoveItem();
}

HRESULT LanguageBarItem::QueryInterface(
    REFIID riid, _Outptr_ void** ppvObj) {
  if (!ppvObj) return E_INVALIDARG;
  *ppvObj = nullptr;

  if (IsEqualIID(riid, IID_IUnknown) ||
      IsEqualIID(riid, IID_ITfLangBarItem)) {
    *ppvObj = static_cast<ITfLangBarItem*>(this);
  } else if (IsEqualIID(riid, IID_ITfLangBarItemButton)) {
    *ppvObj = static_cast<ITfLangBarItemButton*>(this);
  } else if (IsEqualIID(riid, IID_ITfSource)) {
    *ppvObj = static_cast<ITfSource*>(this);
  }

  if (!*ppvObj) return E_NOINTERFACE;
  AddRef();
  return S_OK;
}

ULONG LanguageBarItem::AddRef() {
  return static_cast<ULONG>(InterlockedIncrement(&refCount_));
}

ULONG LanguageBarItem::Release() {
  const LONG remaining = InterlockedDecrement(&refCount_);
  assert(remaining >= 0);
  if (remaining == 0) delete this;
  return static_cast<ULONG>(remaining);
}

HRESULT LanguageBarItem::GetInfo(_Out_ TF_LANGBARITEMINFO* info) {
  if (!info) return E_INVALIDARG;
  *info = info_;
  return S_OK;
}

HRESULT LanguageBarItem::GetStatus(_Out_ DWORD* status) {
  if (!status) return E_INVALIDARG;
  *status = status_;
  return S_OK;
}

HRESULT LanguageBarItem::Show(BOOL show) {
  // ITfLangBarItem::Show is the language-bar manager's visibility contract.
  // Do not leave the item visible when the host explicitly hides it.
  SetStatus(TF_LBI_STATUS_HIDDEN, show ? FALSE : TRUE);
  return S_OK;
}

HRESULT LanguageBarItem::GetTooltipString(_Out_ BSTR* tooltip) {
  if (!tooltip) return E_INVALIDARG;
  *tooltip = SysAllocString(L"Suborno IME");
  return *tooltip ? S_OK : E_OUTOFMEMORY;
}

HRESULT LanguageBarItem::OnClick(
    TfLBIClick click, POINT point, _In_ const RECT* /*area*/) {
  if (click != TF_LBI_CLK_LEFT && click != TF_LBI_CLK_RIGHT) return S_OK;

  const HWND owner = GetFocusedContextWindow();
  if (!owner) return E_FAIL;

  HMENU menu = CreatePopupMenu();
  if (!menu) return HRESULT_FROM_WIN32(GetLastError());

  HMENU layoutMenu = CreatePopupMenu();
  if (!layoutMenu) {
    const HRESULT error = HRESULT_FROM_WIN32(GetLastError());
    DestroyMenu(menu);
    return error;
  }

  const auto settings = settingsProvider_ ? settingsProvider_()
                                          : suborno::engine::SettingsState{};
  const auto currentLayout = settings.currentLayout;
  bool hasLayoutItems = false;

  for (const LayoutMenuItem& item : kLayoutMenuItems) {
    if (!IsLayoutEnabled(item.layout)) continue;

    const UINT flags = MF_STRING |
        (item.layout == currentLayout ? MF_CHECKED : MF_UNCHECKED);
    if (AppendMenuW(layoutMenu, flags, item.command, item.label)) {
      hasLayoutItems = true;
    }
  }

  if (hasLayoutItems) {
    (void)AppendMenuW(
        menu, MF_POPUP | MF_STRING,
        reinterpret_cast<UINT_PTR>(layoutMenu), L"Keyboard Layout");
  } else {
    DestroyMenu(layoutMenu);
  }

  (void)AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  (void)AppendMenuW(menu, MF_STRING, MENU_ITEM_OPEN_HOST, L"Settings");
  (void)AppendMenuW(menu, MF_STRING, MENU_ITEM_OPEN_KEYMAP,
                    L"Keyboard Layout Guide");
  (void)AppendMenuW(menu, MF_STRING, MENU_ITEM_OPEN_PROJECT,
                    L"Suborno Project on GitHub");
  (void)AppendMenuW(menu, MF_STRING, MENU_ITEM_OPEN_ABOUT, L"About Suborno");

  (void)AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  const wchar_t* toggleText = settings.imeEnabled
      ? L"Disable Suborno Bengali input"
      : L"Enable Suborno Bengali input";
  (void)AppendMenuW(menu, MF_STRING, MENU_ITEM_TOGGLE_IME, toggleText);

  POINT menuPoint = point;
  if (menuPoint.x == 0 && menuPoint.y == 0) {
    if (!GetCursorPos(&menuPoint)) {
      const HRESULT error = HRESULT_FROM_WIN32(GetLastError());
      DestroyMenu(menu);
      return error;
    }
  }

  const UINT selectedCommand = TrackPopupMenuEx(
      menu, TPM_RETURNCMD | TPM_NONOTIFY,
      menuPoint.x, menuPoint.y, owner, nullptr);
  DestroyMenu(menu);

  return selectedCommand == 0 ? S_OK : OnMenuSelect(selectedCommand);
}

HRESULT LanguageBarItem::InitMenu(_In_ ITfMenu* /*menu*/) {
  return S_OK;
}

HRESULT LanguageBarItem::OnMenuSelect(UINT menuId) {
  if (const LayoutMenuItem* item = FindLayoutByCommand(menuId)) {
    if (!IsLayoutEnabled(item->layout)) return S_FALSE;
    if (layoutSelector_) layoutSelector_(item->layout);
    UpdateIcon();
    return S_OK;
  }

  if (menuId == MENU_ITEM_TOGGLE_IME) {
    if (imeToggle_) imeToggle_();
    UpdateIcon();
    return S_OK;
  }

  const HWND owner = GetFocusedContextWindow();
  if (menuId == MENU_ITEM_OPEN_HOST) {
    return LaunchSubornoHostCommand(owner, L"--settings");
  }
  if (menuId == MENU_ITEM_OPEN_KEYMAP) {
    return OpenKeyboardLayoutGuide(owner);
  }
  if (menuId == MENU_ITEM_OPEN_PROJECT) {
    const HINSTANCE result = ShellExecuteW(
        owner, L"open", L"https://github.com/jubayerhossaindev/banglaime",
        nullptr, nullptr, SW_SHOWNORMAL);
    const INT_PTR code = reinterpret_cast<INT_PTR>(result);
    return code > 32 ? S_OK : HRESULT_FROM_WIN32(static_cast<DWORD>(code));
  }
  if (menuId == MENU_ITEM_OPEN_ABOUT) {
    return LaunchSubornoHostCommand(owner, L"--about");
  }

  return S_FALSE;
}

HRESULT LanguageBarItem::GetIcon(_Out_ HICON* icon) {
  if (!icon) return E_INVALIDARG;
  *icon = CreateLayoutIcon(CurrentLayout());
  return *icon ? S_OK : E_FAIL;
}

HRESULT LanguageBarItem::GetText(_Out_ BSTR* text) {
  if (!text) return E_INVALIDARG;

  const wchar_t* label = L"বর্ণ";
  switch (CurrentLayout()) {
    case suborno::engine::LayoutId::BornoPhonetic: label = L"বর্ণ"; break;
    case suborno::engine::LayoutId::AvroPhonetic: label = L"অভ্র"; break;
    case suborno::engine::LayoutId::Khipro: label = L"ক্ষিপ্র"; break;
    case suborno::engine::LayoutId::National: label = L"জাতীয়"; break;
    case suborno::engine::LayoutId::Probhat: label = L"প্রভাত"; break;
  }

  *text = SysAllocString(label);
  return *text ? S_OK : E_OUTOFMEMORY;
}

HRESULT LanguageBarItem::AdviseSink(
    __RPC__in REFIID riid,
    __RPC__in_opt IUnknown* punk,
    __RPC__out DWORD* cookie) {
  if (!cookie) return E_INVALIDARG;
  *cookie = 0;
  if (!IsEqualIID(riid, IID_ITfLangBarItemSink)) {
    return CONNECT_E_CANNOTCONNECT;
  }
  if (sink_) return CONNECT_E_ADVISELIMIT;
  if (!punk) return E_INVALIDARG;

  const HRESULT hr = punk->QueryInterface(
      IID_ITfLangBarItemSink, reinterpret_cast<void**>(&sink_));
  if (FAILED(hr) || !sink_) {
    sink_ = nullptr;
    return E_NOINTERFACE;
  }

  *cookie = cookie_;
  return S_OK;
}

HRESULT LanguageBarItem::UnadviseSink(DWORD cookie) {
  if (cookie != cookie_ || !sink_) return CONNECT_E_NOCONNECTION;
  sink_->Release();
  sink_ = nullptr;
  return S_OK;
}

HRESULT LanguageBarItem::AddItem(ITfThreadMgr* threadManager) {
  if (!threadManager) return E_INVALIDARG;
  if (added_) return S_OK;

  ITfLangBarItemMgr* itemManager = nullptr;
  HRESULT hr = threadManager->QueryInterface(
      IID_ITfLangBarItemMgr, reinterpret_cast<void**>(&itemManager));
  if (FAILED(hr) || !itemManager) return FAILED(hr) ? hr : E_UNEXPECTED;

  hr = itemManager->AddItem(this);
  itemManager->Release();
  if (FAILED(hr)) return hr;

  threadManager_ = threadManager;
  threadManager_->AddRef();
  added_ = true;
  return S_OK;
}

HRESULT LanguageBarItem::RemoveItem() noexcept {
  if (!added_) return S_OK;
  if (!threadManager_) return E_UNEXPECTED;

  ITfLangBarItemMgr* itemManager = nullptr;
  HRESULT hr = threadManager_->QueryInterface(
      IID_ITfLangBarItemMgr, reinterpret_cast<void**>(&itemManager));
  if (FAILED(hr) || !itemManager) return FAILED(hr) ? hr : E_UNEXPECTED;

  hr = itemManager->RemoveItem(this);
  itemManager->Release();
  if (SUCCEEDED(hr)) {
    added_ = false;
    threadManager_->Release();
    threadManager_ = nullptr;
  }
  return hr;
}

HRESULT LanguageBarItem::RegisterCompartment(ITfThreadMgr* threadManager) {
  if (!threadManager) return E_INVALIDARG;
  if (compartmentSink_ && conversionCompartmentSink_) return S_OK;

  if (!compartmentSink_) {
    compartmentSink_ = new (std::nothrow) CompartmentEventSink(
        &LanguageBarItem::OnCompartmentChanged, this);
    if (!compartmentSink_) return E_OUTOFMEMORY;

    const HRESULT openResult = compartmentSink_->Advise(
        threadManager, GUID_COMPARTMENT_KEYBOARD_OPENCLOSE);
    if (FAILED(openResult)) {
      compartmentSink_->Release();
      compartmentSink_ = nullptr;
      return openResult;
    }
  }

  if (!conversionCompartmentSink_) {
    conversionCompartmentSink_ = new (std::nothrow) CompartmentEventSink(
        &LanguageBarItem::OnCompartmentChanged, this);
    if (!conversionCompartmentSink_) {
      (void)compartmentSink_->Unadvise();
      compartmentSink_->Release();
      compartmentSink_ = nullptr;
      return E_OUTOFMEMORY;
    }

    const HRESULT conversionResult = conversionCompartmentSink_->Advise(
        threadManager, GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION);
    if (FAILED(conversionResult)) {
      conversionCompartmentSink_->Release();
      conversionCompartmentSink_ = nullptr;
      (void)compartmentSink_->Unadvise();
      compartmentSink_->Release();
      compartmentSink_ = nullptr;
      return conversionResult;
    }
  }
  return S_OK;
}

void LanguageBarItem::UnregisterCompartment() noexcept {
  if (conversionCompartmentSink_) {
    (void)conversionCompartmentSink_->Unadvise();
    conversionCompartmentSink_->Release();
    conversionCompartmentSink_ = nullptr;
  }
  if (compartmentSink_) {
    (void)compartmentSink_->Unadvise();
    compartmentSink_->Release();
    compartmentSink_ = nullptr;
  }
}

HRESULT LanguageBarItem::OnCompartmentChanged(
    void* context, REFGUID /*compartment*/) {
  auto* item = static_cast<LanguageBarItem*>(context);
  if (item) item->UpdateIcon();
  return S_OK;
}

void LanguageBarItem::SetStatus(DWORD status, BOOL enabled) {
  const DWORD previous = status_;
  if (enabled) {
    status_ |= status;
  } else {
    status_ &= ~status;
  }
  if (previous != status_) Notify(TF_LBI_STATUS | TF_LBI_ICON);
}

void LanguageBarItem::UpdateIcon() {
  Notify(TF_LBI_STATUS | TF_LBI_ICON | TF_LBI_TEXT);
}

void LanguageBarItem::Notify(DWORD flags) noexcept {
  if (sink_) (void)sink_->OnUpdate(flags);
}

HWND LanguageBarItem::GetFocusedContextWindow() const noexcept {
  if (threadManager_) {
    ITfDocumentMgr* documentManager = nullptr;
    if (SUCCEEDED(threadManager_->GetFocus(&documentManager)) &&
        documentManager) {
      ITfContext* context = nullptr;
      if (SUCCEEDED(documentManager->GetTop(&context)) && context) {
        ITfContextView* contextView = nullptr;
        if (SUCCEEDED(context->GetActiveView(&contextView)) && contextView) {
          HWND window = nullptr;
          (void)contextView->GetWnd(&window);
          contextView->Release();
          context->Release();
          documentManager->Release();
          if (window) return window;
        } else {
          context->Release();
        }
      }
      documentManager->Release();
    }
  }

  const HWND foreground = GetForegroundWindow();
  if (foreground &&
      GetWindowThreadProcessId(foreground, nullptr) == GetCurrentThreadId()) {
    return foreground;
  }
  return nullptr;
}

suborno::engine::LayoutId LanguageBarItem::CurrentLayout() const {
  return settingsProvider_
      ? settingsProvider_().currentLayout
      : suborno::engine::LayoutId::BornoPhonetic;
}

bool LanguageBarItem::IsLayoutEnabled(
    suborno::engine::LayoutId layout) const {
  if (!settingsProvider_) return true;
  const auto settings = settingsProvider_();
  return settings.enabledLayouts.empty() ||
      std::find(settings.enabledLayouts.begin(),
                settings.enabledLayouts.end(), layout) !=
          settings.enabledLayouts.end();
}

HICON LanguageBarItem::CreateLayoutIcon(
    suborno::engine::LayoutId layout) const {
  UINT resourceId = IDI_ICON_BORNO;
  switch (layout) {
    case suborno::engine::LayoutId::BornoPhonetic:
      resourceId = IDI_ICON_BORNO;
      break;
    case suborno::engine::LayoutId::AvroPhonetic:
      resourceId = IDI_ICON_AVRO;
      break;
    case suborno::engine::LayoutId::Khipro:
      resourceId = IDI_ICON_KHIPRO;
      break;
    case suborno::engine::LayoutId::National:
      resourceId = IDI_ICON_JATIYO;
      break;
    case suborno::engine::LayoutId::Probhat:
      resourceId = IDI_ICON_PROBHAT;
      break;
  }

  const int width = std::max(1, GetSystemMetrics(SM_CXSMICON));
  const int height = std::max(1, GetSystemMetrics(SM_CYSMICON));
  return static_cast<HICON>(LoadImageW(
      g_dllInstance, MAKEINTRESOURCEW(resourceId), IMAGE_ICON,
      width, height, LR_DEFAULTCOLOR | LR_SHARED));
}

}  // namespace suborno::tsf
