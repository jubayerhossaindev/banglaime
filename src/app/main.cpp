// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <msctf.h>
#include <shellapi.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../engine/Types.h"
#include "../tsf/Define.h"
#include "../tsf/RegKey.h"
#include "../tsf/SettingsStore.h"
#include "app_resource.h"

namespace {

using suborno::engine::LayoutId;
using suborno::engine::SettingsState;
using suborno::engine::TypingStyle;
using suborno::tsf::RegKey;
using suborno::tsf::SettingsStore;

constexpr UINT WM_TRAY_ICON = WM_APP + 101;
constexpr wchar_t kTrayClassName[] = L"SubornoIME_TrayHostWindow";
constexpr wchar_t kRunRegPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"SubornoIME";

HINSTANCE g_hInst = nullptr;
HWND g_hwndMain = nullptr;
HWND g_hwndControl = nullptr;
NOTIFYICONDATAW g_nid{};
UINT g_wmSettingsChanged = 0;

struct LayoutEntry {
  LayoutId id;
  const wchar_t* label;
};

constexpr LayoutEntry kLayouts[] = {
    {LayoutId::BornoPhonetic, L"Borno Phonetic"},
    {LayoutId::AvroPhonetic, L"Avro Phonetic"},
    {LayoutId::Khipro, L"Khipro"},
    {LayoutId::National, L"National (Jatiyo)"},
    {LayoutId::Probhat, L"Probhat"},
};

bool IsAutoStartEnabled() {
  RegKey key;
  if (key.Open(HKEY_CURRENT_USER, kRunRegPath, KEY_READ) != ERROR_SUCCESS) return false;
  std::wstring val;
  return key.QueryString(kRunValueName, val) == ERROR_SUCCESS && !val.empty();
}

void SetAutoStartEnabled(bool enable) {
  RegKey key;
  if (key.Create(HKEY_CURRENT_USER, kRunRegPath, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) return;
  if (enable) {
    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, ARRAYSIZE(exePath)) > 0) {
      std::wstring cmd = std::wstring(L"\"") + exePath + L"\" --tray";
      key.SetString(kRunValueName, cmd);
    }
  } else {
    RegDeleteValueW(key.Get(), kRunValueName);
  }
}

void UpdateTrayTooltip() {
  const SettingsState st = SettingsStore::Load();
  const wchar_t* layoutName = L"Borno Phonetic";
  for (const auto& entry : kLayouts) {
    if (entry.id == st.currentLayout) {
      layoutName = entry.label;
      break;
    }
  }
  const std::wstring tip = std::wstring(L"Suborno IME — ") +
                           (st.imeEnabled ? L"Bangla" : L"English") +
                           L" (" + layoutName + L")";
  wcsncpy_s(g_nid.szTip, tip.c_str(), _TRUNCATE);
  Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

void SyncMainControlUI(HWND hDlg) {
  if (!hDlg) return;
  const SettingsState st = SettingsStore::Load();
  HWND hCombo = GetDlgItem(hDlg, IDC_COMBO_LAYOUT);
  int sel = 0;
  for (int i = 0; i < static_cast<int>(std::size(kLayouts)); ++i) {
    if (kLayouts[i].id == st.currentLayout) {
      sel = i;
      break;
    }
  }
  SendMessageW(hCombo, CB_SETCURSEL, sel, 0);
  CheckDlgButton(hDlg, IDC_CHK_IME_ENABLED, st.imeEnabled ? BST_CHECKED : BST_UNCHECKED);
  SetDlgItemTextW(hDlg, IDC_TXT_STATUS,
                  st.imeEnabled ? L"Status: Bangla Active (Ctrl+Alt+B to toggle)"
                                : L"Status: English Passthrough (Ctrl+Alt+B to toggle)");
}

INT_PTR CALLBACK AboutDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM /*lParam*/) {
  if (msg == WM_INITDIALOG) return TRUE;
  if (msg == WM_COMMAND && (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)) {
    EndDialog(hDlg, LOWORD(wParam));
    return TRUE;
  }
  return FALSE;
}

