#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <msctf.h>
#include <richedit.h>
#include <cstdio>
#include <string>
#include <vector>

namespace {
const CLSID kServiceClsid = {
    0xe81a2b3c, 0x4f5d, 0x6e7a,
    {0x8b, 0x9c, 0x0d, 0x1e, 0x2f, 0x3a, 0x4b, 0x5c}};
const GUID kProfiles[] = {
    {0xa71f9b3c, 0x4e28, 0x49f1, {0x8b,0x56,0x1c,0x7d,0x9a,0x2e,0x3f,0x40}},
    {0xb82e0c4d, 0x5f39, 0x4a02, {0x9c,0x67,0x2d,0x8e,0x0b,0x3f,0x4a,0x51}},
    {0xc93f1d5e, 0x6a40, 0x4b13, {0xad,0x78,0x3e,0x9f,0x1c,0x4a,0x5b,0x62}},
    {0xda402e6f, 0x7b51, 0x4c24, {0xbe,0x89,0x4f,0xa0,0x2d,0x5b,0x6c,0x73}},
    {0xeb513f70, 0x8c62, 0x4d35, {0xcf,0x90,0x5a,0xb1,0x3e,0x6c,0x7d,0x84}}
};
const wchar_t* kNames[] = {
    L"Borno Phonetic", L"Avro Phonetic", L"Khipro",
    L"National (Jatiyo)", L"Probhat"
};

bool ContainsBangla(const std::wstring& text) {
    for (wchar_t c : text) {
        if (c >= 0x0980 && c <= 0x09ff) return true;
    }
    return false;
}

void PumpMessages() {
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

bool SendAscii(HWND target, const wchar_t* input, HKL usLayout) {
    SetForegroundWindow(GetParent(target));
    SetFocus(target);
    for (const wchar_t* p = input; *p; ++p) {
        const SHORT mapped = VkKeyScanExW(*p, usLayout);
        if (mapped == -1) return false;
        const WORD key = LOBYTE(mapped);
        const BYTE modifiers = HIBYTE(mapped);
        std::vector<INPUT> events;
        if (modifiers & 1) {
            INPUT down{}; down.type = INPUT_KEYBOARD; down.ki.wVk = VK_SHIFT;
            events.push_back(down);
        }
        INPUT keyDown{}; keyDown.type = INPUT_KEYBOARD; keyDown.ki.wVk = key;
        events.push_back(keyDown);
        INPUT keyUp{}; keyUp.type = INPUT_KEYBOARD; keyUp.ki.wVk = key; keyUp.ki.dwFlags = KEYEVENTF_KEYUP;
        events.push_back(keyUp);
        if (modifiers & 1) {
            INPUT up{}; up.type = INPUT_KEYBOARD; up.ki.wVk = VK_SHIFT; up.ki.dwFlags = KEYEVENTF_KEYUP;
            events.push_back(up);
        }
        SetLastError(ERROR_SUCCESS);
        const UINT sent = SendInput(static_cast<UINT>(events.size()), events.data(), sizeof(INPUT));
        const DWORD sendError = GetLastError();
        if (sent != events.size()) {
            std::fwprintf(stderr,
                L"[INPUT_BLOCKED] SendInput sent %u/%zu events, GetLastError=%lu, foreground=%p, focus=%p, target=%p\n",
                sent, events.size(), sendError, GetForegroundWindow(), GetFocus(), target);
            return false;
        }
        Sleep(45);
        PumpMessages();
    }
    Sleep(400);
    PumpMessages();
    return true;
}
}  // namespace

int wmain() {
    HDESK desktop = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (!desktop) {
        std::fwprintf(stderr, L"[BLOCKED] No interactive Windows input desktop is available.\n");
        return 77;
    }
    CloseDesktop(desktop);

    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) {
        std::fwprintf(stderr, L"[FAIL] CoInitializeEx: 0x%08lX\n", hr);
        return 2;
    }

    const HKL usLayoutForTyping = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
    if (!usLayoutForTyping) {
        std::fwprintf(stderr, L"[FAIL] Could not load US keyboard layout for deterministic key mapping.\n");
        CoUninitialize();
        return 7;
    }

    HMODULE richEdit = LoadLibraryW(L"Msftedit.dll");
    if (!richEdit) {
        std::fwprintf(stderr, L"[FAIL] Could not load Msftedit.dll.\n");
        CoUninitialize();
        return 3;
    }

    ITfInputProcessorProfileMgr* profiles = nullptr;
    hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                          CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfileMgr,
                          reinterpret_cast<void**>(&profiles));
    if (FAILED(hr) || !profiles) {
        std::fwprintf(stderr, L"[FAIL] Could not create TSF profile manager: 0x%08lX\n", hr);
        FreeLibrary(richEdit);
        CoUninitialize();
        return 4;
    }

    HWND frame = CreateWindowExW(0, L"STATIC", L"BornoTSF TSF Typing Test",
        WS_OVERLAPPEDWINDOW, 100, 100, 640, 240, nullptr, nullptr,
        GetModuleHandleW(nullptr), nullptr);
    if (!frame) {
        std::fwprintf(stderr, L"[FAIL] Could not create test window.\n");
        profiles->Release(); FreeLibrary(richEdit); CoUninitialize(); return 5;
    }

    HWND edit = CreateWindowExW(WS_EX_CLIENTEDGE, MSFTEDIT_CLASS, L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL,
        10, 10, 600, 180, frame, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!edit) {
        std::fwprintf(stderr, L"[FAIL] Could not create Rich Edit 4.1 control.\n");
        DestroyWindow(frame); profiles->Release(); FreeLibrary(richEdit); CoUninitialize(); return 6;
    }

    ShowWindow(frame, SW_SHOW);
    UpdateWindow(frame);
    SetForegroundWindow(frame);
    SetFocus(edit);
    Sleep(250);
    PumpMessages();

    int failures = 0;
    for (size_t i = 0; i < ARRAYSIZE(kProfiles); ++i) {
        SetWindowTextW(edit, L"");
        hr = profiles->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, 0x0845,
            kServiceClsid, kProfiles[i], nullptr,
            TF_IPPMF_ENABLEPROFILE | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE);
        if (FAILED(hr)) {
            std::fwprintf(stderr, L"[FAIL] %s activation: 0x%08lX\n", kNames[i], hr);
            ++failures;
            continue;
        }

        Sleep(300);
        PumpMessages();
        if (!SendAscii(edit, L"ami ", usLayoutForTyping)) {
            std::fwprintf(stderr, L"[FAIL] %s SendInput failed.\n", kNames[i]);
            ++failures;
            continue;
        }

        wchar_t buffer[512]{};
        GetWindowTextW(edit, buffer, ARRAYSIZE(buffer));
        const std::wstring result(buffer);
        if (!ContainsBangla(result)) {
            std::fwprintf(stderr, L"[FAIL] %s produced no Bengali text. Text='%s'\n", kNames[i], result.c_str());
            ++failures;
        } else {
            std::wprintf(L"[PASS] %s produced Bengali text: %s\n", kNames[i], result.c_str());
        }
    }

    DestroyWindow(frame);
    profiles->Release();
    FreeLibrary(richEdit);
    CoUninitialize();
    std::wprintf(L"RESULT: %d/5 profiles passed genuine Rich Edit typing.\n", 5 - failures);
    return failures == 0 ? 0 : 1;
}
