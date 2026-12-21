// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "LayoutEditorWindow.h"
#include "AccessibilityProvider.h"
#include "Theme.h"
#include "ThemeDraw.h"
#include "tsf/Globals.h"
#include "tsf/SettingsStore.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <shlobj.h>
#include <sstream>
#include <system_error>
#include <utility>
#include <vector>

namespace suborno::app {

namespace {

constexpr wchar_t kLayoutEditorClassName[] = L"SubornoLayoutEditorWindow";
constexpr int IDC_LE_TEST_INPUT = 6001;
constexpr int IDC_LE_RULE_KEY = 6002;
constexpr int IDC_LE_RULE_VAL = 6003;

const suborno::engine::LayoutId kLayoutIds[5] = {
    suborno::engine::LayoutId::BornoPhonetic, suborno::engine::LayoutId::AvroPhonetic,
    suborno::engine::LayoutId::Khipro,        suborno::engine::LayoutId::National,
    suborno::engine::LayoutId::Probhat,
};

bool IncrementAutoCorrectDictionaryRevision(DWORD &revision) noexcept {
  HKEY key = nullptr;
  const LONG createResult =
      RegCreateKeyExW(HKEY_CURRENT_USER, SUBORNO_REG_KEY, 0, nullptr, REG_OPTION_NON_VOLATILE,
                      KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr);
  if (createResult != ERROR_SUCCESS) {
    return false;
  }

  DWORD currentRevision = 0;
  DWORD valueType = 0;
  DWORD valueSize = sizeof(currentRevision);
  const LONG queryResult =
      RegQueryValueExW(key, L"AutoCorrectDictionaryRevision", nullptr, &valueType,
                       reinterpret_cast<BYTE *>(&currentRevision), &valueSize);
  if (queryResult != ERROR_SUCCESS && queryResult != ERROR_FILE_NOT_FOUND) {
    RegCloseKey(key);
    return false;
  }
  if (queryResult == ERROR_SUCCESS &&
      (valueType != REG_DWORD || valueSize != sizeof(currentRevision))) {
    RegCloseKey(key);
    return false;
  }

  revision = currentRevision == MAXDWORD ? 1u : currentRevision + 1u;
  const LONG writeResult =
      RegSetValueExW(key, L"AutoCorrectDictionaryRevision", 0, REG_DWORD,
                     reinterpret_cast<const BYTE *>(&revision), sizeof(revision));
  RegCloseKey(key);
  return writeResult == ERROR_SUCCESS;
}

std::string EscapeJson(std::string_view value) {
  constexpr char kHex[] = "0123456789abcdef";
  std::string out;
  out.reserve(value.size() + 8);
  for (const char rawChar : value) {
    const auto ch = static_cast<unsigned char>(rawChar);
    switch (ch) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\b':
      out += "\\b";
      break;
    case '\f':
      out += "\\f";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    case '\t':
      out += "\\t";
      break;
    default:
      if (ch < 0x20) {
        out += "\\u00";
        out.push_back(kHex[(ch >> 4) & 0x0F]);
        out.push_back(kHex[ch & 0x0F]);
      } else {
        out.push_back(static_cast<char>(ch));
      }
      break;
    }
  }
  return out;
}

} // namespace

LayoutEditorWindow::LayoutEditorWindow(HINSTANCE hInst, IAppController *controller)
    : hInst_(hInst), controller_(controller) {}

LayoutEditorWindow::~LayoutEditorWindow() {
  Destroy();
}