INT_PTR CALLBACK KeymapDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM /*lParam*/) {
  if (msg == WM_INITDIALOG) {
    const wchar_t* kRef =
        L"SUBORNO IME — KEYBOARD LAYOUT QUICK REFERENCE\r\n"
        L"==============================================\r\n\r\n"
        L"Global Toggle Shortcut: Ctrl + Alt + B  (Bangla / English passthrough)\r\n\r\n"
        L"1. Borno Phonetic:\r\n"
        L"   - Type Bangla phonetically (e.g., ami -> আমি, bangla -> বাংলা, kkh -> ক্ষ)\r\n"
        L"   - Escape to English with backslash (\\)\r\n\r\n"
        L"2. Avro Phonetic:\r\n"
        L"   - Standard Avro phonetic rules + ac.json dictionary auto-correct\r\n"
        L"   - Use ` (backtick) as join-breaker\r\n\r\n"
        L"3. Khipro:\r\n"
        L"   - Compositional Bangla input powered by bn-khipro.mim\r\n\r\n"
        L"4. National (Jatiyo) & 5. Probhat:\r\n"
        L"   - Fixed layouts supporting Normal (Unicode) and Traditional pre-base kar order.\r\n";
    SetDlgItemTextW(hDlg, IDC_EDT_KEYMAP, kRef);
    return TRUE;
  }
  if (msg == WM_COMMAND && (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)) {
    EndDialog(hDlg, LOWORD(wParam));
    return TRUE;
  }
  return FALSE;
}

INT_PTR CALLBACK SettingsDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM /*lParam*/) {
  switch (msg) {
    case WM_INITDIALOG: {
      const SettingsState st = SettingsStore::Load();
      auto hasLayout = [&](LayoutId id) {
        return std::find(st.enabledLayouts.begin(), st.enabledLayouts.end(), id) !=
               st.enabledLayouts.end();
      };
      CheckDlgButton(hDlg, IDC_CHK_BORNO, hasLayout(LayoutId::BornoPhonetic) ? BST_CHECKED : BST_UNCHECKED);
      CheckDlgButton(hDlg, IDC_CHK_AVRO, hasLayout(LayoutId::AvroPhonetic) ? BST_CHECKED : BST_UNCHECKED);
      CheckDlgButton(hDlg, IDC_CHK_KHIPRO, hasLayout(LayoutId::Khipro) ? BST_CHECKED : BST_UNCHECKED);
      CheckDlgButton(hDlg, IDC_CHK_NATIONAL, hasLayout(LayoutId::National) ? BST_CHECKED : BST_UNCHECKED);
      CheckDlgButton(hDlg, IDC_CHK_PROBHAT, hasLayout(LayoutId::Probhat) ? BST_CHECKED : BST_UNCHECKED);
      CheckDlgButton(hDlg, IDC_CHK_AUTOCORRECT, st.phoneticAutoCorrect ? BST_CHECKED : BST_UNCHECKED);
      CheckDlgButton(hDlg, IDC_CHK_TRADITIONAL,
                     st.typingStyle == TypingStyle::Traditional ? BST_CHECKED : BST_UNCHECKED);
      CheckDlgButton(hDlg, IDC_CHK_AUTOSTART, IsAutoStartEnabled() ? BST_CHECKED : BST_UNCHECKED);
      return TRUE;
    }
    case WM_COMMAND: {
      const WORD id = LOWORD(wParam);
      if (id == IDC_CHK_BORNO || id == IDC_CHK_AVRO || id == IDC_CHK_KHIPRO ||
          id == IDC_CHK_NATIONAL || id == IDC_CHK_PROBHAT) {
        if (IsDlgButtonChecked(hDlg, IDC_CHK_BORNO) == BST_UNCHECKED &&
            IsDlgButtonChecked(hDlg, IDC_CHK_AVRO) == BST_UNCHECKED &&
            IsDlgButtonChecked(hDlg, IDC_CHK_KHIPRO) == BST_UNCHECKED &&
            IsDlgButtonChecked(hDlg, IDC_CHK_NATIONAL) == BST_UNCHECKED &&
            IsDlgButtonChecked(hDlg, IDC_CHK_PROBHAT) == BST_UNCHECKED) {
          CheckDlgButton(hDlg, id, BST_CHECKED);
        }
        return TRUE;
      }
      if (id == IDOK) {
        SettingsState st = SettingsStore::Load();
        st.enabledLayouts.clear();
        if (IsDlgButtonChecked(hDlg, IDC_CHK_BORNO) == BST_CHECKED)
          st.enabledLayouts.push_back(LayoutId::BornoPhonetic);
        if (IsDlgButtonChecked(hDlg, IDC_CHK_AVRO) == BST_CHECKED)
          st.enabledLayouts.push_back(LayoutId::AvroPhonetic);
        if (IsDlgButtonChecked(hDlg, IDC_CHK_KHIPRO) == BST_CHECKED)
          st.enabledLayouts.push_back(LayoutId::Khipro);
        if (IsDlgButtonChecked(hDlg, IDC_CHK_NATIONAL) == BST_CHECKED)
          st.enabledLayouts.push_back(LayoutId::National);
        if (IsDlgButtonChecked(hDlg, IDC_CHK_PROBHAT) == BST_CHECKED)
          st.enabledLayouts.push_back(LayoutId::Probhat);
        if (st.enabledLayouts.empty()) {
          st.enabledLayouts.push_back(LayoutId::BornoPhonetic);
        }
        if (std::find(st.enabledLayouts.begin(), st.enabledLayouts.end(), st.currentLayout) ==
            st.enabledLayouts.end()) {
          st.currentLayout = st.enabledLayouts.front();
        }
        st.phoneticAutoCorrect = (IsDlgButtonChecked(hDlg, IDC_CHK_AUTOCORRECT) == BST_CHECKED);
        st.typingStyle = (IsDlgButtonChecked(hDlg, IDC_CHK_TRADITIONAL) == BST_CHECKED)
                             ? TypingStyle::Traditional
                             : TypingStyle::Normal;
        SettingsStore::Save(st);
        SetAutoStartEnabled(IsDlgButtonChecked(hDlg, IDC_CHK_AUTOSTART) == BST_CHECKED);
        SettingsStore::NotifySettingsChanged();
        UpdateTrayTooltip();
        SyncMainControlUI(g_hwndControl);
        EndDialog(hDlg, IDOK);
        return TRUE;
      }
      if (id == IDCANCEL) {
        EndDialog(hDlg, IDCANCEL);
        return TRUE;
      }
      break;
    }
  }
  return FALSE;
}

