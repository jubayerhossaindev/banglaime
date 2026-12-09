// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "LayoutEditorWindow.h"
#include "ThemeDraw.h"
#include "../tsf/Globals.h"
#include "../tsf/SettingsStore.h"
#include "../tsf/Theme.h"

#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace suborno::app {

namespace {

constexpr wchar_t kLayoutEditorClassName[] = L"SubornoLayoutEditorWindow";
constexpr int IDC_LE_TEST_INPUT = 6001;
constexpr int IDC_LE_RULE_KEY = 6002;
constexpr int IDC_LE_RULE_VAL = 6003;

const suborno::engine::LayoutId kLayoutIds[5] = {
    suborno::engine::LayoutId::BornoPhonetic,
    suborno::engine::LayoutId::AvroPhonetic,
    suborno::engine::LayoutId::Khipro,
    suborno::engine::LayoutId::National,
    suborno::engine::LayoutId::Probhat,
};

std::string EscapeJson(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 4);
  for (char c : s) {
    if (c == '"' || c == '\\') out.push_back('\\');
    out.push_back(c);
  }
  return out;
}

}  // namespace

LayoutEditorWindow::LayoutEditorWindow(HINSTANCE hInst, IAppController* controller)
    : hInst_(hInst), controller_(controller) {}

LayoutEditorWindow::~LayoutEditorWindow() { Destroy(); }

void LayoutEditorWindow::RebuildFonts() {
  if (fontTitle_) DeleteObject(fontTitle_);
  if (fontUi_) DeleteObject(fontUi_);
  if (fontBangla_) DeleteObject(fontBangla_);
  fontTitle_ = draw::CreateUiFont(dpi_, 10, FW_SEMIBOLD, L"Segoe UI");
  fontUi_ = draw::CreateUiFont(dpi_, 10, FW_NORMAL, L"Segoe UI");
  fontBangla_ = draw::CreateUiFont(dpi_, 13, FW_NORMAL, L"Nirmala UI");
}

void LayoutEditorWindow::LoadEngineAndRules() {
  const std::wstring acPath = suborno::tsf::ResolveAssetPath(hInst_, L"dictionaries\\ac.json");
  if (!acPath.empty()) {
    engine_.LoadAutoCorrectDictionary(draw::WideToUtf8(acPath));
  }
  const std::wstring khiproPath = suborno::tsf::ResolveAssetPath(hInst_, L"layouts\\bn-khipro.mim");
  if (!khiproPath.empty()) {
    engine_.LoadKhiproSpec(draw::WideToUtf8(khiproPath));
  }
  engine_.SetSettings(settings_);
  UpdateLivePreview();
}

void LayoutEditorWindow::UpdateLivePreview() {
  if (!edtInput_) return;
  wchar_t buf[512] = {};
  GetWindowTextW(edtInput_, buf, ARRAYSIZE(buf));
  const std::string ascii = draw::WideToUtf8(buf);
  livePreview_ = draw::Utf8ToWide(engine_.ConvertString(ascii, true));
  if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void LayoutEditorWindow::SaveCustomRule() {
  wchar_t keyBuf[128] = {};
  wchar_t valBuf[128] = {};
  GetWindowTextW(edtRuleKey_, keyBuf, ARRAYSIZE(keyBuf));
  GetWindowTextW(edtRuleVal_, valBuf, ARRAYSIZE(valBuf));

  const std::string key = draw::WideToUtf8(keyBuf);
  const std::string val = draw::WideToUtf8(valBuf);
  if (key.empty() || val.empty()) {
    statusText_ = L"Enter both Roman key and Bangla replacement.";
    InvalidateRect(hwnd_, nullptr, FALSE);
    return;
  }

  engine_.Dictionary().SetEntry(key, val);

  // Persist merged custom override dictionary under %APPDATA%\Suborno\dictionaries\ac.json
  wchar_t appData[MAX_PATH] = {};
  if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appData))) {
    std::wstring dir = std::wstring(appData) + L"\\Suborno";
    CreateDirectoryW(dir.c_str(), nullptr);
    dir += L"\\dictionaries";
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::filesystem::path outPath = std::filesystem::path(dir) / L"ac.json";

    // Preserve existing file contents if already present
    std::string baseJson;
    const std::wstring existing = suborno::tsf::ResolveAssetPath(hInst_, L"dictionaries\\ac.json");
    if (!existing.empty()) {
      std::ifstream in(std::filesystem::path(existing), std::ios::binary);
      if (in.is_open()) {
        baseJson.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      }
    }
    const size_t closeBrace = baseJson.rfind('}');
    if (closeBrace != std::string::npos) {
      std::string prefix = baseJson.substr(0, closeBrace);
      const bool needsComma = (prefix.find(':') != std::string::npos);
      std::ofstream out(outPath, std::ios::binary | std::ios::trunc);
      if (out.is_open()) {
        out << prefix;
        if (needsComma) out << ",\n";
        out << "  \"" << EscapeJson(key) << "\": \"" << EscapeJson(val) << "\"\n}\n";
      }
    } else {
      std::ofstream out(outPath, std::ios::binary | std::ios::trunc);
      if (out.is_open()) {
        out << "{\n  \"" << EscapeJson(key) << "\": \"" << EscapeJson(val) << "\"\n}\n";
      }
    }
  }

  SetWindowTextW(edtRuleKey_, L"");
  SetWindowTextW(edtRuleVal_, L"");
  suborno::tsf::SettingsStore::NotifySettingsChanged();
  statusText_ = L"Saved custom auto-correct rule (" + std::wstring(keyBuf) + L" -> " + std::wstring(valBuf) + L")";
  UpdateLivePreview();
}

