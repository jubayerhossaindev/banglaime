// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// CI diagnostic using the same profile activation API as the Top Bar.
#include "../src/tsf/Globals.h"
#include "../src/tsf/ProfileActivation.h"
#include <msctf.h>
#include <array>
#include <cwchar>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {
struct Entry {
  const GUID* guid;
  suborno::engine::LayoutId layout;
  const wchar_t* name;
};

constexpr std::array<Entry, 5> profiles = {{
    {&suborno::tsf::GuidProfileSuborno, suborno::engine::LayoutId::BornoPhonetic, L"Borno Phonetic"},
    {&suborno::tsf::GuidProfileAvroPhonetic, suborno::engine::LayoutId::AvroPhonetic, L"Avro Phonetic"},
    {&suborno::tsf::GuidProfileKhipro, suborno::engine::LayoutId::Khipro, L"Khipro"},
    {&suborno::tsf::GuidProfileNational, suborno::engine::LayoutId::National, L"National (Jatiyo)"},
    {&suborno::tsf::GuidProfileProbhat, suborno::engine::LayoutId::Probhat, L"Probhat"},
}};

bool ParseActivationOptions(
    int argc, wchar_t** argv, DWORD* holdMilliseconds,
    std::wstring* statusFilePath) {
  if (!holdMilliseconds || !statusFilePath || argc < 2) return false;
  *holdMilliseconds = 0;
  statusFilePath->clear();

  for (int index = 2; index < argc;) {
    if (std::wcscmp(argv[index], L"--hold-ms") == 0) {
      if (*holdMilliseconds != 0 || index + 1 >= argc) return false;
      wchar_t* end = nullptr;
      const unsigned long parsed = std::wcstoul(argv[index + 1], &end, 10);
      if (end == argv[index + 1] || *end != L'\0' ||
          parsed < 1000UL || parsed > 300000UL) {
        return false;
      }
      *holdMilliseconds = static_cast<DWORD>(parsed);
      index += 2;
      continue;
    }

    if (std::wcscmp(argv[index], L"--status-file") == 0) {
      if (!statusFilePath->empty() || index + 1 >= argc ||
          argv[index + 1][0] == L'\0') {
        return false;
      }
      *statusFilePath = argv[index + 1];
      index += 2;
      continue;
    }

    return false;
  }
  return true;
}

// Publish a complete activation snapshot independently of redirected stdout.
// The temporary file is closed before the atomic rename, so readers never race
// the long-lived STA helper's stdout handle or observe a partially written file.
bool WriteActivationStatusFile(
    const std::wstring& statusFilePath,
    const std::wstring& contents) {
  if (statusFilePath.empty() ||
      contents.size() > static_cast<size_t>(MAXDWORD / sizeof(wchar_t))) {
    SetLastError(ERROR_INVALID_PARAMETER);
    return false;
  }

  const std::wstring temporaryPath =
      statusFilePath + L".tmp." + std::to_wstring(GetCurrentProcessId());
  HANDLE file = CreateFileW(
      temporaryPath.c_str(), GENERIC_WRITE,
      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
      nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;

  const wchar_t byteOrderMark = static_cast<wchar_t>(0xFEFF);
  const DWORD contentBytes =
      static_cast<DWORD>(contents.size() * sizeof(wchar_t));
  DWORD bytesWritten = 0;
  bool succeeded =
      WriteFile(file, &byteOrderMark, sizeof(byteOrderMark), &bytesWritten, nullptr) &&
      bytesWritten == sizeof(byteOrderMark);
  if (succeeded && contentBytes != 0) {
    succeeded = WriteFile(file, contents.data(), contentBytes, &bytesWritten, nullptr) &&
                bytesWritten == contentBytes;
  }
  if (succeeded) succeeded = FlushFileBuffers(file) != FALSE;

  DWORD error = succeeded ? ERROR_SUCCESS : GetLastError();
  if (!CloseHandle(file) && succeeded) {
    succeeded = false;
    error = GetLastError();
  }
  if (!succeeded) {
    DeleteFileW(temporaryPath.c_str());
    SetLastError(error != ERROR_SUCCESS ? error : ERROR_WRITE_FAULT);
    return false;
  }

  if (!MoveFileExW(temporaryPath.c_str(), statusFilePath.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    error = GetLastError();
    DeleteFileW(temporaryPath.c_str());
    SetLastError(error);
    return false;
  }
  return true;
}

void PumpStaMessagesFor(DWORD durationMilliseconds) noexcept {
  const ULONGLONG deadline = GetTickCount64() + durationMilliseconds;
  bool keepRunning = true;
  while (keepRunning) {
    const ULONGLONG now = GetTickCount64();
    if (now >= deadline) break;
    const ULONGLONG remaining = deadline - now;
    const DWORD waitMilliseconds =
        static_cast<DWORD>(remaining > 250ULL ? 250ULL : remaining);

    MsgWaitForMultipleObjectsEx(0, nullptr, waitMilliseconds, QS_ALLINPUT,
                                MWMO_INPUTAVAILABLE);
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
      if (message.message == WM_QUIT) {
        keepRunning = false;
        break;
      }
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
  }
}

bool WaitForExpectedProfile(
    ITfInputProcessorProfileMgr* manager,
    const TF_INPUTPROCESSORPROFILE& expected,
    DWORD timeoutMilliseconds = 5000) noexcept {
  if (!manager) return false;
  const ULONGLONG deadline = GetTickCount64() + timeoutMilliseconds;
  do {
    TF_INPUTPROCESSORPROFILE active{};
    const HRESULT hr =
        manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &active);
    if (hr == S_OK) {
      const bool identityMatches =
          active.dwProfileType == expected.dwProfileType &&
          active.langid == expected.langid &&
          IsEqualCLSID(active.clsid, expected.clsid) &&
          IsEqualGUID(active.guidProfile, expected.guidProfile);
      const bool keyboardLayoutMatches =
          expected.dwProfileType != TF_PROFILETYPE_KEYBOARDLAYOUT ||
          active.hkl == expected.hkl;
      if (identityMatches && keyboardLayoutMatches) return true;
    }
    Sleep(10);
  } while (GetTickCount64() < deadline);
  return false;
}

bool WaitForExpectedProfileFresh(
    const TF_INPUTPROCESSORPROFILE& expected,
    DWORD timeoutMilliseconds = 5000) noexcept {
  const ULONGLONG deadline = GetTickCount64() + timeoutMilliseconds;
  ULONGLONG firstMatchAt = 0;
  unsigned consecutiveMatches = 0;
  do {
    ITfInputProcessorProfileMgr* manager = nullptr;
    const HRESULT createResult = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&manager));
    TF_INPUTPROCESSORPROFILE active{};
    const HRESULT queryResult =
        SUCCEEDED(createResult) && manager
            ? manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &active)
            : createResult;
    if (manager) manager->Release();

    const ULONGLONG now = GetTickCount64();
    const bool identityMatches =
        queryResult == S_OK &&
        active.dwProfileType == expected.dwProfileType &&
        active.langid == expected.langid &&
        IsEqualCLSID(active.clsid, expected.clsid) &&
        IsEqualGUID(active.guidProfile, expected.guidProfile);
    const bool keyboardLayoutMatches =
        expected.dwProfileType != TF_PROFILETYPE_KEYBOARDLAYOUT ||
        active.hkl == expected.hkl;
    if (identityMatches && keyboardLayoutMatches) {
      if (consecutiveMatches == 0) firstMatchAt = now;
      ++consecutiveMatches;
      if (consecutiveMatches >= 5 && now - firstMatchAt >= 300ULL) {
        return true;
      }
    } else {
      consecutiveMatches = 0;
      firstMatchAt = 0;
    }

    if (now >= deadline) break;
    MsgWaitForMultipleObjectsEx(0, nullptr, 50, QS_ALLINPUT,
                                MWMO_INPUTAVAILABLE);
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
      if (message.message == WM_QUIT) {
        PostQuitMessage(static_cast<int>(message.wParam));
        return false;
      }
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
  } while (GetTickCount64() <= deadline);
  return false;
}

HRESULT QueryActiveSubornoProfileFresh(LANGID* languageId, GUID* profileGuid) noexcept {
  if (!languageId || !profileGuid) return E_POINTER;
  *languageId = 0;
  *profileGuid = GUID_NULL;
  ITfInputProcessorProfiles* profileApi = nullptr;
  const HRESULT createResult = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profileApi));
  if (FAILED(createResult) || !profileApi) {
    if (profileApi) profileApi->Release();
    return FAILED(createResult) ? createResult : E_UNEXPECTED;
  }
  const HRESULT result = profileApi->GetActiveLanguageProfile(
      suborno::tsf::SubornoTSFCLSID, languageId, profileGuid);
  profileApi->Release();
  return result;
}