INT_PTR CALLBACK MainControlDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM /*lParam*/) {
  switch (msg) {
    case WM_INITDIALOG: {
      g_hwndControl = hDlg;
      HWND hCombo = GetDlgItem(hDlg, IDC_COMBO_LAYOUT);
      for (const auto& entry : kLayouts) {
        SendMessageW(hCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(entry.label));
      }
      HICON hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(IDI_APP_ICON));
      SendMessageW(hDlg, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hIcon));
      SendMessageW(hDlg, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hIcon));
      SyncMainControlUI(hDlg);
      return TRUE;
    }
    case WM_COMMAND: {
      const WORD id = LOWORD(wParam);
      const WORD code = HIWORD(wParam);
      if (id == IDC_COMBO_LAYOUT && code == CBN_SELCHANGE) {
        const int idx = static_cast<int>(SendDlgItemMessageW(hDlg, IDC_COMBO_LAYOUT, CB_GETCURSEL, 0, 0));
        if (idx >= 0 && idx < static_cast<int>(std::size(kLayouts))) {
          SettingsState st = SettingsStore::Load();
          st.currentLayout = kLayouts[idx].id;
          SettingsStore::Save(st);
          SettingsStore::NotifySettingsChanged();
          UpdateTrayTooltip();
          SyncMainControlUI(hDlg);
        }
        return TRUE;
      }
      if (id == IDC_CHK_IME_ENABLED) {
        SettingsState st = SettingsStore::Load();
        st.imeEnabled = (IsDlgButtonChecked(hDlg, IDC_CHK_IME_ENABLED) == BST_CHECKED);
        SettingsStore::Save(st);
        SettingsStore::NotifySettingsChanged();
        UpdateTrayTooltip();
        SyncMainControlUI(hDlg);
        return TRUE;
      }
      if (id == IDC_BTN_SETTINGS) {
        DialogBoxW(g_hInst, MAKEINTRESOURCEW(IDD_SETTINGS), hDlg, SettingsDlgProc);
        return TRUE;
      }
      if (id == IDC_BTN_KEYMAP) {
        DialogBoxW(g_hInst, MAKEINTRESOURCEW(IDD_KEYMAP), hDlg, KeymapDlgProc);
        return TRUE;
      }
      if (id == IDC_BTN_ABOUT) {
        DialogBoxW(g_hInst, MAKEINTRESOURCEW(IDD_ABOUT), hDlg, AboutDlgProc);
        return TRUE;
      }
      if (id == IDC_BTN_HIDE || id == IDCANCEL) {
        ShowWindow(hDlg, SW_HIDE);
        return TRUE;
      }
      break;
    }
    case WM_CLOSE:
      ShowWindow(hDlg, SW_HIDE);
      return TRUE;
  }
  return FALSE;
}