void LayoutEditorWindow::Show(const suborno::engine::SettingsState& st) {
  settings_ = st;
  statusText_.clear();

  const auto& pal = suborno::tsf::GetThemePalette(settings_.theme);
  if (ctrlBgBrush_) DeleteObject(ctrlBgBrush_);
  ctrlBgBrush_ = CreateSolidBrush(pal.surfaceBg);

  if (!hwnd_) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = LayoutEditorWindow::WndProc;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kLayoutEditorClassName;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_APPWINDOW,
        kLayoutEditorClassName,
        L"Suborno Keyboard Layout Editor",
        WS_POPUP,
        0, 0, width_, height_,
        nullptr, nullptr, hInst_, this);
    if (!hwnd_) return;

    dpi_ = GetDpiForWindow(hwnd_);
    if (dpi_ == 0) dpi_ = 96;
    width_ = draw::DpiScale(560, dpi_);
    height_ = draw::DpiScale(450, dpi_);
    RebuildFonts();

    auto s = [this](int px) { return draw::DpiScale(px, dpi_); };
    rcClose_ = {width_ - s(38), s(6), width_ - s(6), s(38)};
    int px = s(22);
    const int pillW = s(96);
    const int pillH = s(30);
    for (int i = 0; i < 5; ++i) {
      rcLayoutPills_[i] = {px, s(56), px + pillW, s(56) + pillH};
      px += pillW + s(8);
    }

    edtInput_ = CreateWindowExW(
        0, L"EDIT", L"ami bangla likhchi",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        s(24), s(124), width_ - s(48), s(30),
        hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LE_TEST_INPUT)), hInst_, nullptr);
    SendMessageW(edtInput_, WM_SETFONT, reinterpret_cast<WPARAM>(fontUi_), TRUE);

    edtRuleKey_ = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        s(24), s(296), s(190), s(30),
        hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LE_RULE_KEY)), hInst_, nullptr);
    SendMessageW(edtRuleKey_, WM_SETFONT, reinterpret_cast<WPARAM>(fontUi_), TRUE);

    edtRuleVal_ = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        s(226), s(296), s(200), s(30),
        hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LE_RULE_VAL)), hInst_, nullptr);
    SendMessageW(edtRuleVal_, WM_SETFONT, reinterpret_cast<WPARAM>(fontBangla_), TRUE);

    rcAddRuleBtn_ = {s(438), s(296), width_ - s(24), s(326)};
    rcUseLayoutBtn_ = {width_ - s(172), height_ - s(48), width_ - s(24), height_ - s(16)};

    RECT wa{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    const int x = wa.left + ((wa.right - wa.left - width_) / 2);
    const int y = wa.top + ((wa.bottom - wa.top - height_) / 2);
    SetWindowPos(hwnd_, nullptr, x, y, width_, height_, SWP_NOZORDER);
    draw::ApplyRoundedWindowRegion(hwnd_, s(10));
  }

  LoadEngineAndRules();
  ShowWindow(hwnd_, SW_SHOWNORMAL);
  SetForegroundWindow(hwnd_);
  InvalidateRect(hwnd_, nullptr, TRUE);
}