void LayoutEditorWindow::RebuildFonts() {
  if (fontTitle_)
    DeleteObject(fontTitle_);
  if (fontUi_)
    DeleteObject(fontUi_);
  if (fontBangla_)
    DeleteObject(fontBangla_);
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
  if (!edtInput_)
    return;
  wchar_t buf[512] = {};
  GetWindowTextW(edtInput_, buf, ARRAYSIZE(buf));
  const std::string ascii = draw::WideToUtf8(buf);
  livePreview_ = draw::Utf8ToWide(engine_.ConvertString(ascii, true));
  if (hwnd_)
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void LayoutEditorWindow::SaveCustomRule() {
  const auto fail = [this](const wchar_t *message) {
    statusText_ = message;
    InvalidateRect(hwnd_, nullptr, FALSE);
  };

  // Read the full edit text dynamically. The previous fixed 128-wchar
  // buffers silently truncated longer input, so a different rule than the
  // user typed could be saved without any indication. Overlong input is
  // now rejected with an explicit message instead of being cut.
  constexpr int kMaxRuleChars = 512;
  const auto readEdit = [](HWND edit) {
    const int length = GetWindowTextLengthW(edit);
    std::wstring text(static_cast<size_t>(length) + 1U, L'\0');
    const int copied = GetWindowTextW(edit, text.data(), length + 1);
    text.resize(static_cast<size_t>(copied < 0 ? 0 : copied));
    return text;
  };
  const std::wstring keyWide = readEdit(edtRuleKey_);
  const std::wstring valWide = readEdit(edtRuleVal_);
  if (static_cast<int>(keyWide.size()) > kMaxRuleChars ||
      static_cast<int>(valWide.size()) > kMaxRuleChars) {
    fail(L"Rule is too long: Roman key and Bangla replacement must each be at most 512 "
         L"characters. Nothing was saved.");
    return;
  }

  const std::string key = draw::WideToUtf8(keyWide.c_str());
  const std::string val = draw::WideToUtf8(valWide.c_str());

  if (key.empty() || val.empty()) {
    fail(L"Enter both Roman key and Bangla replacement.");
    return;
  }

  // Build and validate the merged dictionary before replacing the user's file.
  // The old implementation mutated the live engine and truncated the target
  // directly, then showed "Saved" even when directory creation or writing failed.
  wchar_t appData[MAX_PATH] = {};
  if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appData))) {
    fail(L"Unable to access the current user's application-data folder.");
    return;
  }

  const std::filesystem::path dictionaryDir =
      std::filesystem::path(appData) / L"Suborno" / L"dictionaries";
  std::error_code fsError;
  std::filesystem::create_directories(dictionaryDir, fsError);
  if (fsError || !std::filesystem::is_directory(dictionaryDir, fsError) || fsError) {
    fail(L"Unable to create the Suborno dictionary folder. Check folder permissions.");
    return;
  }

  std::string baseJson = "{}";
  const std::wstring existingPath =
      suborno::tsf::ResolveAssetPath(hInst_, L"dictionaries\\ac.json");
  if (!existingPath.empty()) {
    // Bound the read so a corrupt or hostile oversized file cannot exhaust
    // memory. The shipped dictionary is ~43 KB; 16 MiB leaves ample room
    // for legitimate growth while still failing closed with a message.
    constexpr std::uintmax_t kMaxDictionaryBytes = 16U * 1024U * 1024U;
    std::error_code sizeError;
    const std::uintmax_t existingSize =
        std::filesystem::file_size(std::filesystem::path(existingPath), sizeError);
    if (sizeError) {
      fail(L"Unable to read the existing auto-correct dictionary. No changes were saved.");
      return;
    }
    if (existingSize > kMaxDictionaryBytes) {
      fail(L"The existing auto-correct dictionary is larger than 16 MB and cannot be merged "
           L"safely. No changes were saved.");
      return;
    }
    std::ifstream in(std::filesystem::path(existingPath), std::ios::binary);
    if (!in.is_open()) {
      fail(L"Unable to read the existing auto-correct dictionary. No changes were saved.");
      return;
    }
    baseJson.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (in.bad()) {
      fail(L"Unable to read the complete auto-correct dictionary. No changes were saved.");
      return;
    }
  }

  suborno::engine::AutoCorrectDictionary baseDictionary;
  if (!baseDictionary.LoadFromJsonString(baseJson)) {
    fail(L"The existing auto-correct dictionary is invalid JSON. No changes were saved.");
    return;
  }

  auto mergedEntries = baseDictionary.SnapshotEntries();
  mergedEntries[key] = val;

  std::vector<std::pair<std::string, std::string>> orderedEntries(mergedEntries.begin(),
                                                                  mergedEntries.end());
  std::sort(orderedEntries.begin(), orderedEntries.end(),
            [](const auto &left, const auto &right) { return left.first < right.first; });

  std::string mergedJson = "{\n";
  for (size_t i = 0; i < orderedEntries.size(); ++i) {
    if (i > 0) {
      mergedJson += ",\n";
    }
    mergedJson += "  \"" + EscapeJson(orderedEntries[i].first) + "\": \"" +
                  EscapeJson(orderedEntries[i].second) + "\"";
  }
  mergedJson += "\n}\n";

  suborno::engine::AutoCorrectDictionary verifiedDictionary;
  std::string persistedValue;
  if (!verifiedDictionary.LoadFromJsonString(mergedJson) ||
      !verifiedDictionary.Lookup(key, persistedValue) || persistedValue != val) {
    fail(L"The custom rule could not be validated as unique JSON. No changes were saved.");
    return;
  }

  const std::filesystem::path outputPath = dictionaryDir / L"ac.json";
  std::filesystem::path temporaryPath = outputPath;
  temporaryPath += L".tmp." + std::to_wstring(GetCurrentProcessId());

  {
    std::ofstream out(temporaryPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
      fail(L"Unable to create a temporary dictionary file. Check folder permissions.");
      return;
    }
    out.write(mergedJson.data(), static_cast<std::streamsize>(mergedJson.size()));
    out.flush();
    if (!out.good()) {
      out.close();
      DeleteFileW(temporaryPath.c_str());
      fail(L"Unable to write the complete custom dictionary. The previous file was preserved.");
      return;
    }
  }

  if (!MoveFileExW(temporaryPath.c_str(), outputPath.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    DeleteFileW(temporaryPath.c_str());
    fail(L"Unable to safely replace the custom dictionary. The previous file was preserved.");
    return;
  }

  // Publish a monotonic per-user revision after the durable file replacement. The TSF
  // process reads this small registry value before key classification, so a dictionary
  // update is observable even when filesystem timestamp/size metadata is unchanged.
  DWORD dictionaryRevision = 0;
  const bool revisionPublished = IncrementAutoCorrectDictionaryRevision(dictionaryRevision);

  // Publish the in-memory change only after the durable file replacement succeeds.
  engine_.Dictionary().SetEntry(key, val);
  SetWindowTextW(edtRuleKey_, L"");
  SetWindowTextW(edtRuleVal_, L"");
  suborno::tsf::SettingsStore::NotifySettingsChanged();

  // Recreate the active Suborno TSF instance so an updated rule is usable
  // immediately. The refresh helper leaves other input methods untouched.
  const HRESULT refreshResult = suborno::tsf::RefreshActiveSubornoProfile();
  if (!revisionPublished) {
    statusText_ = L"Saved custom rule, but Windows could not publish its reload revision. "
                  L"The active keyboard will retry using the file-change metadata.";
  } else if (FAILED(refreshResult)) {
    statusText_ = L"Saved custom rule, but the active Suborno keyboard could not refresh. "
                  L"Re-select Suborno to apply the change. HRESULT: " +
                  std::to_wstring(static_cast<long>(refreshResult));
  } else if (refreshResult == S_FALSE) {
    statusText_ = L"Saved custom auto-correct rule (" + keyWide + L" -> " + valWide +
                  L"). It will apply when Suborno is active.";
  } else {
    statusText_ =
        L"Saved and refreshed custom auto-correct rule (" + keyWide + L" -> " + valWide + L")";
  }
  UpdateLivePreview();
}
void LayoutEditorWindow::Show(const suborno::engine::SettingsState &st) {
  settings_ = st;
  statusText_.clear();

  const auto &pal = suborno::tsf::GetThemePalette(settings_.theme);
  if (ctrlBgBrush_)
    DeleteObject(ctrlBgBrush_);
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

    hwnd_ =
        CreateWindowExW(WS_EX_APPWINDOW, kLayoutEditorClassName, L"Suborno Keyboard Layout Editor",
                        WS_POPUP, 0, 0, width_, height_, nullptr, nullptr, hInst_, this);
    if (!hwnd_)
      return;

    dpi_ = GetDpiForWindow(hwnd_);
    if (dpi_ == 0)
      dpi_ = 96;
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

    const DWORD editStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL;

    edtInput_ = CreateWindowExW(
        0, L"EDIT", L"ami bangla likhchi", editStyle, s(24), s(124), width_ - s(48), s(30), hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LE_TEST_INPUT)), hInst_, nullptr);
    SendMessageW(edtInput_, WM_SETFONT, reinterpret_cast<WPARAM>(fontUi_), TRUE);

    lblRuleKey_ = CreateWindowExW(
        0, L"STATIC", L"Roman key", WS_CHILD | WS_VISIBLE | SS_LEFT, s(24), s(274), s(190), s(18),
        hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(6102)), hInst_, nullptr);
    SendMessageW(lblRuleKey_, WM_SETFONT, reinterpret_cast<WPARAM>(fontUi_), TRUE);

    edtRuleKey_ = CreateWindowExW(0, L"EDIT", L"", editStyle, s(24), s(296), s(190), s(30), hwnd_,
                                  reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LE_RULE_KEY)),
                                  hInst_, nullptr);
    SendMessageW(edtRuleKey_, WM_SETFONT, reinterpret_cast<WPARAM>(fontUi_), TRUE);

    lblRuleVal_ = CreateWindowExW(
        0, L"STATIC", L"Bangla replacement", WS_CHILD | WS_VISIBLE | SS_LEFT, s(226), s(274),
        s(200), s(18), hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(6103)), hInst_, nullptr);
    SendMessageW(lblRuleVal_, WM_SETFONT, reinterpret_cast<WPARAM>(fontUi_), TRUE);

    edtRuleVal_ = CreateWindowExW(0, L"EDIT", L"", editStyle, s(226), s(296), s(200), s(30), hwnd_,
                                  reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LE_RULE_VAL)),
                                  hInst_, nullptr);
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
    lblRuleKey_ = nullptr;
    edtRuleKey_ = nullptr;
    lblRuleVal_ = nullptr;
    edtRuleVal_ = nullptr;
  }
  if (ctrlBgBrush_) {
    DeleteObject(ctrlBgBrush_);
    ctrlBgBrush_ = nullptr;
  }
  if (fontTitle_) {
    DeleteObject(fontTitle_);
    fontTitle_ = nullptr;
  }
  if (fontUi_) {
    DeleteObject(fontUi_);
    fontUi_ = nullptr;
  }
  if (fontBangla_) {
    DeleteObject(fontBangla_);
    fontBangla_ = nullptr;
  }
}