void ShowControlWindow() {
  if (!g_hwndControl) {
    g_hwndControl = CreateDialogW(g_hInst, MAKEINTRESOURCEW(IDD_MAIN_CONTROL), g_hwndMain,
                                  MainControlDlgProc);
  }
  if (g_hwndControl) {
    SyncMainControlUI(g_hwndControl);
    ShowWindow(g_hwndControl, SW_SHOWNORMAL);
    SetForegroundWindow(g_hwndControl);
  }
}

void ShowTrayContextMenu(HWND hwnd) {
  HMENU hMenu = CreatePopupMenu();
  if (!hMenu) return;

  const SettingsState st = SettingsStore::Load();
  AppendMenuW(hMenu, MF_STRING, IDM_TRAY_OPEN, L"Open Suborno Control Panel");
  AppendMenuW(hMenu, MF_STRING | (st.imeEnabled ? MF_CHECKED : 0), IDM_TRAY_TOGGLE,
              L"Bangla Mode (Ctrl+Alt+B)");
  AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(hMenu, MF_STRING | (st.currentLayout == LayoutId::BornoPhonetic ? MF_CHECKED : 0),
              IDM_TRAY_BORNO, L"Borno Phonetic");
  AppendMenuW(hMenu, MF_STRING | (st.currentLayout == LayoutId::AvroPhonetic ? MF_CHECKED : 0),
              IDM_TRAY_AVRO, L"Avro Phonetic");
  AppendMenuW(hMenu, MF_STRING | (st.currentLayout == LayoutId::Khipro ? MF_CHECKED : 0),
              IDM_TRAY_KHIPRO, L"Khipro");
  AppendMenuW(hMenu, MF_STRING | (st.currentLayout == LayoutId::National ? MF_CHECKED : 0),
              IDM_TRAY_NATIONAL, L"National (Jatiyo)");
  AppendMenuW(hMenu, MF_STRING | (st.currentLayout == LayoutId::Probhat ? MF_CHECKED : 0),
              IDM_TRAY_PROBHAT, L"Probhat");
  AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(hMenu, MF_STRING, IDM_TRAY_SETTINGS, L"Settings...");
  AppendMenuW(hMenu, MF_STRING, IDM_TRAY_KEYMAP, L"Keymap Reference...");
  AppendMenuW(hMenu, MF_STRING, IDM_TRAY_ABOUT, L"About & License...");
  AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(hMenu, MF_STRING, IDM_TRAY_EXIT, L"Exit Suborno");

  POINT pt{};
  GetCursorPos(&pt);
  SetForegroundWindow(hwnd);
  TrackPopupMenu(hMenu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, nullptr);
  DestroyMenu(hMenu);
}