void LayoutEditorWindow::Destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
    edtInput_ = nullptr;
    edtRuleKey_ = nullptr;
    edtRuleVal_ = nullptr;
  }
  if (ctrlBgBrush_) { DeleteObject(ctrlBgBrush_); ctrlBgBrush_ = nullptr; }
  if (fontTitle_) { DeleteObject(fontTitle_); fontTitle_ = nullptr; }
  if (fontUi_) { DeleteObject(fontUi_); fontUi_ = nullptr; }
  if (fontBangla_) { DeleteObject(fontBangla_); fontBangla_ = nullptr; }
}

void LayoutEditorWindow::RefreshTheme(suborno::engine::ThemeId theme) {
  settings_.theme = theme;
  const auto& pal = suborno::tsf::GetThemePalette(theme);
  if (ctrlBgBrush_) DeleteObject(ctrlBgBrush_);
  ctrlBgBrush_ = CreateSolidBrush(pal.surfaceBg);
  if (hwnd_ && IsWindowVisible(hwnd_)) {
    InvalidateRect(hwnd_, nullptr, TRUE);
  }
}

void LayoutEditorWindow::OnPaint(HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC screenDc = BeginPaint(hwnd, &ps);
  RECT rc{};
  GetClientRect(hwnd, &rc);

  {
    draw::BufferedPaint bp(hwnd, screenDc, rc);
    HDC hdc = bp.Dc();
    const auto& pal = suborno::tsf::GetThemePalette(settings_.theme);
    auto s = [this](int px) { return draw::DpiScale(px, dpi_); };

    draw::FillRoundRect(hdc, rc, s(10), pal.windowBg, pal.border, 1);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, pal.textPrimary);

    HFONT oldF = static_cast<HFONT>(SelectObject(hdc, fontTitle_));
    RECT titleRc{s(20), s(8), width_ - s(48), s(38)};
    DrawTextW(hdc, L"Keyboard Layout Editor & Live Tester", -1, &titleRc,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (hoverId_ == 1) {
      draw::FillRoundRect(hdc, rcClose_, s(6), pal.surfaceHover, pal.surfaceHover, 0);
    }
    RECT xr = rcClose_;
    InflateRect(&xr, -s(10), -s(10));
    draw::DrawCrossIcon(hdc, xr, pal.textSecondary);

    SelectObject(hdc, fontUi_);
    for (int i = 0; i < 5; ++i) {
      const bool active = (settings_.currentLayout == kLayoutIds[i]);
      const bool hov = (hoverId_ == 10 + i);
      draw::FillRoundRect(hdc, rcLayoutPills_[i], s(6),
                          active ? pal.accent : (hov ? pal.surfaceHover : pal.surfaceBg),
                          pal.border, 1);
      SetTextColor(hdc, active ? pal.accentText : pal.textPrimary);
      const std::wstring lbl = draw::Utf8ToWide(suborno::engine::LayoutShortName(kLayoutIds[i]));
      RECT tr = rcLayoutPills_[i];
      DrawTextW(hdc, lbl.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    SetTextColor(hdc, pal.textSecondary);
    RECT l1{s(24), s(100), s(360), s(120)};
    DrawTextW(hdc, L"Type ASCII test keys below to verify live output:", -1, &l1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT outBox{s(24), s(166), width_ - s(24), s(232)};
    draw::FillRoundRect(hdc, outBox, s(8), pal.cardBg, pal.subtleBorder, 1);
    SelectObject(hdc, fontBangla_);
    SetTextColor(hdc, pal.textPrimary);
    RECT outText{outBox.left + s(12), outBox.top, outBox.right - s(12), outBox.bottom};
    DrawTextW(hdc, livePreview_.c_str(), -1, &outText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, fontUi_);
    SetTextColor(hdc, pal.textSecondary);
    RECT l2{s(24), s(260), width_ - s(24), s(292)};
    DrawTextW(hdc, L"Add Custom Auto-Correct Rule (Roman Trigger -> Bangla Replacement):", -1, &l2,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    draw::FillRoundRect(hdc, rcAddRuleBtn_, s(6),
                        (hoverId_ == 20) ? pal.surfaceHover : pal.surfaceBg, pal.border, 1);
    SetTextColor(hdc, pal.textPrimary);
    DrawTextW(hdc, L"Add Rule", -1, &rcAddRuleBtn_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (!statusText_.empty()) {
      SetTextColor(hdc, pal.accent);
      RECT stRc{s(24), s(344), width_ - s(24), s(376)};
      DrawTextW(hdc, statusText_.c_str(), -1, &stRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    draw::FillRoundRect(hdc, rcUseLayoutBtn_, s(6),
                        (hoverId_ == 21) ? pal.surfaceHover : pal.surfaceBg, pal.border, 1);
    SetTextColor(hdc, pal.textPrimary);
    DrawTextW(hdc, L"Set Active Layout", -1, &rcUseLayoutBtn_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldF);
  }
  EndPaint(hwnd, &ps);
}

LRESULT CALLBACK LayoutEditorWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  LayoutEditorWindow* self = nullptr;
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    self = static_cast<LayoutEditorWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<LayoutEditorWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

  switch (msg) {
    case WM_ERASEBKGND:
      return 1;
    case WM_CTLCOLOREDIT: {
      HDC hdc = reinterpret_cast<HDC>(wParam);
      const auto& pal = suborno::tsf::GetThemePalette(self->settings_.theme);
      SetTextColor(hdc, pal.textPrimary);
      SetBkColor(hdc, pal.surfaceBg);
      return reinterpret_cast<LRESULT>(self->ctrlBgBrush_);
    }
    case WM_COMMAND:
      if (LOWORD(wParam) == IDC_LE_TEST_INPUT && HIWORD(wParam) == EN_CHANGE) {
        self->UpdateLivePreview();
        return 0;
      }
      break;
    case WM_MOUSEMOVE: {
      if (self->dragging_) {
        POINT cur{};
        GetCursorPos(&cur);
        SetWindowPos(hwnd, nullptr,
                     self->dragStartWin_.x + (cur.x - self->dragStartCursor_.x),
                     self->dragStartWin_.y + (cur.y - self->dragStartCursor_.y),
                     0, 0, SWP_NOSIZE | SWP_NOZORDER);
        return 0;
      }
      POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
      int nh = 0;
      if (PtInRect(&self->rcClose_, pt)) nh = 1;
      else if (PtInRect(&self->rcAddRuleBtn_, pt)) nh = 20;
      else if (PtInRect(&self->rcUseLayoutBtn_, pt)) nh = 21;
      else {
        for (int i = 0; i < 5; ++i) {
          if (PtInRect(&self->rcLayoutPills_[i], pt)) {
            nh = 10 + i;
            break;
          }
        }
      }
      if (nh != self->hoverId_) {
        self->hoverId_ = nh;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      TRACKMOUSEEVENT tme{sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0};
      TrackMouseEvent(&tme);
      return 0;
    }
    case WM_MOUSELEAVE:
      if (self->hoverId_ != 0) {
        self->hoverId_ = 0;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      return 0;
    case WM_LBUTTONDOWN: {
      POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
      if (PtInRect(&self->rcClose_, pt)) {
        ShowWindow(hwnd, SW_HIDE);
        return 0;
      }
      for (int i = 0; i < 5; ++i) {
        if (PtInRect(&self->rcLayoutPills_[i], pt)) {
          self->settings_.currentLayout = kLayoutIds[i];
          self->engine_.SetSettings(self->settings_);
          self->UpdateLivePreview();
          return 0;
        }
      }
      if (PtInRect(&self->rcAddRuleBtn_, pt)) {
        self->SaveCustomRule();
        return 0;
      }
      if (PtInRect(&self->rcUseLayoutBtn_, pt)) {
        if (self->controller_) {
          self->controller_->SetLayoutAndStyle(self->settings_.currentLayout,
                                               self->settings_.typingStyle);
        }
        ShowWindow(hwnd, SW_HIDE);
        return 0;
      }
      if (pt.y <= draw::DpiScale(42, self->dpi_)) {
        self->dragging_ = true;
        GetCursorPos(&self->dragStartCursor_);
        RECT wr{};
        GetWindowRect(hwnd, &wr);
        self->dragStartWin_ = {wr.left, wr.top};
        SetCapture(hwnd);
      }
      return 0;
    }
    case WM_LBUTTONUP:
      if (self->dragging_) {
        ReleaseCapture();
        self->dragging_ = false;
      }
      return 0;
    case WM_KEYDOWN:
      if (wParam == VK_ESCAPE) {
        ShowWindow(hwnd, SW_HIDE);
        return 0;
      }
      break;
    case WM_CLOSE:
      ShowWindow(hwnd, SW_HIDE);
      return 0;
    case WM_PAINT:
      self->OnPaint(hwnd);
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace suborno::app