bool WaitForExpectedSubornoProfileFresh(
    LANGID expectedLanguage, REFGUID expectedProfile,
    DWORD timeoutMilliseconds = 5000) noexcept {
  const ULONGLONG deadline = GetTickCount64() + timeoutMilliseconds;
  ULONGLONG firstMatchAt = 0;
  unsigned consecutiveMatches = 0;
  do {
    LANGID activeLanguage = 0;
    GUID activeProfile = GUID_NULL;
    const HRESULT queryResult =
        QueryActiveSubornoProfileFresh(&activeLanguage, &activeProfile);
    const ULONGLONG now = GetTickCount64();
    if (queryResult == S_OK && activeLanguage == expectedLanguage &&
        IsEqualGUID(activeProfile, expectedProfile)) {
      if (consecutiveMatches == 0) firstMatchAt = now;
      ++consecutiveMatches;
      if (consecutiveMatches >= 5 && now - firstMatchAt >= 300ULL) return true;
    } else {
      consecutiveMatches = 0;
      firstMatchAt = 0;
    }
    if (now >= deadline) break;
    MsgWaitForMultipleObjectsEx(0, nullptr, 50, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
      if (message.message == WM_QUIT) {
        PostQuitMessage(static_cast<int>(message.wParam));
        return false;
      }
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
  } while (GetTickCount64() <= deadline);
  return false;
}

void PrintInputProfile(const wchar_t* label,
                       const suborno::tsf::ActiveInputProfile& snapshot) noexcept {
  const auto& profile = snapshot.profile;
  wchar_t clsid[64]{};
  wchar_t guid[64]{};
  StringFromGUID2(profile.clsid, clsid, ARRAYSIZE(clsid));
  StringFromGUID2(profile.guidProfile, guid, ARRAYSIZE(guid));
  std::wcerr << label
             << L" valid=" << snapshot.valid
             << L" type=" << profile.dwProfileType
             << L" lang=0x" << std::hex << profile.langid
             << L" hkl=0x" << reinterpret_cast<ULONG_PTR>(profile.hkl)
             << L" substitute=0x" << reinterpret_cast<ULONG_PTR>(profile.hklSubstitute)
             << L" clsid=" << clsid
             << L" guid=" << guid
             << L" flags=0x" << profile.dwFlags << L"\n";
}

// Establish the Bengali (Bangladesh) TSF current-language context on this
// helper's STA thread. The helper creates no application window/document
// context; the foreground editor remains the only text-store with keyboard
// focus. Its thread manager must be active for ChangeCurrentLanguage to work.
class BengaliTestLanguageContext final {
 public:
  BengaliTestLanguageContext() = default;
  BengaliTestLanguageContext(const BengaliTestLanguageContext&) = delete;
  BengaliTestLanguageContext& operator=(const BengaliTestLanguageContext&) = delete;
  ~BengaliTestLanguageContext() { Cleanup(); }

  HRESULT Prepare() noexcept {
    const int count = GetKeyboardLayoutList(0, nullptr);
    if (count <= 0) {
      const DWORD error = GetLastError();
      return HRESULT_FROM_WIN32(error != ERROR_SUCCESS ? error : ERROR_NOT_SUPPORTED);
    }

    std::vector<HKL> layouts(static_cast<size_t>(count));
    const int fetched = GetKeyboardLayoutList(count, layouts.data());
    if (fetched <= 0) {
      const DWORD error = GetLastError();
      return HRESULT_FROM_WIN32(error != ERROR_SUCCESS ? error : ERROR_NOT_SUPPORTED);
    }
    layouts.resize(static_cast<size_t>(fetched));

    const auto findBangla = [&]() noexcept -> HKL {
      for (const HKL layout : layouts) {
        if (LOWORD(reinterpret_cast<ULONG_PTR>(layout)) == TEXTSERVICE_LANGID) {
          return layout;
        }
      }
      return nullptr;
    };

    HKL banglaLayout = findBangla();
    if (!banglaLayout) {
      (void)LoadKeyboardLayoutW(L"00000445", KLF_NOTELLSHELL);
      const int refreshedCount = GetKeyboardLayoutList(0, nullptr);
      if (refreshedCount > 0) {
        layouts.resize(static_cast<size_t>(refreshedCount));
        const int refreshedFetched =
            GetKeyboardLayoutList(refreshedCount, layouts.data());
        if (refreshedFetched > 0) {
          layouts.resize(static_cast<size_t>(refreshedFetched));
          banglaLayout = findBangla();
        }
      }
    }
    if (!banglaLayout) return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);

    previousKeyboard_ =
        ActivateKeyboardLayout(banglaLayout, KLF_SETFORPROCESS);
    if (!previousKeyboard_) {
      const DWORD error = GetLastError();
      return HRESULT_FROM_WIN32(error != ERROR_SUCCESS ? error : ERROR_NOT_SUPPORTED);
    }

    // TSF current-language selection requires an activated thread manager.
    // An HKL switch alone does not guarantee GetCurrentLanguage() reports 0x0845.
    // This fixture has no target text window, so the TSF client has no focused
    // document context; the real editor remains the foreground typing client.
    HRESULT hr = CoCreateInstance(
        CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfThreadMgr, reinterpret_cast<void**>(&threadManager_));
    if (FAILED(hr) || !threadManager_) {
      return FAILED(hr) ? hr : E_UNEXPECTED;
    }
    hr = threadManager_->Activate(&clientId_);
    if (FAILED(hr)) return hr;

    // Match the proven Rich Edit smoke-test sequence: activate the already
    // loaded Bengali HKL for this helper's thread, activate TSF, then use
    // ChangeCurrentLanguage to establish the Bengali TSF language identity.
    // Do not activate a keyboard-layout profile through ProfileMgr here:
    // that would select the native Bangla keyboard profile instead of keeping
    // the built-in US keyboard as Suborno's registered substitute.
    // This STA has no document window or focused text-store context.
    ITfInputProcessorProfiles* languageProfiles = nullptr;
    hr = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfiles,
        reinterpret_cast<void**>(&languageProfiles));
    if (FAILED(hr) || !languageProfiles) {
      if (languageProfiles) languageProfiles->Release();
      return FAILED(hr) ? hr : E_UNEXPECTED;
    }

    hr = languageProfiles->ChangeCurrentLanguage(TEXTSERVICE_LANGID);
    LANGID currentLanguage = 0;
    if (SUCCEEDED(hr)) {
      const ULONGLONG deadline = GetTickCount64() + 3000ULL;
      do {
        hr = languageProfiles->GetCurrentLanguage(&currentLanguage);
        if (hr == S_OK && currentLanguage == TEXTSERVICE_LANGID) break;
        MsgWaitForMultipleObjectsEx(0, nullptr, 50, QS_ALLINPUT,
                                    MWMO_INPUTAVAILABLE);
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
          if (message.message == WM_QUIT) {
            PostQuitMessage(static_cast<int>(message.wParam));
            hr = HRESULT_FROM_WIN32(ERROR_CANCELLED);
            break;
          }
          TranslateMessage(&message);
          DispatchMessageW(&message);
        }
        if (FAILED(hr)) break;
      } while (GetTickCount64() < deadline);
      if (SUCCEEDED(hr) && currentLanguage != TEXTSERVICE_LANGID) {
        hr = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
      }
    }
    languageProfiles->Release();
    if (hr == S_OK && currentLanguage == TEXTSERVICE_LANGID) {
      std::wcout << L"[DIAG] Activated TSF language context: LANGID=0x"
                 << std::hex << currentLanguage << L"; thread HKL=0x"
                 << reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(0)) << std::endl;
    } else {
      std::wcerr << L"[FAIL] TSF current-language preparation did not reach 0x0845; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr)
                 << L"; LANGID=0x" << currentLanguage
                 << L"; thread HKL=0x"
                 << reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(0)) << std::endl;
    }
    return hr;
  }

  void Cleanup() noexcept {
    if (threadManager_) {
      (void)threadManager_->Deactivate();
      threadManager_->Release();
      threadManager_ = nullptr;
    }
    if (previousKeyboard_) {
      (void)ActivateKeyboardLayout(previousKeyboard_, KLF_SETFORPROCESS);
      previousKeyboard_ = nullptr;
    }
    clientId_ = TF_CLIENTID_NULL;
  }

 private:
  ITfThreadMgr* threadManager_ = nullptr;
  TfClientId clientId_ = TF_CLIENTID_NULL;
  HKL previousKeyboard_ = nullptr;
};

}  // namespace

