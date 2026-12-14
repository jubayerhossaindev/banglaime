// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from the Borno Lite global-input model (Copyright (C) Jayed Ahsan Saad).

#include "KeyboardHook.h"

#include "../engine/Unicode.h"

#include <array>
#include <climits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace suborno::app {

using suborno::engine::LayoutShortcut;

namespace {
void WriteKeyboardHookDiagnostic(std::string_view message) {
  std::array<wchar_t, 32768> path{};
  const DWORD pathLength = GetEnvironmentVariableW(
      L"SUBORNO_KEYBOARD_HOOK_TRACE", path.data(),
      static_cast<DWORD>(path.size()));
  if (pathLength == 0 || pathLength >= path.size()) return;

  HANDLE file = CreateFileW(path.data(), FILE_APPEND_DATA,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return;

  DWORD bytesWritten = 0;
  const DWORD bytesToWrite = static_cast<DWORD>(message.size());
  WriteFile(file, message.data(), bytesToWrite, &bytesWritten, nullptr);
  CloseHandle(file);
}
}  // namespace

KeyboardHook* KeyboardHook::activeInstance_ = nullptr;

KeyboardHook::~KeyboardHook() {
  Stop();
}

bool KeyboardHook::Start(HINSTANCE instance,
                         const suborno::engine::SettingsState& settings,
                         const std::wstring& applicationDirectory,
                         ImeStateChanged imeStateChanged,
                         std::wstring& error) {
  if (hook_) return true;
  if (activeInstance_ && activeInstance_ != this) {
    error = L"Another Suborno keyboard hook is already active.";
    return false;
  }

  instance_ = instance;
  controlDown_ = false;
  altDown_ = false;
  shiftDown_ = false;
  windowsKeyDown_ = false;
  settings_ = settings;
  engine_.SetSettings(settings_);
  imeStateChanged_ = std::move(imeStateChanged);
  processId_ = GetCurrentProcessId();

  const std::wstring dictionaryPath =
      applicationDirectory + L"\\assets\\dictionaries\\ac.json";
  const std::wstring khiproPath =
      applicationDirectory + L"\\assets\\layouts\\bn-khipro.mim";
  const std::u16string dictionaryPathUtf16(
      reinterpret_cast<const char16_t*>(dictionaryPath.data()),
      reinterpret_cast<const char16_t*>(dictionaryPath.data() + dictionaryPath.size()));
  const std::u16string khiproPathUtf16(
      reinterpret_cast<const char16_t*>(khiproPath.data()),
      reinterpret_cast<const char16_t*>(khiproPath.data() + khiproPath.size()));

  if (!engine_.LoadAutoCorrectDictionary(
          suborno::engine::unicode::Utf16ToUtf8(dictionaryPathUtf16))) {
    error = L"Suborno could not load its bundled auto-correct dictionary.";
    return false;
  }
  if (!engine_.LoadKhiproSpec(
          suborno::engine::unicode::Utf16ToUtf8(khiproPathUtf16))) {
    error = L"Suborno could not load its bundled Khipro keyboard layout.";
    return false;
  }

  keyboardLayout_ = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
  if (!keyboardLayout_) keyboardLayout_ = GetKeyboardLayout(0);
  if (!keyboardLayout_) {
    error = L"Suborno could not initialize a keyboard layout for physical key translation.";
    return false;
  }

  activeInstance_ = this;
  hook_ = SetWindowsHookExW(WH_KEYBOARD_LL, HookProc, instance_, 0);
  if (!hook_) {
    const DWORD errorCode = GetLastError();
    activeInstance_ = nullptr;
    error = L"Suborno could not install its keyboard input handler. Windows error: " +
            std::to_wstring(errorCode);
    return false;
  }
  return true;
}

bool KeyboardHook::Stop() noexcept {
  if (!hook_) {
    if (activeInstance_ == this) activeInstance_ = nullptr;
    return true;
  }

  const HHOOK hook = hook_;
  hook_ = nullptr;
  const BOOL unhooked = UnhookWindowsHookEx(hook);
  if (activeInstance_ == this) activeInstance_ = nullptr;
  controlDown_ = false;
  altDown_ = false;
  shiftDown_ = false;
  windowsKeyDown_ = false;
  return unhooked != FALSE;
}

void KeyboardHook::SetSettings(const suborno::engine::SettingsState& settings) {
  if (GetForegroundWindow() == compositionWindow_) {
    CommitComposition();
  } else {
    ResetCompositionForFocusChange();
  }
  settings_ = settings;
  suborno::engine::ClampSettings(settings_);
  engine_.SetSettings(settings_);
}

LRESULT CALLBACK KeyboardHook::HookProc(int code, WPARAM wParam, LPARAM lParam) {
  KeyboardHook* instance = activeInstance_;
  if (instance && code >= 0 && instance->HandleKey(code, wParam, lParam)) {
    return 1;
  }
  return CallNextHookEx(instance ? instance->hook_ : nullptr, code, wParam, lParam);
}

LRESULT KeyboardHook::HandleKey(int code, WPARAM wParam, LPARAM lParam) {
  if (code != HC_ACTION || lParam == 0) {
    return false;
  }

  const auto* key = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
  if (key->dwExtraInfo == kInjectedInputTag) return false;
  const bool keyDown = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
  const bool keyUp = wParam == WM_KEYUP || wParam == WM_SYSKEYUP;
  if (!keyDown && !keyUp) return false;
  UpdateModifierState(key->vkCode, keyDown,
                      (key->flags & LLKHF_EXTENDED) != 0);
  if (!keyDown) return false;

  HWND foreground = GetForegroundWindow();
  if (foreground) {
    DWORD foregroundProcessId = 0;
    GetWindowThreadProcessId(foreground, &foregroundProcessId);
    if (foregroundProcessId == processId_) {
      ResetCompositionForFocusChange();
      compositionWindow_ = foreground;
      return false;
    }
  }

  if (foreground != compositionWindow_) {
    ResetCompositionForFocusChange();
    compositionWindow_ = foreground;
  }

  if (IsToggleShortcut(wParam)) {
    ToggleIme();
    return true;
  }
  if (!settings_.imeEnabled) return false;

  const bool ctrl = controlDown_;
  if (ctrl && wParam == VK_BACK && engine_.IsComposing()) {
    engine_.ProcessCancel();
    ReplaceComposition({});
    return true;
  }

  if (IsModifierDown()) {
    CommitComposition();
    return false;
  }

  if (wParam == VK_BACK) {
    if (!engine_.IsComposing()) return false;
    const auto update = engine_.ProcessBackspace();
    ReplaceComposition(update.composedUtf8);
    return true;
  }
  if (wParam == VK_ESCAPE && engine_.IsComposing()) {
    engine_.ProcessCancel();
    ReplaceComposition({});
    return true;
  }
  if (wParam == VK_SPACE || wParam == VK_RETURN || wParam == VK_TAB ||
      wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP ||
      wParam == VK_DOWN || wParam == VK_HOME || wParam == VK_END) {
    CommitComposition();
    return false;
  }

  const wchar_t translated = TranslateVirtualKey(key->vkCode, key->scanCode);
  if (translated >= 0x21 && translated <= 0x7E) {
    const auto update = engine_.ProcessChar(static_cast<char>(translated));
    if (update.handled) {
      WriteKeyboardHookDiagnostic(
          "key vk=" + std::to_string(key->vkCode) +
          " char=" + std::to_string(static_cast<unsigned int>(translated)) +
          " rawBytes=" + std::to_string(update.rawKeysUtf8.size()) + "\r\n");
      ReplaceComposition(update.composedUtf8);
      return true;
    }
  }

  if (engine_.IsComposing()) CommitComposition();
  return false;
}

void KeyboardHook::UpdateModifierState(UINT virtualKey,
                                      bool keyDown,
                                      bool extended) {
  switch (virtualKey) {
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL:
      controlDown_ = keyDown;
      break;
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
      altDown_ = keyDown;
      break;
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT:
      shiftDown_ = keyDown;
      break;
    case VK_LWIN:
    case VK_RWIN:
      windowsKeyDown_ = keyDown;
      break;
    default:
      break;
  }

  if (virtualKey == VK_CONTROL && extended) controlDown_ = keyDown;
  if (virtualKey == VK_MENU && extended) altDown_ = keyDown;
}

bool KeyboardHook::IsModifierDown() const noexcept {
  return controlDown_ || altDown_ || windowsKeyDown_;
}

bool KeyboardHook::IsToggleShortcut(WPARAM key) const {
  const bool ctrl = controlDown_;
  const bool alt = altDown_;
  const bool shift = shiftDown_;
  const bool win = windowsKeyDown_;

  switch (settings_.layoutShortcut) {
    case LayoutShortcut::F1: return key == VK_F1 && !ctrl && !alt && !shift;
    case LayoutShortcut::F2: return key == VK_F2 && !ctrl && !alt && !shift;
    case LayoutShortcut::F3: return key == VK_F3 && !ctrl && !alt && !shift;
    case LayoutShortcut::F4: return key == VK_F4 && !ctrl && !alt && !shift;
    case LayoutShortcut::F10: return key == VK_F10 && !ctrl && !alt && !shift;
    case LayoutShortcut::F12: return key == VK_F12 && !ctrl && !alt && !shift;
    case LayoutShortcut::CtrlSpace: return key == VK_SPACE && ctrl && !alt && !shift;
    case LayoutShortcut::AltShift: return key == VK_SHIFT && alt && !ctrl;
    case LayoutShortcut::WinSpace: return key == VK_SPACE && win && !ctrl && !alt;
    case LayoutShortcut::CtrlAltB: return key == 'B' && ctrl && alt && !shift;
    default: return false;
  }
}

wchar_t KeyboardHook::TranslateVirtualKey(UINT key, UINT scanCode) const {
  std::array<BYTE, 256> keyboardState{};
  if (!GetKeyboardState(keyboardState.data())) return 0;
  if (settings_.ignoreCapsLock) {
    keyboardState[VK_CAPITAL] =
        static_cast<BYTE>(keyboardState[VK_CAPITAL] & 0xFEU);
  }
  keyboardState[key] =
      static_cast<BYTE>(keyboardState[key] | 0x80U);

  wchar_t translatedCharacter = L'\0';
  const UINT mappedScanCode = scanCode != 0
      ? scanCode
      : MapVirtualKeyExW(key, MAPVK_VK_TO_VSC, keyboardLayout_);
  if (ToUnicodeEx(key, mappedScanCode, keyboardState.data(),
                  &translatedCharacter, 1, 0, keyboardLayout_) == 1) {
    return translatedCharacter;
  }
  return 0;
}

void KeyboardHook::ToggleIme() {
  const auto update = engine_.ToggleImeEnabled();
  ReplaceComposition(update.committedUtf8);
  shownCompositionUtf8_.clear();
  settings_ = engine_.GetSettings();
  if (imeStateChanged_) imeStateChanged_(settings_.imeEnabled);
}

void KeyboardHook::CommitComposition() {
  if (!engine_.IsComposing()) return;
  const auto update = engine_.ProcessCommit();
  ReplaceComposition(update.committedUtf8);
  shownCompositionUtf8_.clear();
}

void KeyboardHook::ReplaceComposition(const std::string& textUtf8) {
  const auto previousClusters =
      suborno::engine::unicode::SplitGraphemeClustersUtf8(shownCompositionUtf8_);
  size_t commonBytes = 0;
  while (commonBytes < shownCompositionUtf8_.size() &&
         commonBytes < textUtf8.size() &&
         shownCompositionUtf8_[commonBytes] == textUtf8[commonBytes]) {
    ++commonBytes;
  }
  while (commonBytes > 0 && commonBytes < shownCompositionUtf8_.size() &&
         (static_cast<unsigned char>(shownCompositionUtf8_[commonBytes]) &
          0xC0U) == 0x80U) {
    --commonBytes;
  }

  size_t sharedClusterCount = 0;
  size_t sharedPrefixBytes = 0;
  for (const auto& cluster : previousClusters) {
    if (sharedPrefixBytes + cluster.size() > commonBytes) break;
    sharedPrefixBytes += cluster.size();
    ++sharedClusterCount;
  }
  const size_t backspaces = previousClusters.size() - sharedClusterCount;
  const std::string changedText = textUtf8.substr(sharedPrefixBytes);
  const bool inputSent = SendCompositionInput(backspaces, changedText);
  WriteKeyboardHookDiagnostic(
      "replace oldClusters=" + std::to_string(backspaces) +
      " sharedClusters=" + std::to_string(sharedClusterCount) +
      " inputSent=" + std::to_string(inputSent) +
      " insertedBytes=" + std::to_string(changedText.size()) +
      "\r\n");
  if (!inputSent) {
    OutputDebugStringW(L"Suborno: failed to replace the active composition.\n");
    shownCompositionUtf8_.clear();
    return;
  }
  shownCompositionUtf8_ = textUtf8;
}

bool KeyboardHook::SendCompositionInput(
    size_t backspaceCount,
    const std::string& textUtf8) const {
  const std::u16string utf16 =
      suborno::engine::unicode::Utf8ToUtf16(textUtf8);
  const size_t maxInputUnits = static_cast<size_t>(UINT_MAX) / 2U;
  if (backspaceCount > maxInputUnits ||
      utf16.size() > maxInputUnits - backspaceCount) {
    return false;
  }

  const size_t inputUnitCount = backspaceCount + utf16.size();
  if (inputUnitCount == 0) return true;

  if (backspaceCount > 0) {
    std::vector<INPUT> backspaceInputs(backspaceCount * 2);
    for (size_t i = 0; i < backspaceCount; ++i) {
      INPUT& down = backspaceInputs[i * 2];
      down.type = INPUT_KEYBOARD;
      down.ki.wVk = VK_BACK;
      down.ki.dwExtraInfo = kInjectedInputTag;

      INPUT& up = backspaceInputs[i * 2 + 1];
      up.type = INPUT_KEYBOARD;
      up.ki.wVk = VK_BACK;
      up.ki.dwFlags = KEYEVENTF_KEYUP;
      up.ki.dwExtraInfo = kInjectedInputTag;
    }
    const UINT sent = SendInput(static_cast<UINT>(backspaceInputs.size()),
                                backspaceInputs.data(), sizeof(INPUT));
    if (static_cast<size_t>(sent) != backspaceInputs.size()) return false;
  }

  if (utf16.empty()) return true;

  std::vector<INPUT> unicodeInputs(utf16.size() * 2);
  for (size_t i = 0; i < utf16.size(); ++i) {
    const WORD codeUnit = static_cast<WORD>(utf16[i]);
    INPUT& down = unicodeInputs[i * 2];
    down.type = INPUT_KEYBOARD;
    down.ki.wScan = codeUnit;
    down.ki.dwFlags = KEYEVENTF_UNICODE;
    down.ki.dwExtraInfo = kInjectedInputTag;

    INPUT& up = unicodeInputs[i * 2 + 1];
    up.type = INPUT_KEYBOARD;
    up.ki.wScan = codeUnit;
    up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
    up.ki.dwExtraInfo = kInjectedInputTag;
  }
  const UINT sent = SendInput(static_cast<UINT>(unicodeInputs.size()),
                              unicodeInputs.data(), sizeof(INPUT));
  return static_cast<size_t>(sent) == unicodeInputs.size();
}

void KeyboardHook::ResetCompositionForFocusChange() {
  if (engine_.IsComposing()) engine_.ProcessCommit();
  shownCompositionUtf8_.clear();
}

}  // namespace suborno::app