void LayoutEditorWindow::RefreshTheme(suborno::engine::ThemeId theme) {
  settings_.theme = theme;
  const auto &pal = suborno::tsf::GetThemePalette(theme);
  if (ctrlBgBrush_)
    DeleteObject(ctrlBgBrush_);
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
    const auto &pal = suborno::tsf::GetThemePalette(settings_.theme);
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
    DrawTextW(hdc, L"Type ASCII test keys below to verify live output:", -1, &l1,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT outBox{s(24), s(166), width_ - s(24), s(232)};
    draw::FillRoundRect(hdc, outBox, s(8), pal.cardBg, pal.subtleBorder, 1);
    SelectObject(hdc, fontBangla_);
    SetTextColor(hdc, pal.textPrimary);
    RECT outText{outBox.left + s(12), outBox.top, outBox.right - s(12), outBox.bottom};
    DrawTextW(hdc, livePreview_.c_str(), -1, &outText,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, fontUi_);
    SetTextColor(hdc, pal.textSecondary);
    RECT l2{s(24), s(244), width_ - s(24), s(270)};
    DrawTextW(hdc, L"Add Custom Auto-Correct Rule (Roman Trigger -> Bangla Replacement):", -1, &l2,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    draw::FillRoundRect(hdc, rcAddRuleBtn_, s(6),
                        (hoverId_ == 20) ? pal.surfaceHover : pal.surfaceBg, pal.border, 1);
    SetTextColor(hdc, pal.textPrimary);
    DrawTextW(hdc, L"Add Rule", -1, &rcAddRuleBtn_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (!statusText_.empty()) {
      SetTextColor(hdc, pal.accent);
      RECT stRc{s(24), s(344), width_ - s(24), s(376)};
      DrawTextW(hdc, statusText_.c_str(), -1, &stRc,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    draw::FillRoundRect(hdc, rcUseLayoutBtn_, s(6),
                        (hoverId_ == 21) ? pal.surfaceHover : pal.surfaceBg, pal.border, 1);
    SetTextColor(hdc, pal.textPrimary);
    DrawTextW(hdc, L"Set Active Layout", -1, &rcUseLayoutBtn_,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldF);
  }
  EndPaint(hwnd, &ps);
}

LRESULT CALLBACK LayoutEditorWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  LayoutEditorWindow *self = nullptr;
  if (msg == WM_NCCREATE) {
    auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
    self = static_cast<LayoutEditorWindow *>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<LayoutEditorWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self)
    return DefWindowProcW(hwnd, msg, wParam, lParam);

  if (msg == WM_GETOBJECT) {
    // Live element source (BUG-006): the provider rebuilds this list
    // on every getter, so state never goes stale. The guard keeps a
    // provider that outlives the window from touching freed state.
    auto buildElements = [hwnd, self]() -> std::vector<AccessibilityElement> {
      if (!IsWindow(hwnd) ||
          reinterpret_cast<LayoutEditorWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)) != self) {
        return {};
      }
      std::vector<AccessibilityElement> elements{
          {1, L"Close Layout Editor", self->rcClose_, UIA_ButtonControlTypeId},
          {30, L"Live preview input", {}, UIA_EditControlTypeId, true, false, self->edtInput_, 0},
          {31, L"Roman key", {}, UIA_TextControlTypeId, true, false, self->lblRuleKey_, 0},
          {32, L"Roman key", {}, UIA_EditControlTypeId, true, false, self->edtRuleKey_, 31},
          {33, L"Bangla replacement", {}, UIA_TextControlTypeId, true, false, self->lblRuleVal_, 0},
          {34,
           L"Bangla replacement",
           {},
           UIA_EditControlTypeId,
           true,
           false,
           self->edtRuleVal_,
           33},
          {20, L"Add custom rule", self->rcAddRuleBtn_, UIA_ButtonControlTypeId},
          {21, L"Set active layout", self->rcUseLayoutBtn_, UIA_ButtonControlTypeId},
      };
      // The layout pills are a single-selection radio group, not plain
      // buttons: expose which layout is active through SelectionItem.
      const wchar_t *pillNames[5] = {L"Borno layout", L"Avro layout", L"Khipro layout",
                                     L"National layout", L"Probhat layout"};
      for (int i = 0; i < 5; ++i) {
        AccessibilityElement pill{10 + i, pillNames[i], self->rcLayoutPills_[i],
                                  UIA_RadioButtonControlTypeId};
        pill.selectable = true;
        pill.isSelected = self->settings_.currentLayout == kLayoutIds[i];
        elements.push_back(std::move(pill));
      }
      return elements;
    };
    LRESULT result = 0;
    if (HandleAccessibilityGetObject(hwnd, wParam, lParam, L"Suborno Keyboard Layout Editor",
                                     buildElements, result)) {
      return result;
    }
  }

  switch (msg) {
  case WM_ERASEBKGND:
    return 1;
  case WM_DPICHANGED: {
    const UINT newDpi = HIWORD(wParam);
    if (newDpi != 0 && newDpi != self->dpi_) {
      self->dpi_ = newDpi;
      self->width_ = draw::DpiScale(560, self->dpi_);
      self->height_ = draw::DpiScale(450, self->dpi_);
      self->RebuildFonts();
      auto s = [self](int px) { return draw::DpiScale(px, self->dpi_); };
      self->rcClose_ = {self->width_ - s(38), s(6), self->width_ - s(6), s(38)};
      int px = s(22);
      const int pillW = s(96);
      const int pillH = s(30);
      for (int i = 0; i < 5; ++i) {
        self->rcLayoutPills_[i] = {px, s(56), px + pillW, s(56) + pillH};
        px += pillW + s(8);
      }
      self->rcAddRuleBtn_ = {s(438), s(296), self->width_ - s(24), s(326)};
      self->rcUseLayoutBtn_ = {self->width_ - s(172), self->height_ - s(48), self->width_ - s(24),
                               self->height_ - s(16)};
      const auto place = [](HWND child, int x, int y, int w, int h, HFONT font) {
        if (child) {
          SetWindowPos(child, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
          SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        }
      };
      place(self->edtInput_, s(24), s(124), self->width_ - s(48), s(30), self->fontUi_);
      place(self->lblRuleKey_, s(24), s(274), s(190), s(18), self->fontUi_);
      place(self->edtRuleKey_, s(24), s(296), s(190), s(30), self->fontUi_);
      place(self->lblRuleVal_, s(226), s(274), s(200), s(18), self->fontUi_);
      place(self->edtRuleVal_, s(226), s(296), s(200), s(30), self->fontBangla_);
      const auto *suggested = reinterpret_cast<const RECT *>(lParam);
      if (suggested) {
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, self->width_, self->height_,
                     SWP_NOZORDER | SWP_NOACTIVATE);
      } else {
        SetWindowPos(hwnd, nullptr, 0, 0, self->width_, self->height_,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
      }
      draw::ApplyRoundedWindowRegion(hwnd, s(10));
      InvalidateRect(hwnd, nullptr, TRUE);
    }
    return 0;
  }
  case WM_CTLCOLOREDIT: {
    HDC hdc = reinterpret_cast<HDC>(wParam);
    const auto &pal = suborno::tsf::GetThemePalette(self->settings_.theme);
    SetTextColor(hdc, pal.textPrimary);
    SetBkColor(hdc, pal.surfaceBg);
    return reinterpret_cast<LRESULT>(self->ctrlBgBrush_);
  }
  case WM_CTLCOLORSTATIC: {
    HDC hdc = reinterpret_cast<HDC>(wParam);
    const auto &pal = suborno::tsf::GetThemePalette(self->settings_.theme);
    SetTextColor(hdc, pal.textSecondary);
    SetBkMode(hdc, TRANSPARENT);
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
      SetWindowPos(hwnd, nullptr, self->dragStartWin_.x + (cur.x - self->dragStartCursor_.x),
                   self->dragStartWin_.y + (cur.y - self->dragStartCursor_.y), 0, 0,
                   SWP_NOSIZE | SWP_NOZORDER);
      return 0;
    }
    POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    int nh = 0;
    if (PtInRect(&self->rcClose_, pt))
      nh = 1;
    else if (PtInRect(&self->rcAddRuleBtn_, pt))
      nh = 20;
    else if (PtInRect(&self->rcUseLayoutBtn_, pt))
      nh = 21;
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

} // namespace suborno::app