int wmain(int argc, wchar_t** argv) {
  const bool verifyRestoreActiveProfile =
      argc == 2 && std::wcscmp(argv[1], L"--verify-restore-active") == 0;
  const bool verifyFailedActivationRecovery =
      argc == 2 && std::wcscmp(argv[1], L"--verify-failed-activation-recovery") == 0;
  const bool verifyRegistration =
      argc == 2 && std::wcscmp(argv[1], L"--verify-registration") == 0;
  const bool verifyCurrentLanguageActivation =
      argc == 2 && std::wcscmp(argv[1], L"--verify-current-language-activation") == 0;
  const bool queryActiveSubornoProfile =
      argc == 2 && std::wcscmp(argv[1], L"--query-active-suborno-profile") == 0;
  const bool queryActiveKeyboardProfile =
      argc == 2 && std::wcscmp(argv[1], L"--query-active-keyboard-profile") == 0;
  const bool setCurrentLanguage =
      argc == 3 && std::wcscmp(argv[1], L"--set-current-language") == 0;
  LANGID requestedLanguage = 0;
  bool validRequestedLanguage = !setCurrentLanguage;
  if (setCurrentLanguage) {
    wchar_t* end = nullptr;
    const unsigned long parsed = std::wcstoul(argv[2], &end, 0);
    validRequestedLanguage =
        end != argv[2] && *end == L'\0' && parsed <= 0xFFFFUL;
    if (validRequestedLanguage) {
      requestedLanguage = static_cast<LANGID>(parsed);
    }
  }

  DWORD holdMilliseconds = 0;
  std::wstring activationStatusFilePath;
  if (!verifyRestoreActiveProfile && !verifyFailedActivationRecovery &&
      !verifyRegistration && !verifyCurrentLanguageActivation &&
      !queryActiveSubornoProfile && !queryActiveKeyboardProfile &&
      !setCurrentLanguage &&
      !ParseActivationOptions(argc, argv, &holdMilliseconds,
                              &activationStatusFilePath)) {
    std::wcerr << L"Usage: SubornoTsfProfileActivate.exe {PROFILE-GUID} [--hold-ms 1000..300000]\\n"
               << L"       SubornoTsfProfileActivate.exe --verify-restore-active\\n"
               << L"       SubornoTsfProfileActivate.exe --verify-failed-activation-recovery\\n"
               << L"       SubornoTsfProfileActivate.exe --verify-registration\\n"
               << L"       SubornoTsfProfileActivate.exe --verify-current-language-activation\\n"
               << L"       SubornoTsfProfileActivate.exe --query-active-suborno-profile\\n"
               << L"       SubornoTsfProfileActivate.exe --query-active-keyboard-profile\\n"
               << L"       SubornoTsfProfileActivate.exe --set-current-language 0x0845\\n";
    return 2;
  }

  const HRESULT apartmentResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(apartmentResult)) {
    std::wcerr << L"FAIL: STA COM initialization HRESULT=0x" << std::hex
               << static_cast<unsigned long>(apartmentResult) << L"\n";
    return 1;
  }

  if (queryActiveSubornoProfile) {
    LANGID activeLanguage = 0;
    GUID activeProfile = GUID_NULL;
    const HRESULT queryResult =
        QueryActiveSubornoProfileFresh(&activeLanguage, &activeProfile);
    if (queryResult == S_FALSE) {
      std::wcout << L"ACTIVE_PROFILE=NONE\n";
      CoUninitialize();
      return 0;
    }
    if (FAILED(queryResult)) {
      std::wcerr << L"FAIL: GetActiveLanguageProfile query failed; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(queryResult) << L"\n";
      CoUninitialize();
      return 1;
    }
    wchar_t profileText[64]{};
    if (!StringFromGUID2(activeProfile, profileText, ARRAYSIZE(profileText))) {
      std::wcerr << L"FAIL: could not format the active Suborno profile GUID.\n";
      CoUninitialize();
      return 1;
    }
    std::wcout << L"ACTIVE_PROFILE_LANGID=0x" << std::hex << activeLanguage
               << L"\nACTIVE_PROFILE_GUID=" << profileText << L"\n";
    CoUninitialize();
    return 0;
  }

  if (queryActiveKeyboardProfile) {
    ITfInputProcessorProfileMgr* profileManager = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfileMgr,
        reinterpret_cast<void**>(&profileManager));
    if (FAILED(hr) || !profileManager) {
      std::wcerr << L"FAIL: could not create the read-only TSF profile observer; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      if (profileManager) profileManager->Release();
      CoUninitialize();
      return 1;
    }

    TF_INPUTPROCESSORPROFILE active{};
    hr = profileManager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &active);
    profileManager->Release();
    if (hr == S_FALSE) {
      std::wcout << L"ACTIVE_KEYBOARD_PROFILE=NONE\n";
      CoUninitialize();
      return 0;
    }
    if (FAILED(hr)) {
      std::wcerr << L"FAIL: GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD) failed; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      CoUninitialize();
      return 1;
    }

    wchar_t clsidText[64]{};
    wchar_t guidText[64]{};
    StringFromGUID2(active.clsid, clsidText, ARRAYSIZE(clsidText));
    StringFromGUID2(active.guidProfile, guidText, ARRAYSIZE(guidText));
    DWORD sessionId = 0;
    (void)ProcessIdToSessionId(GetCurrentProcessId(), &sessionId);
    std::wcout << L"OBSERVER_SESSION_ID=" << std::dec << sessionId
               << L"\nACTIVE_KEYBOARD_PROFILE_TYPE=" << active.dwProfileType
               << L"\nACTIVE_KEYBOARD_PROFILE_LANGID=0x" << std::hex
               << active.langid
               << L"\nACTIVE_KEYBOARD_PROFILE_CLSID=" << clsidText
               << L"\nACTIVE_KEYBOARD_PROFILE_GUID=" << guidText
               << L"\nACTIVE_KEYBOARD_PROFILE_FLAGS=0x" << active.dwFlags
               << L"\nACTIVE_KEYBOARD_PROFILE_IS_ACTIVE="
               << ((active.dwFlags & TF_IPP_FLAG_ACTIVE) != 0 ? 1 : 0)
               << L"\nACTIVE_KEYBOARD_PROFILE_IS_ENABLED="
               << ((active.dwFlags & TF_IPP_FLAG_ENABLED) != 0 ? 1 : 0)
               << L"\nACTIVE_KEYBOARD_PROFILE_SUBSTITUTE=0x"
               << reinterpret_cast<ULONG_PTR>(active.hklSubstitute)
               << L"\nACTIVE_KEYBOARD_PROFILE_HKL=0x"
               << reinterpret_cast<ULONG_PTR>(active.hkl) << L"\n";
    CoUninitialize();
    return 0;
  }

  if (setCurrentLanguage) {
    if (!validRequestedLanguage || requestedLanguage != TEXTSERVICE_LANGID) {
      std::wcerr << L"FAIL: this BornoTSF fixture supports only Bangla (Bangladesh) LANGID 0x0845.\\n";
      CoUninitialize();
      return 2;
    }

    // The WinUserLanguageList maps bn-BD to input locale 0845:00000445.
    // The keyboard KLID (00000445) is not itself the LANGID (0x0845).
    // Enumerate the actual HKLs associated with this desktop and select the
    // one whose low-word language identity is Bengali (Bangladesh).
    const int initialLayoutCount = GetKeyboardLayoutList(0, nullptr);
    if (initialLayoutCount <= 0) {
      std::wcerr << L"FAIL: GetKeyboardLayoutList returned no keyboard layouts; Win32="
                 << std::dec << GetLastError() << L"\\n";
      CoUninitialize();
      return 1;
    }
    std::vector<HKL> keyboardLayouts(static_cast<size_t>(initialLayoutCount));
    int layoutCount = GetKeyboardLayoutList(
        initialLayoutCount, keyboardLayouts.data());
    if (layoutCount <= 0) {
      std::wcerr << L"FAIL: could not enumerate current desktop keyboard layouts; Win32="
                 << std::dec << GetLastError() << L"\\n";
      CoUninitialize();
      return 1;
    }
    keyboardLayouts.resize(static_cast<size_t>(layoutCount));

    const auto findBanglaLayout = [&]() -> HKL {
      for (const HKL layout : keyboardLayouts) {
        if (LOWORD(reinterpret_cast<ULONG_PTR>(layout)) == requestedLanguage) {
          return layout;
        }
      }
      return nullptr;
    };

    HKL banglaKeyboard = findBanglaLayout();
    if (!banglaKeyboard) {
      // Ensure the built-in Bangla keyboard KLID is loaded, then enumerate
      // again. LoadKeyboardLayout alone may return a 0x0445 (bn-IN) HKL;
      // only a 0x0845 HKL is valid for the bn-BD language profile.
      (void)LoadKeyboardLayoutW(L"00000445", KLF_NOTELLSHELL);
      const int refreshedCount = GetKeyboardLayoutList(0, nullptr);
      if (refreshedCount > 0) {
        keyboardLayouts.resize(static_cast<size_t>(refreshedCount));
        layoutCount = GetKeyboardLayoutList(
            refreshedCount, keyboardLayouts.data());
        if (layoutCount > 0) {
          keyboardLayouts.resize(static_cast<size_t>(layoutCount));
          banglaKeyboard = findBanglaLayout();
        }
      }
    }

    if (!banglaKeyboard) {
      std::wcerr << L"FAIL: the current Windows desktop has no HKL whose LANGID is 0x0845. Available HKLs:";
      for (const HKL layout : keyboardLayouts) {
        std::wcerr << L" 0x" << std::hex
                   << reinterpret_cast<ULONG_PTR>(layout);
      }
      std::wcerr << L"\\n";
      CoUninitialize();
      return 1;
    }

    // Activate the already-installed bn-BD locale before creating the TSF
    // thread manager. A TSF thread manager initialized under en-US can retain
    // that language context even after the process HKL is changed.
    const HKL previousKeyboard =
        ActivateKeyboardLayout(banglaKeyboard, KLF_SETFORPROCESS);
    if (!previousKeyboard) {
      const DWORD error = GetLastError();
      std::wcerr << L"FAIL: ActivateKeyboardLayout could not select the bn-BD HKL; Win32="
                 << std::dec << error << L"\\n";
      CoUninitialize();
      return 1;
    }

    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }

    const HKL currentKeyboard = GetKeyboardLayout(0);
    if (LOWORD(reinterpret_cast<ULONG_PTR>(currentKeyboard)) != requestedLanguage) {
      std::wcerr << L"FAIL: Win32 did not switch the process input locale to LANGID 0x"
                 << std::hex << requestedLanguage
                 << L"; current HKL=0x"
                 << reinterpret_cast<ULONG_PTR>(currentKeyboard) << L"\\n";
      CoUninitialize();
      return 1;
    }

    ITfThreadMgr* threadManager = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfThreadMgr, reinterpret_cast<void**>(&threadManager));
    if (FAILED(hr) || !threadManager) {
      std::wcerr << L"FAIL: could not create ITfThreadMgr; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\\n";
      if (threadManager) threadManager->Release();
      CoUninitialize();
      return 1;
    }

    TfClientId clientId = TF_CLIENTID_NULL;
    hr = threadManager->Activate(&clientId);
    if (FAILED(hr)) {
      std::wcerr << L"FAIL: ITfThreadMgr::Activate failed; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\\n";
      threadManager->Release();
      CoUninitialize();
      return 1;
    }

    ITfInputProcessorProfileMgr* profileManager = nullptr;
    hr = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfileMgr,
        reinterpret_cast<void**>(&profileManager));
    if (FAILED(hr) || !profileManager) {
      std::wcerr << L"FAIL: could not create ITfInputProcessorProfileMgr; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\\n";
      if (profileManager) profileManager->Release();
      (void)threadManager->Deactivate();
      threadManager->Release();
      CoUninitialize();
      return 1;
    }

    // Now ask TSF itself to adopt the Bengali keyboard-layout profile.
    // The preceding Win32 call ensures the HKL passed here really carries
    // LANGID 0x0845 (rather than the 0x0445 India layout identity).
    const HRESULT keyboardProfileResult = profileManager->ActivateProfile(
        TF_PROFILETYPE_KEYBOARDLAYOUT, requestedLanguage,
        CLSID_NULL, GUID_NULL, banglaKeyboard,
        TF_IPPMF_FORSESSION | TF_IPPMF_ENABLEPROFILE);

    ITfInputProcessorProfiles* languageProfiles = nullptr;
    HRESULT languageQuery = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfiles,
        reinterpret_cast<void**>(&languageProfiles));
    LANGID actualLanguage = 0;
    if (SUCCEEDED(languageQuery) && languageProfiles) {
      languageQuery = languageProfiles->GetCurrentLanguage(&actualLanguage);
      if (languageQuery == S_OK && actualLanguage != requestedLanguage) {
        // ChangeCurrentLanguage is only a fallback. The Win32 input locale was
        // selected before TSF initialization, so a newly-created thread manager
        // should already report LANGID 0x0845.
        const HRESULT changeResult =
            languageProfiles->ChangeCurrentLanguage(requestedLanguage);
        if (FAILED(changeResult)) {
          languageQuery = changeResult;
        } else {
          const ULONGLONG deadline = GetTickCount64() + 3000ULL;
          do {
            languageQuery = languageProfiles->GetCurrentLanguage(&actualLanguage);
            if (languageQuery == S_OK && actualLanguage == requestedLanguage) break;
            MsgWaitForMultipleObjectsEx(0, nullptr, 50, QS_ALLINPUT,
                                        MWMO_INPUTAVAILABLE);
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
              TranslateMessage(&message);
              DispatchMessageW(&message);
            }
          } while (GetTickCount64() < deadline);
        }
      }
    } else if (SUCCEEDED(languageQuery)) {
      languageQuery = E_UNEXPECTED;
    }

    if (languageQuery == S_OK && actualLanguage == requestedLanguage) {
      // Activate the real Suborno TSF profile only after Windows and TSF
      // agree that Bengali (Bangladesh) is the current input language.
      hr = profileManager->ActivateProfile(
          TF_PROFILETYPE_INPUTPROCESSOR, requestedLanguage,
          suborno::tsf::SubornoTSFCLSID,
          suborno::tsf::GuidProfileSuborno, nullptr,
          TF_IPPMF_FORSESSION | TF_IPPMF_ENABLEPROFILE);
    } else {
      hr = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    }

    bool activeProfileStable =
        hr == S_OK && WaitForExpectedSubornoProfileFresh(
                          requestedLanguage, suborno::tsf::GuidProfileSuborno);
    HRESULT legacyActivation = E_NOTIMPL;
    if (hr == S_OK && !activeProfileStable && languageProfiles) {
      // Compatibility fallback: this API predates ProfileMgr and explicitly
      // selects the active text service for the current language. It is valid
      // here only because GetCurrentLanguage verified LANGID 0x0845 above.
      legacyActivation = languageProfiles->ActivateLanguageProfile(
          suborno::tsf::SubornoTSFCLSID, requestedLanguage,
          suborno::tsf::GuidProfileSuborno);
      if (legacyActivation == S_OK) {
        activeProfileStable =
            WaitForExpectedSubornoProfileFresh(
                requestedLanguage, suborno::tsf::GuidProfileSuborno);
      }
    }

    LANGID activeProfileLanguage = 0;
    GUID activeProfileGuid = GUID_NULL;
    const HRESULT activeQuery = QueryActiveSubornoProfileFresh(
        &activeProfileLanguage, &activeProfileGuid);
    if (languageProfiles) languageProfiles->Release();

    profileManager->Release();
    (void)threadManager->Deactivate();
    threadManager->Release();

    const bool activeSubornoProfile =
        activeQuery == S_OK &&
        activeProfileLanguage == TEXTSERVICE_LANGID &&
        IsEqualGUID(activeProfileGuid, suborno::tsf::GuidProfileSuborno);
    if (hr != S_OK || !activeProfileStable || !activeSubornoProfile ||
        languageQuery != S_OK || actualLanguage != requestedLanguage) {
      wchar_t activeProfileGuidText[64]{};
      StringFromGUID2(activeProfileGuid, activeProfileGuidText,
                      ARRAYSIZE(activeProfileGuidText));
      std::wcerr << L"FAIL: TSF could not activate Suborno under Bangla (Bangladesh); "
                 << L"activation HRESULT=0x" << std::hex
                 << static_cast<unsigned long>(hr)
                 << L"; active-profile HRESULT=0x"
                 << static_cast<unsigned long>(activeQuery)
                 << L"; language-query HRESULT=0x"
                 << static_cast<unsigned long>(languageQuery)
                 << L"; actual LANGID=0x" << actualLanguage
                 << L"; expected LANGID=0x" << requestedLanguage
                 << L"; active Suborno profile LANGID=0x" << activeProfileLanguage
                 << L"; active Suborno profile GUID=" << activeProfileGuidText
                 << L"; requested bn-BD HKL=0x"
                 << reinterpret_cast<ULONG_PTR>(banglaKeyboard)
                 << L"; current HKL=0x"
                 << reinterpret_cast<ULONG_PTR>(currentKeyboard)
                 << L"; keyboard-profile activation HRESULT=0x"
                 << static_cast<unsigned long>(keyboardProfileResult)
                 << L"; ActivateLanguageProfile fallback HRESULT=0x"
                 << static_cast<unsigned long>(legacyActivation) << L"\\n";
      CoUninitialize();
      return 1;
    }

    std::wcout << L"[PASS] Suborno TSF profile is active under Bangla (Bangladesh) LANGID 0x0845. "
               << L"Windows input locale 0845:00000445 is separate from Suborno's "
               << L"built-in US substitute keyboard 00000409; no language-pack capability was installed.\\n";
    CoUninitialize();
    return 0;
  }

  if (verifyRegistration) {
    HKL expectedSubstitute =
        LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
    if (!expectedSubstitute) {
      const DWORD error = GetLastError();
      std::wcerr << L"FAIL: built-in English (US) substitute keyboard could not be loaded; error="
                 << std::dec << error << L"\n";
      CoUninitialize();
      return 1;
    }

    ITfInputProcessorProfileSubstituteLayout* substituteLayoutManager = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfileSubstituteLayout,
        reinterpret_cast<void**>(&substituteLayoutManager));
    if (FAILED(hr) || !substituteLayoutManager) {
      std::wcerr << L"FAIL: could not create the TSF substitute-layout manager; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      if (substituteLayoutManager) substituteLayoutManager->Release();
      CoUninitialize();
      return 1;
    }

    bool passed = true;
    for (const Entry& entry : profiles) {
      HKL registeredSubstitute = nullptr;
      hr = substituteLayoutManager->GetSubstituteKeyboardLayout(
          suborno::tsf::SubornoTSFCLSID, TEXTSERVICE_LANGID, *entry.guid,
          &registeredSubstitute);
      if (hr != S_OK || registeredSubstitute != expectedSubstitute) {
        std::wcerr << L"[FAIL] " << entry.name
                   << L": substitute-layout query HRESULT=0x" << std::hex
                   << static_cast<unsigned long>(hr)
                   << L"; returned HKL=0x"
                   << reinterpret_cast<ULONG_PTR>(registeredSubstitute)
                   << L"; expected built-in US HKL=0x"
                   << reinterpret_cast<ULONG_PTR>(expectedSubstitute) << L"\n";
        passed = false;
      } else {
        std::wcout << L"[PASS] " << entry.name
                   << L": LANGID=0x" << std::hex << TEXTSERVICE_LANGID
                   << L"; built-in US substitute HKL=0x"
                   << reinterpret_cast<ULONG_PTR>(registeredSubstitute) << L"\n";
      }
    }
    ITfInputProcessorProfiles* enabledProfiles = nullptr;
    hr = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfiles,
        reinterpret_cast<void**>(&enabledProfiles));
    if (FAILED(hr) || !enabledProfiles) {
      std::wcerr << L"FAIL: could not verify absence of obsolete en-US language-profile aliases; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\\n";
      if (enabledProfiles) enabledProfiles->Release();
      substituteLayoutManager->Release();
      CoUninitialize();
      return 1;
    }

    // Use the modern ProfileMgr enumerator for registered profiles. Microsoft
    // recommends ITfInputProcessorProfileMgr over the legacy
    // ITfInputProcessorProfiles::EnumLanguageProfiles on Windows Vista+.
    // Each sample uses fresh COM objects and we require two consecutive full
    // snapshots so transient TSF cache propagation cannot create a false fail.
    struct RegistrationObservation {
      bool enumerated = false;
      bool enabled = false;
      BOOL enabledValue = FALSE;
      HRESULT enabledResult = E_FAIL;
      TF_INPUTPROCESSORPROFILE profile{};
    };
    std::array<RegistrationObservation, profiles.size()> lastObservations{};
    const auto observeRegistration = [&]() noexcept -> HRESULT {
      lastObservations = {};

      ITfInputProcessorProfiles* languageProfiles = nullptr;
      HRESULT observationResult = CoCreateInstance(
          CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
          IID_ITfInputProcessorProfiles,
          reinterpret_cast<void**>(&languageProfiles));
      if (FAILED(observationResult) || !languageProfiles) {
        if (languageProfiles) languageProfiles->Release();
        return FAILED(observationResult) ? observationResult : E_UNEXPECTED;
      }

      ITfInputProcessorProfileMgr* freshManager = nullptr;
      observationResult = CoCreateInstance(
          CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
          IID_ITfInputProcessorProfileMgr,
          reinterpret_cast<void**>(&freshManager));
      if (FAILED(observationResult) || !freshManager) {
        if (freshManager) freshManager->Release();
        languageProfiles->Release();
        return FAILED(observationResult) ? observationResult : E_UNEXPECTED;
      }

      IEnumTfInputProcessorProfiles* profileEnumerator = nullptr;
      observationResult =
          freshManager->EnumProfiles(TEXTSERVICE_LANGID, &profileEnumerator);
      if (FAILED(observationResult) || !profileEnumerator) {
        if (profileEnumerator) profileEnumerator->Release();
        freshManager->Release();
        languageProfiles->Release();
        return FAILED(observationResult) ? observationResult : E_UNEXPECTED;
      }

      while (true) {
        TF_INPUTPROCESSORPROFILE profile{};
        ULONG fetched = 0;
        const HRESULT nextResult =
            profileEnumerator->Next(1, &profile, &fetched);
        if (nextResult == S_FALSE) break;
        if (FAILED(nextResult) || fetched != 1) {
          observationResult = FAILED(nextResult) ? nextResult : E_UNEXPECTED;
          break;
        }
        if (profile.dwProfileType != TF_PROFILETYPE_INPUTPROCESSOR ||
            profile.langid != TEXTSERVICE_LANGID ||
            !IsEqualCLSID(profile.clsid, suborno::tsf::SubornoTSFCLSID)) {
          continue;
        }
        for (size_t index = 0; index < profiles.size(); ++index) {
          if (IsEqualGUID(profile.guidProfile, *profiles[index].guid)) {
            lastObservations[index].enumerated = true;
            lastObservations[index].profile = profile;
          }
        }
      }
      profileEnumerator->Release();

      bool complete = SUCCEEDED(observationResult);
      for (size_t index = 0; index < profiles.size(); ++index) {
        RegistrationObservation& item = lastObservations[index];
        item.enabledResult = languageProfiles->IsEnabledLanguageProfile(
            suborno::tsf::SubornoTSFCLSID, TEXTSERVICE_LANGID,
            *profiles[index].guid, &item.enabledValue);
        item.enabled = item.enabledResult == S_OK &&
                       item.enabledValue != FALSE;

        const bool exactProfile =
            item.enumerated &&
            item.profile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
            item.profile.langid == TEXTSERVICE_LANGID &&
            IsEqualCLSID(item.profile.clsid, suborno::tsf::SubornoTSFCLSID) &&
            IsEqualGUID(item.profile.guidProfile, *profiles[index].guid);
        const bool enabledConsistently =
            item.enabled && item.enumerated &&
            (item.profile.dwFlags & TF_IPP_FLAG_ENABLED) != 0;
        if (!exactProfile || !enabledConsistently) complete = false;
      }

      freshManager->Release();
      languageProfiles->Release();
      return complete ? S_OK
                      : (FAILED(observationResult)
                             ? observationResult
                             : HRESULT_FROM_WIN32(ERROR_NOT_READY));
    };

    constexpr DWORD kRegistrationConvergenceTimeoutMs = 120000;
    const ULONGLONG registrationDeadline =
        GetTickCount64() + kRegistrationConvergenceTimeoutMs;
    unsigned consecutiveCompleteSnapshots = 0;
    unsigned observationCount = 0;
    ULONGLONG lastProgressAt = 0;
    HRESULT lastObservationResult = E_PENDING;
    do {
      lastObservationResult = observeRegistration();
      ++observationCount;
      if (lastObservationResult == S_OK) {
        ++consecutiveCompleteSnapshots;
        if (consecutiveCompleteSnapshots >= 2) break;
      } else {
        consecutiveCompleteSnapshots = 0;
      }

      const ULONGLONG now = GetTickCount64();
      if (lastProgressAt == 0 || now - lastProgressAt >= 10000ULL) {
        std::wcout << L"[INFO] ProfileMgr::EnumProfiles sample "
                   << std::dec << observationCount
                   << L"; HRESULT=0x" << std::hex
                   << static_cast<unsigned long>(lastObservationResult)
                   << L"; consecutive complete snapshots="
                   << std::dec << consecutiveCompleteSnapshots
                   << L"; waiting for fresh TSF profile state.\n";
        lastProgressAt = now;
      }

      if (now >= registrationDeadline) break;
      Sleep(1000);
    } while (GetTickCount64() <= registrationDeadline);

    if (consecutiveCompleteSnapshots < 2) {
      std::wcerr << L"FAIL: modern TSF profile enumeration did not converge to two consecutive exact snapshots within "
                 << std::dec << (kRegistrationConvergenceTimeoutMs / 1000)
                 << L" seconds; last observer HRESULT=0x" << std::hex
                 << static_cast<unsigned long>(lastObservationResult)
                 << L"; samples=" << std::dec << observationCount << L".\n";
      for (size_t index = 0; index < profiles.size(); ++index) {
        const RegistrationObservation& item = lastObservations[index];
        std::wcerr << L"[FAIL] " << profiles[index].name
                   << L": EnumProfiles found=" << (item.enumerated ? 1 : 0)
                   << L"; IsEnabled HRESULT=0x" << std::hex
                   << static_cast<unsigned long>(item.enabledResult)
                   << L"; IsEnabledLanguageProfile=" << std::dec
                   << (item.enabledValue ? 1 : 0)
                   << L"; TF_IPP_FLAG_ENABLED="
                   << ((item.profile.dwFlags & TF_IPP_FLAG_ENABLED) != 0 ? 1 : 0)
                   << L"; LANGID=0x" << std::hex << item.profile.langid
                   << L"; GUID.Data1=0x" << item.profile.guidProfile.Data1
                   << L"; substitute HKL=0x"
                   << reinterpret_cast<ULONG_PTR>(item.profile.hklSubstitute)
                   << L"\n";
      }
      passed = false;
    } else {
      std::wcout << L"[PASS] Five exact Bengali (Bangladesh) TSF profiles are enumerated and enabled by ProfileMgr::EnumProfiles in two consecutive fresh COM observations ("
                 << std::dec << observationCount << L" samples; LANGID=0x0845).\n";
      for (size_t index = 0; index < profiles.size(); ++index) {
        const auto& item = lastObservations[index];
        std::wcout << L"[PASS] " << profiles[index].name
                   << L": registered GUID under 0x0845; enabled=1; flags=0x"
                   << std::hex << item.profile.dwFlags
                   << L"; substitute HKL=0x"
                   << reinterpret_cast<ULONG_PTR>(item.profile.hklSubstitute)
                   << L"\n";
      }
    }

    for (const Entry& entry : profiles) {
      BOOL enabled = TRUE;
      const HRESULT enabledResult = enabledProfiles->IsEnabledLanguageProfile(
          suborno::tsf::SubornoTSFCLSID,
          MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), *entry.guid, &enabled);
      if (enabledResult == S_OK && enabled) {
        std::wcerr << L"[FAIL] " << entry.name
                   << L": obsolete en-US profile alias is still enabled.\\n";
        passed = false;
      } else {
        std::wcout << L"[PASS] " << entry.name
                   << L": no en-US profile alias is enabled.\\n";
      }
    }
    enabledProfiles->Release();
    substituteLayoutManager->Release();

    ITfCategoryMgr* categoryManager = nullptr;
    hr = CoCreateInstance(
        CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfCategoryMgr, reinterpret_cast<void**>(&categoryManager));
    if (FAILED(hr) || !categoryManager) {
      std::wcerr << L"FAIL: could not create the TSF category manager; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\\n";
      if (categoryManager) categoryManager->Release();
      CoUninitialize();
      return 1;
    }

    IEnumGUID* categories = nullptr;
    hr = categoryManager->EnumCategoriesInItem(
        suborno::tsf::SubornoTSFCLSID, &categories);
    if (FAILED(hr) || !categories) {
      std::wcerr << L"FAIL: could not enumerate Suborno TSF categories; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\\n";
      if (categories) categories->Release();
      categoryManager->Release();
      CoUninitialize();
      return 1;
    }

    bool hasSystemTrayCapability = false;
    while (true) {
      GUID category{};
      ULONG fetched = 0;
      hr = categories->Next(1, &category, &fetched);
      if (hr == S_FALSE) break;
      if (FAILED(hr) || fetched != 1) {
        std::wcerr << L"FAIL: TSF category enumeration failed; HRESULT=0x"
                   << std::hex << static_cast<unsigned long>(hr) << L"\\n";
        passed = false;
        break;
      }
      if (IsEqualGUID(category, GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT)) {
        hasSystemTrayCapability = true;
      }
    }
    categories->Release();
    categoryManager->Release();

    if (!hasSystemTrayCapability) {
      std::wcerr << L"[FAIL] BornoTSF System Tray capability is not registered.\\n";
      passed = false;
    } else {
      std::wcout << L"[PASS] BornoTSF System Tray capability is registered.\\n";
    }

    if (passed) {
      std::wcout << L"PASS: five Bengali TSF profiles use LANGID 0x0845 and the built-in US substitute; no 0x0409 aliases; BornoTSF System Tray capability registered.\\n";
    }
    CoUninitialize();
    return passed ? 0 : 1;
  }

  if (verifyCurrentLanguageActivation) {
    suborno::tsf::ActiveInputProfile previousProfile{};
    HRESULT hr = suborno::tsf::CaptureActiveInputProfile(previousProfile);
    if (hr != S_OK || !previousProfile.valid) {
      std::wcerr << L"FAIL: could not capture the active profile before the current-language activation probe; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      CoUninitialize();
      return 1;
    }

    LANGID originalLanguage = 0;
    ITfInputProcessorProfiles* languageProfiles = nullptr;
    hr = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfiles,
        reinterpret_cast<void**>(&languageProfiles));
    if (FAILED(hr) || !languageProfiles) {
      std::wcerr << L"FAIL: could not create ITfInputProcessorProfiles; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      if (languageProfiles) languageProfiles->Release();
      CoUninitialize();
      return 1;
    }

    hr = languageProfiles->GetCurrentLanguage(&originalLanguage);
    if (hr != S_OK) {
      std::wcerr << L"FAIL: could not read the current Windows input language; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      languageProfiles->Release();
      CoUninitialize();
      return 1;
    }
    std::wcout << L"[INFO] Current Windows input language: 0x"
               << std::hex << originalLanguage << L"\n";

    if (originalLanguage != TEXTSERVICE_LANGID) {
      const HRESULT activationResult =
          suborno::tsf::ActivateLayoutProfile(profiles.front().layout);
      suborno::tsf::ActiveInputProfile afterAttempt{};
      const HRESULT afterQuery =
          suborno::tsf::CaptureActiveInputProfile(afterAttempt);
      LANGID languageAfterAttempt = 0;
      const HRESULT languageAfterQuery =
          languageProfiles->GetCurrentLanguage(&languageAfterAttempt);
      const bool unchanged =
          activationResult == HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED) &&
          afterQuery == S_OK && afterAttempt.valid &&
          languageAfterQuery == S_OK &&
          languageAfterAttempt == originalLanguage &&
          previousProfile.profile.dwProfileType == afterAttempt.profile.dwProfileType &&
          previousProfile.profile.langid == afterAttempt.profile.langid &&
          IsEqualCLSID(previousProfile.profile.clsid, afterAttempt.profile.clsid) &&
          IsEqualGUID(previousProfile.profile.guidProfile, afterAttempt.profile.guidProfile) &&
          previousProfile.profile.hkl == afterAttempt.profile.hkl;
      languageProfiles->Release();
      if (!unchanged) {
        std::wcerr << L"FAIL: Suborno must not activate a Bengali 0x0845 profile while another Windows input language is current; result=0x"
                   << std::hex << static_cast<unsigned long>(activationResult)
                   << L"; after-query=0x" << static_cast<unsigned long>(afterQuery)
                   << L"; lang-after=0x" << languageAfterAttempt << L"\n";
        PrintInputProfile(L"Profile before attempt:", previousProfile);
        PrintInputProfile(L"Profile after attempt:", afterAttempt);
        CoUninitialize();
        return 1;
      }
      std::wcout << L"[PASS] Borno contract: activation is not forced from a mismatched Windows input language; no 0x0409 compatibility profile is created.\n";
      CoUninitialize();
      return 0;
    }

    const Entry& probe = profiles.front();
    hr = suborno::tsf::ActivateLayoutProfile(probe.layout);
    suborno::tsf::ActiveInputProfile activatedProfile{};
    const HRESULT activatedQuery =
        suborno::tsf::CaptureActiveInputProfile(activatedProfile);
    const bool activated =
        hr == S_OK && activatedQuery == S_OK && activatedProfile.valid &&
        activatedProfile.profile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
        activatedProfile.profile.langid == TEXTSERVICE_LANGID &&
        IsEqualCLSID(activatedProfile.profile.clsid, suborno::tsf::SubornoTSFCLSID) &&
        IsEqualGUID(activatedProfile.profile.guidProfile, *probe.guid);
    const HRESULT restoreResult =
        suborno::tsf::RestoreActiveInputProfile(previousProfile);
    LANGID restoredLanguage = 0;
    const HRESULT languageQuery =
        languageProfiles->GetCurrentLanguage(&restoredLanguage);
    suborno::tsf::ActiveInputProfile restoredProfile{};
    const HRESULT restoredQuery =
        suborno::tsf::CaptureActiveInputProfile(restoredProfile);
    const bool restored =
        restoreResult == S_OK && languageQuery == S_OK &&
        restoredLanguage == originalLanguage && restoredQuery == S_OK &&
        restoredProfile.valid &&
        previousProfile.profile.dwProfileType == restoredProfile.profile.dwProfileType &&
        previousProfile.profile.langid == restoredProfile.profile.langid &&
        IsEqualCLSID(previousProfile.profile.clsid, restoredProfile.profile.clsid) &&
        IsEqualGUID(previousProfile.profile.guidProfile, restoredProfile.profile.guidProfile) &&
        previousProfile.profile.hkl == restoredProfile.profile.hkl;
    if (!activated || !restored) {
      std::wcerr << L"FAIL: Bengali-language activation or exact profile restore failed; activation HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr)
                 << L"; restored LANGID=0x" << restoredLanguage << L"\n";
      PrintInputProfile(L"Profile after activation:", activatedProfile);
      PrintInputProfile(L"Profile after restore:", restoredProfile);
    } else {
      std::wcout << L"[PASS] Borno profile activates and restores while Windows input LANGID 0x0845 is current.\n";
    }

    languageProfiles->Release();
    CoUninitialize();
    return activated && restored ? 0 : 1;
  }

  if (verifyRestoreActiveProfile) {
    HRESULT hr = S_OK;
    suborno::tsf::ActiveInputProfile before{};
    hr = suborno::tsf::CaptureActiveInputProfile(before);
    if (hr != S_OK || !before.valid) {
      std::wcerr << L"FAIL: could not capture the active Windows input profile; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      return 1;
    }

    BengaliTestLanguageContext languageContext;
    hr = languageContext.Prepare();
    if (hr != S_OK) {
      std::wcerr << L"FAIL: could not keep a Bengali (Bangladesh) TSF context alive for the restore test; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\\n";
      return 1;
    }

    // Force a real profile transition before restore. The previous version of
    // this test restored an already-active snapshot and could pass without
    // exercising TIP -> Windows keyboard-layout recovery at all.
    const bool beforeWasBorno =
        before.profile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
        IsEqualCLSID(before.profile.clsid, suborno::tsf::SubornoTSFCLSID) &&
        IsEqualGUID(before.profile.guidProfile, suborno::tsf::GuidProfileSuborno);
    const auto probeLayout = beforeWasBorno
        ? suborno::engine::LayoutId::AvroPhonetic
        : suborno::engine::LayoutId::BornoPhonetic;
    const GUID& probeGuid = beforeWasBorno
        ? suborno::tsf::GuidProfileAvroPhonetic
        : suborno::tsf::GuidProfileSuborno;

    hr = suborno::tsf::ActivateLayoutProfile(probeLayout);
    if (hr != S_OK) {
      std::wcerr << L"FAIL: could not activate a probe profile before restore; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      PrintInputProfile(L"Active profile before probe activation:", before);

      ITfInputProcessorProfiles* profileState = nullptr;
      const HRESULT profileStateResult = CoCreateInstance(
          CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
          IID_ITfInputProcessorProfiles,
          reinterpret_cast<void**>(&profileState));
      if (SUCCEEDED(profileStateResult) && profileState) {
        BOOL enabled = FALSE;
        const HRESULT enabledResult = profileState->IsEnabledLanguageProfile(
            suborno::tsf::SubornoTSFCLSID, TEXTSERVICE_LANGID,
            probeGuid, &enabled);
        std::wcerr << L"Probe profile enabled-state: HRESULT=0x" << std::hex
                   << static_cast<unsigned long>(enabledResult)
                   << L"; enabled=" << std::dec << (enabled ? 1 : 0) << L"\n";
        profileState->Release();
      } else {
        std::wcerr << L"Probe profile enabled-state query failed: HRESULT=0x"
                   << std::hex << static_cast<unsigned long>(profileStateResult) << L"\n";
      }

      suborno::tsf::ActiveInputProfile afterProbeFailure{};
      const HRESULT afterProbeResult =
          suborno::tsf::CaptureActiveInputProfile(afterProbeFailure);
      std::wcerr << L"Active-profile query after failed probe: HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(afterProbeResult) << L"\n";
      PrintInputProfile(L"Active profile after failed probe:", afterProbeFailure);
      (void)suborno::tsf::RestoreActiveInputProfile(before);
      return 1;
    }

    suborno::tsf::ActiveInputProfile probe{};
    hr = suborno::tsf::CaptureActiveInputProfile(probe);
    if (hr != S_OK || !probe.valid ||
        probe.profile.dwProfileType != TF_PROFILETYPE_INPUTPROCESSOR ||
        !IsEqualCLSID(probe.profile.clsid, suborno::tsf::SubornoTSFCLSID) ||
        !IsEqualGUID(probe.profile.guidProfile, probeGuid)) {
      (void)suborno::tsf::RestoreActiveInputProfile(before);
      std::wcerr << L"FAIL: probe TSF profile did not become active before restore.\n";
      return 1;
    }

    const HRESULT restoreResult = suborno::tsf::RestoreActiveInputProfile(before);
    suborno::tsf::ActiveInputProfile afterRestore{};
    const HRESULT afterRestoreResult =
        suborno::tsf::CaptureActiveInputProfile(afterRestore);
    const bool restoredExactly =
        restoreResult == S_OK && afterRestoreResult == S_OK &&
        afterRestore.valid &&
        before.profile.dwProfileType == afterRestore.profile.dwProfileType &&
        before.profile.langid == afterRestore.profile.langid &&
        IsEqualCLSID(before.profile.clsid, afterRestore.profile.clsid) &&
        IsEqualGUID(before.profile.guidProfile, afterRestore.profile.guidProfile) &&
        before.profile.hkl == afterRestore.profile.hkl;
    if (!restoredExactly) {
      std::wcerr << L"FAIL: exact active Windows input profile was not restored."
                 << L" Restore HRESULT=0x" << std::hex
                 << static_cast<unsigned long>(restoreResult)
                 << L"; verification HRESULT=0x"
                 << static_cast<unsigned long>(afterRestoreResult) << L"\n";
      PrintInputProfile(L"Expected:", before);
      PrintInputProfile(L"Actual:  ", afterRestore);
      return 1;
    }

    ITfInputProcessorProfileMgr* manager = nullptr;
    hr = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&manager));
    if (FAILED(hr) || !manager) {
      std::wcerr << L"FAIL: could not query the restored input profile.\n";
      if (manager) manager->Release();
      return 1;
    }

    TF_INPUTPROCESSORPROFILE after{};
    const HRESULT queryResult =
        manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &after);
    manager->Release();
    const bool sameProfile =
        queryResult == S_OK &&
        before.profile.dwProfileType == after.dwProfileType &&
        before.profile.langid == after.langid &&
        IsEqualCLSID(before.profile.clsid, after.clsid) &&
        IsEqualGUID(before.profile.guidProfile, after.guidProfile) &&
        before.profile.hkl == after.hkl;
    if (!sameProfile) {
      std::wcerr << L"FAIL: exact active Windows input profile was not restored.\n";
      return 1;
    }

    std::wcout << L"[PASS] exact active Windows input profile capture/restore verified.\n";
    languageContext.Cleanup();
    CoUninitialize();
    return 0;
  }

  if (verifyFailedActivationRecovery) {
    HRESULT hr = S_OK;
    // Ensure no inherited test-injection flag can break the initial activation.
    wchar_t inheritedFailureMode[8]{};
    const DWORD inheritedLength = GetEnvironmentVariableW(
        L"SUBORNO_TSF_TEST_FAIL_ACTIVATION",
        inheritedFailureMode, ARRAYSIZE(inheritedFailureMode));
    if (!SetEnvironmentVariableW(L"SUBORNO_TSF_TEST_FAIL_ACTIVATION", nullptr)) {
      std::wcerr << L"FAIL: could not clear inherited TSF failure-injection environment.\n";
      return 1;
    }
    if (inheritedLength > 0) {
      std::wcout << L"[INFO] Cleared inherited activation failure injection value: "
                 << inheritedFailureMode << L"\n";
    }
    const auto sameProfile = [](const suborno::tsf::ActiveInputProfile& left,
                                const suborno::tsf::ActiveInputProfile& right) {
      return left.valid && right.valid &&
          left.profile.dwProfileType == right.profile.dwProfileType &&
          left.profile.langid == right.profile.langid &&
          IsEqualCLSID(left.profile.clsid, right.profile.clsid) &&
          IsEqualGUID(left.profile.guidProfile, right.profile.guidProfile) &&
          left.profile.hkl == right.profile.hkl;
    };
    const auto isSubornoProfile = [](const suborno::tsf::ActiveInputProfile& profile,
                                     const GUID& expectedGuid) {
      return profile.valid &&
          profile.profile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
          profile.profile.langid == TEXTSERVICE_LANGID &&
          IsEqualCLSID(profile.profile.clsid, suborno::tsf::SubornoTSFCLSID) &&
          IsEqualGUID(profile.profile.guidProfile, expectedGuid);
    };

    suborno::tsf::ActiveInputProfile originalWindowsProfile{};
    hr = suborno::tsf::CaptureActiveInputProfile(originalWindowsProfile);
    if (hr != S_OK || !originalWindowsProfile.valid) {
      std::wcerr << L"FAIL: no active Windows input profile was available for recovery test.\n";
      return 1;
    }

    BengaliTestLanguageContext languageContext;
    hr = languageContext.Prepare();
    if (hr != S_OK) {
      std::wcerr << L"FAIL: could not keep a Bengali (Bangladesh) TSF context alive for activation recovery; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\\n";
      return 1;
    }

    hr = suborno::tsf::ActivateLayoutProfile(
        suborno::engine::LayoutId::BornoPhonetic);
    if (hr != S_OK) {
      suborno::tsf::ActiveInputProfile activeAfterFailure{};
      const HRESULT queryAfterFailure =
          suborno::tsf::CaptureActiveInputProfile(activeAfterFailure);
      std::wcerr << L"FAIL: could not activate Borno before injecting reactivation failure.\n"
                 << L"Activation HRESULT=0x" << std::hex
                 << static_cast<unsigned long>(hr)
                 << L"; active-profile query HRESULT=0x"
                 << static_cast<unsigned long>(queryAfterFailure)
                 << L"; active profile type=" << std::dec
                 << activeAfterFailure.profile.dwProfileType
                 << L"; LANGID=0x" << std::hex
                 << activeAfterFailure.profile.langid
                 << L"; HKL=0x" << reinterpret_cast<ULONG_PTR>(
                        activeAfterFailure.profile.hkl) << L"\n";
      return 1;
    }

    suborno::tsf::ActiveInputProfile activeBorno{};
    hr = suborno::tsf::CaptureActiveInputProfile(activeBorno);
    if (hr != S_OK || !isSubornoProfile(activeBorno, suborno::tsf::GuidProfileSuborno)) {
      std::wcerr << L"FAIL: Borno was not the active profile before the failure test.\n";
      return 1;
    }

    // Startup regression: the requested profile is already active, so
    // ActivateLayoutProfile must deactivate/reload it. Force that second step
    // to fail and verify the helper restores Borno itself.
    if (!SetEnvironmentVariableW(L"SUBORNO_TSF_TEST_FAIL_ACTIVATION", L"1")) {
      std::wcerr << L"FAIL: could not enable the isolated activation-failure injection.\n";
      return 1;
    }
    const HRESULT sameProfileFailure =
        suborno::tsf::ActivateLayoutProfile(suborno::engine::LayoutId::BornoPhonetic);
    SetEnvironmentVariableW(L"SUBORNO_TSF_TEST_FAIL_ACTIVATION", nullptr);
    if (sameProfileFailure == S_OK) {
      std::wcerr << L"FAIL: same-profile activation failure was not injected.\n";
      return 1;
    }

    suborno::tsf::ActiveInputProfile restoredBorno{};
    hr = suborno::tsf::CaptureActiveInputProfile(restoredBorno);
    if (hr != S_OK || !sameProfile(activeBorno, restoredBorno)) {
      std::wcerr << L"FAIL: previously active Suborno profile was not restored after deactivation failure.\n";
      return 1;
    }

    // Keep the original Windows profile as the rollback snapshot, but do
    // not activate it yet: the injected Avro request must run while bn-BD
    // (0x0845) remains the current input language.
    const suborno::tsf::ActiveInputProfile beforeAvroRequest =
        originalWindowsProfile;

    // Caller rollback regression: let Windows activate Avro, then simulate a
    // failure reported to SetLayoutAndStyle. The caller must switch back to
    // the exact previously active Windows profile (not a remembered Suborno layout).
    if (!SetEnvironmentVariableW(L"SUBORNO_TSF_TEST_FAIL_ACTIVATION", L"2")) {
      std::wcerr << L"FAIL: could not enable post-activation failure injection.\n";
      return 1;
    }
    const HRESULT layoutFailure =
        suborno::tsf::ActivateLayoutProfile(suborno::engine::LayoutId::AvroPhonetic);
    SetEnvironmentVariableW(L"SUBORNO_TSF_TEST_FAIL_ACTIVATION", nullptr);
    if (layoutFailure != E_FAIL) {
      std::wcerr << L"FAIL: post-activation failure injection returned an unexpected HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(layoutFailure) << L"\\n";
      return 1;
    }

    TF_INPUTPROCESSORPROFILE expectedAvroProfile{};
    expectedAvroProfile.dwProfileType = TF_PROFILETYPE_INPUTPROCESSOR;
    expectedAvroProfile.langid = TEXTSERVICE_LANGID;
    expectedAvroProfile.clsid = suborno::tsf::SubornoTSFCLSID;
    expectedAvroProfile.guidProfile = suborno::tsf::GuidProfileAvroPhonetic;
    if (!WaitForExpectedProfileFresh(expectedAvroProfile)) {
      std::wcerr << L"FAIL: Avro did not become stably active after the injected post-activation failure.\\n";
      return 1;
    }

    suborno::tsf::ActiveInputProfile avroAfterReportedFailure{};
    hr = suborno::tsf::CaptureActiveInputProfile(avroAfterReportedFailure);
    if (hr != S_OK ||
        !isSubornoProfile(avroAfterReportedFailure, suborno::tsf::GuidProfileAvroPhonetic)) {
      std::wcerr << L"FAIL: post-activation injection did not leave Avro active for caller rollback.\n";
      return 1;
    }

    hr = suborno::tsf::RestoreActiveInputProfile(beforeAvroRequest);
    if (hr != S_OK) {
      std::wcerr << L"FAIL: caller could not restore the pre-Avro Windows input profile.\n";
      return 1;
    }

    suborno::tsf::ActiveInputProfile restoredWindowsProfile{};
    hr = suborno::tsf::CaptureActiveInputProfile(restoredWindowsProfile);
    if (hr != S_OK || !sameProfile(beforeAvroRequest, restoredWindowsProfile)) {
      const auto& expected = beforeAvroRequest.profile;
      const auto& actual = restoredWindowsProfile.profile;
      wchar_t expectedClsid[64]{};
      wchar_t expectedGuid[64]{};
      wchar_t actualClsid[64]{};
      wchar_t actualGuid[64]{};
      StringFromGUID2(expected.clsid, expectedClsid, ARRAYSIZE(expectedClsid));
      StringFromGUID2(expected.guidProfile, expectedGuid, ARRAYSIZE(expectedGuid));
      StringFromGUID2(actual.clsid, actualClsid, ARRAYSIZE(actualClsid));
      StringFromGUID2(actual.guidProfile, actualGuid, ARRAYSIZE(actualGuid));
      std::wcerr << L"FAIL: caller rollback did not restore the exact Windows input profile.\\n"
                 << L"Expected: type=" << expected.dwProfileType
                 << L" lang=0x" << std::hex << expected.langid
                 << L" hkl=0x" << reinterpret_cast<ULONG_PTR>(expected.hkl)
                 << L" clsid=" << expectedClsid << L" guid=" << expectedGuid
                 << L" flags=0x" << expected.dwFlags << L"\\n"
                 << L"Actual:   valid=" << restoredWindowsProfile.valid
                 << L" type=" << std::dec << actual.dwProfileType
                 << L" lang=0x" << std::hex << actual.langid
                 << L" hkl=0x" << reinterpret_cast<ULONG_PTR>(actual.hkl)
                 << L" clsid=" << actualClsid << L" guid=" << actualGuid
                 << L" flags=0x" << actual.dwFlags << L"\\n";
      return 1;
    }

    std::wcout << L"[PASS] same-profile startup recovery and post-activation caller rollback restored the exact prior Windows profile.\n";
    languageContext.Cleanup();
    CoUninitialize();
    return 0;
  }

  GUID guid{};
  HRESULT hr = CLSIDFromString(argv[1], &guid);
  if (FAILED(hr)) {
    std::wcerr << L"FAIL: invalid profile GUID.\n";
    CoUninitialize();
    return 2;
  }

  const Entry* selected = nullptr;
  for (const auto& entry : profiles) {
    if (IsEqualGUID(*entry.guid, guid)) {
      selected = &entry;
      break;
    }
  }
  if (!selected) {
    std::wcerr << L"FAIL: unknown Suborno profile.\n";
    CoUninitialize();
    return 2;
  }

  // Establish the current TSF language on an activated STA thread before
  // requesting the desktop-wide Suborno input-processor profile. This helper
  // has no document window/focused text store; the real target app is launched
  // after activation and owns its own focused document context.
  BengaliTestLanguageContext languageContext;
  hr = languageContext.Prepare();
  if (hr != S_OK) {
    std::wcerr << L"FAIL: could not prepare Bengali (Bangladesh) TSF context; HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << L"\n";
    return 1;
  }

  ITfInputProcessorProfiles* languageProfiles = nullptr;
  LANGID currentLanguage = 0;
  HRESULT languageResult = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfiles,
      reinterpret_cast<void**>(&languageProfiles));
  if (SUCCEEDED(languageResult) && languageProfiles) {
    languageResult = languageProfiles->GetCurrentLanguage(&currentLanguage);
    languageProfiles->Release();
  } else if (SUCCEEDED(languageResult)) {
    languageResult = E_UNEXPECTED;
  }
  std::wcout << L"[DIAG] Before TIP activation: GetCurrentLanguage HRESULT=0x"
             << std::hex << static_cast<unsigned long>(languageResult)
             << L"; LANGID=0x" << currentLanguage << L"; thread HKL=0x"
             << reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(0)) << L"\n";

  hr = suborno::tsf::ActivateLayoutProfile(selected->layout);

  ITfInputProcessorProfileMgr* profileManager = nullptr;
  HRESULT activeQuery = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr,
      reinterpret_cast<void**>(&profileManager));
  TF_INPUTPROCESSORPROFILE activeAfterActivation{};
  if (SUCCEEDED(activeQuery) && profileManager) {
    activeQuery = profileManager->GetActiveProfile(
        GUID_TFCAT_TIP_KEYBOARD, &activeAfterActivation);
  } else if (SUCCEEDED(activeQuery)) {
    activeQuery = E_UNEXPECTED;
  }
  if (profileManager) profileManager->Release();

  if (hr != S_OK) {
    std::wcerr << L"FAIL: activation HRESULT=0x" << std::hex
               << static_cast<unsigned long>(hr)
               << L"; GetCurrentLanguage HRESULT=0x"
               << static_cast<unsigned long>(languageResult)
               << L"; LANGID=0x" << currentLanguage
               << L"; GetActiveProfile HRESULT=0x"
               << static_cast<unsigned long>(activeQuery) << L"\n";
    suborno::tsf::ActiveInputProfile failedActivationSnapshot{};
    failedActivationSnapshot.profile = activeAfterActivation;
    failedActivationSnapshot.valid = (activeQuery == S_OK);
    PrintInputProfile(L"Active profile after failed activation:", failedActivationSnapshot);
    languageContext.Cleanup();
    CoUninitialize();
    return 1;
  }

  wchar_t activeClsidText[64]{};
  wchar_t activeGuidText[64]{};
  const bool expectedProfileActive =
      activeQuery == S_OK &&
      activeAfterActivation.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
      activeAfterActivation.langid == TEXTSERVICE_LANGID &&
      IsEqualCLSID(activeAfterActivation.clsid, suborno::tsf::SubornoTSFCLSID) &&
      IsEqualGUID(activeAfterActivation.guidProfile, *selected->guid) &&
      (activeAfterActivation.dwFlags & TF_IPP_FLAG_ACTIVE) != 0 &&
      (activeAfterActivation.dwFlags & TF_IPP_FLAG_ENABLED) != 0;
  StringFromGUID2(activeAfterActivation.clsid, activeClsidText, ARRAYSIZE(activeClsidText));
  StringFromGUID2(activeAfterActivation.guidProfile, activeGuidText, ARRAYSIZE(activeGuidText));
  std::wcout << L"[DIAG] Activator-thread profile after ActivateProfile: query HRESULT=0x"
             << std::hex << static_cast<unsigned long>(activeQuery)
             << L"; type=" << std::dec << activeAfterActivation.dwProfileType
             << L"; LANGID=0x" << std::hex << activeAfterActivation.langid
             << L"; CLSID=" << activeClsidText
             << L"; GUID=" << activeGuidText
             << L"; flags=0x" << activeAfterActivation.dwFlags
             << L"; HKL=0x" << reinterpret_cast<ULONG_PTR>(activeAfterActivation.hkl)
             << L"\n";
  if (!expectedProfileActive) {
    std::wcerr << L"FAIL: the activator thread did not observe the exact active/enabled Suborno profile after ActivateProfile.\n";
    languageContext.Cleanup();
    CoUninitialize();
    return 1;
  }
  std::wostringstream activationSnapshot;
  activationSnapshot << L"ACTIVATION_COMPLETE=1\r\n"
                     << L"ACTIVE_PROFILE_LANGID=0x" << std::hex
                     << activeAfterActivation.langid
                     << L"\r\nACTIVE_PROFILE_CLSID=" << activeClsidText
                     << L"\r\nACTIVE_PROFILE_GUID=" << activeGuidText
                     << L"\r\nACTIVE_PROFILE_FLAGS=0x"
                     << activeAfterActivation.dwFlags << L"\r\n";
  const std::wstring activationSnapshotText = activationSnapshot.str();
  if (!activationStatusFilePath.empty() &&
      !WriteActivationStatusFile(activationStatusFilePath,
                                 activationSnapshotText)) {
    const DWORD error = GetLastError();
    std::wcerr << L"FAIL: could not publish activation status file '"
               << activationStatusFilePath << L"'; Win32 error=0x"
               << std::hex << error << L"\n";
    languageContext.Cleanup();
    CoUninitialize();
    return 1;
  }
  std::wcout << activationSnapshotText << std::flush;
  std::wcout << L"[PASS] " << selected->name
             << L" activated in the STA helper thread under Bengali (Bangladesh) LANGID 0x0845."
             << std::endl;

  if (holdMilliseconds != 0) {
    PumpStaMessagesFor(holdMilliseconds);
  }

  languageContext.Cleanup();
  CoUninitialize();
  return 0;
}