LRESULT CALLBACK TrayHostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  if (g_wmSettingsChanged != 0 && msg == g_wmSettingsChanged) {
    UpdateTrayTooltip();
    SyncMainControlUI(g_hwndControl);
    return 0;
  }

  switch (msg) {
    case WM_TRAY_ICON:
      if (lParam == WM_LBUTTONDBLCLK || lParam == WM_LBUTTONUP) {
        ShowControlWindow();
      } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
        ShowTrayContextMenu(hwnd);
      }
      return 0;
    case WM_COMMAND: {
      SettingsState st = SettingsStore::Load();
      switch (LOWORD(wParam)) {
        case IDM_TRAY_OPEN:     ShowControlWindow(); break;
        case IDM_TRAY_TOGGLE:   st.imeEnabled = !st.imeEnabled; break;
        case IDM_TRAY_BORNO:    st.currentLayout = LayoutId::BornoPhonetic; break;
        case IDM_TRAY_AVRO:     st.currentLayout = LayoutId::AvroPhonetic; break;
        case IDM_TRAY_KHIPRO:   st.currentLayout = LayoutId::Khipro; break;
        case IDM_TRAY_NATIONAL: st.currentLayout = LayoutId::National; break;
        case IDM_TRAY_PROBHAT:  st.currentLayout = LayoutId::Probhat; break;
        case IDM_TRAY_SETTINGS:
          DialogBoxW(g_hInst, MAKEINTRESOURCEW(IDD_SETTINGS), hwnd, SettingsDlgProc);
          return 0;
        case IDM_TRAY_KEYMAP:
          DialogBoxW(g_hInst, MAKEINTRESOURCEW(IDD_KEYMAP), hwnd, KeymapDlgProc);
          return 0;
        case IDM_TRAY_ABOUT:
          DialogBoxW(g_hInst, MAKEINTRESOURCEW(IDD_ABOUT), hwnd, AboutDlgProc);
          return 0;
        case IDM_TRAY_EXIT:
          PostQuitMessage(0);
          return 0;
        default:
          return 0;
      }
      SettingsStore::Save(st);
      SettingsStore::NotifySettingsChanged();
      UpdateTrayTooltip();
      SyncMainControlUI(g_hwndControl);
      return 0;
    }
    case WM_CLOSE:
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
    default:
      return DefWindowProcW(hwnd, msg, wParam, lParam);
  }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE /*hPrev*/, PWSTR lpCmdLine, int /*nCmdShow*/) {
  g_hInst = hInstance;
  const std::wstring cmdLine = lpCmdLine ? lpCmdLine : L"";

  if (cmdLine.find(L"--quit") != std::wstring::npos) {
    HWND existing = FindWindowW(kTrayClassName, nullptr);
    if (existing) {
      PostMessageW(existing, WM_CLOSE, 0, 0);
    }
    return 0;
  }

  HANDLE hMutex = CreateMutexW(nullptr, TRUE, SUBORNO_SINGLE_MUTEX);
  if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
    HWND existing = FindWindowW(kTrayClassName, nullptr);
    if (existing) {
      PostMessageW(existing, WM_COMMAND, IDM_TRAY_OPEN, 0);
    }
    CloseHandle(hMutex);
    return 0;
  }

  INITCOMMONCONTROLSEX icc{sizeof(INITCOMMONCONTROLSEX), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES};
  InitCommonControlsEx(&icc);
  g_wmSettingsChanged = RegisterWindowMessageW(SUBORNO_SYNC_MSG_NAME);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(WNDCLASSEXW);
  wc.lpfnWndProc = TrayHostWndProc;
  wc.hInstance = g_hInst;
  wc.lpszClassName = kTrayClassName;
  RegisterClassExW(&wc);

  g_hwndMain = CreateWindowExW(0, kTrayClassName, L"Suborno IME Host", WS_OVERLAPPEDWINDOW,
                               0, 0, 0, 0, nullptr, nullptr, g_hInst, nullptr);
  if (!g_hwndMain) {
    if (hMutex) CloseHandle(hMutex);
    return 1;
  }

  g_nid.cbSize = sizeof(NOTIFYICONDATAW);
  g_nid.hWnd = g_hwndMain;
  g_nid.uID = 1;
  g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  g_nid.uCallbackMessage = WM_TRAY_ICON;
  g_nid.hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(IDI_APP_ICON));
  Shell_NotifyIconW(NIM_ADD, &g_nid);
  UpdateTrayTooltip();

  if (cmdLine.find(L"--settings") != std::wstring::npos) {
    DialogBoxW(g_hInst, MAKEINTRESOURCEW(IDD_SETTINGS), g_hwndMain, SettingsDlgProc);
  } else if (cmdLine.find(L"--tray") == std::wstring::npos) {
    ShowControlWindow();
  }

  MSG msg{};
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    if (g_hwndControl && IsDialogMessageW(g_hwndControl, &msg)) {
      continue;
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  Shell_NotifyIconW(NIM_DELETE, &g_nid);
  if (hMutex) CloseHandle(hMutex);
  return static_cast<int>(msg.wParam);
}
