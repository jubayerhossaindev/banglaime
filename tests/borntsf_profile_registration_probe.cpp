#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <msctf.h>
#include <cstdio>
#include <cwchar>

namespace {
const CLSID kClsid = {
    0xe81a2b3c, 0x4f5d, 0x6e7a,
    {0x8b, 0x9c, 0x0d, 0x1e, 0x2f, 0x3a, 0x4b, 0x5c}
};
struct Profile {
    GUID guid;
    const wchar_t* description;
};
const Profile kProfiles[] = {
    {{0xa71f9b3c, 0x4e28, 0x49f1, {0x8b,0x56,0x1c,0x7d,0x9a,0x2e,0x3f,0x40}}, L"BornoTSF - Borno Phonetic"},
    {{0xb82e0c4d, 0x5f39, 0x4a02, {0x9c,0x67,0x2d,0x8e,0x0b,0x3f,0x4a,0x51}}, L"BornoTSF - Avro Phonetic"},
    {{0xc93f1d5e, 0x6a40, 0x4b13, {0xad,0x78,0x3e,0x9f,0x1c,0x4a,0x5b,0x62}}, L"BornoTSF - Khipro"},
    {{0xda402e6f, 0x7b51, 0x4c24, {0xbe,0x89,0x4f,0xa0,0x2d,0x5b,0x6c,0x73}}, L"BornoTSF - Jatiyo"},
    {{0xeb513f70, 0x8c62, 0x4d35, {0xcf,0x90,0x5a,0xb1,0x3e,0x6c,0x7d,0x84}}, L"BornoTSF - Probhat"}
};
}

int wmain() {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) {
        std::fwprintf(stderr, L"[FAIL] CoInitializeEx: 0x%08lX\n", hr);
        return 1;
    }

    ITfInputProcessorProfileMgr* manager = nullptr;
    hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                          CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfileMgr,
                          reinterpret_cast<void**>(&manager));
    std::wprintf(L"CoCreateInstance(ITfInputProcessorProfileMgr): 0x%08lX\n", hr);
    if (FAILED(hr) || !manager) {
        CoUninitialize();
        return 2;
    }

    const HKL usLayout = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
    std::wprintf(L"LoadKeyboardLayout(00000409): %p\n", usLayout);

    wchar_t modulePath[MAX_PATH]{};
    const DWORD pathLength = GetModuleFileNameW(nullptr, modulePath, ARRAYSIZE(modulePath));
    if (pathLength == 0 || pathLength >= ARRAYSIZE(modulePath)) {
        std::fwprintf(stderr, L"[FAIL] Could not resolve probe executable path.\n");
        manager->Release();
        CoUninitialize();
        return 3;
    }

    IEnumTfInputProcessorProfiles* beforeEnumerator = nullptr;
    hr = manager->EnumProfiles(0x0845, &beforeEnumerator);
    unsigned int beforeCount = 0;
    if (SUCCEEDED(hr) && beforeEnumerator) {
        TF_INPUTPROCESSORPROFILE current{};
        ULONG fetched = 0;
        while (beforeEnumerator->Next(1, &current, &fetched) == S_OK && fetched == 1) {
            if (current.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
                IsEqualCLSID(current.clsid, kClsid)) {
                ++beforeCount;
            }
        }
        beforeEnumerator->Release();
    }
    std::wprintf(L"BEFORE_DLL_PROFILE_COUNT: %u\n", beforeCount);

    bool registrationFailed = false;
    for (const auto& profile : kProfiles) {
        const ULONG descLength = static_cast<ULONG>(std::wcslen(profile.description));

        const HRESULT upstreamArguments = manager->RegisterProfile(
            kClsid, 0x0845, profile.guid, profile.description, descLength,
            L"", 0, static_cast<ULONG>(-1), usLayout, 0, TRUE, 0);
        std::wprintf(L"[BORNO_ARGS] %s HRESULT=0x%08lX\n",
                     profile.description, upstreamArguments);

        if (FAILED(upstreamArguments)) {
            const HRESULT documentedStyle = manager->RegisterProfile(
                kClsid, 0x0845, profile.guid, profile.description, descLength,
                modulePath, pathLength, 0, nullptr, 0, TRUE, 0);
            std::wprintf(L"[VALID_ICON_NULL_HKL] %s HRESULT=0x%08lX\n",
                         profile.description, documentedStyle);
            if (FAILED(documentedStyle)) registrationFailed = true;
        }
    }

    IEnumTfInputProcessorProfiles* enumerator = nullptr;
    hr = manager->EnumProfiles(0x0845, &enumerator);
    std::wprintf(L"EnumProfiles(0x0845): 0x%08lX\n", hr);
    unsigned int inputProcessorCount = 0;
    if (SUCCEEDED(hr) && enumerator) {
        TF_INPUTPROCESSORPROFILE profile{};
        ULONG fetched = 0;
        while (enumerator->Next(1, &profile, &fetched) == S_OK && fetched == 1) {
            if (profile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
                IsEqualCLSID(profile.clsid, kClsid)) {
                ++inputProcessorCount;
                wchar_t guid[40]{};
                StringFromGUID2(profile.guidProfile, guid, ARRAYSIZE(guid));
                std::wprintf(L"[ENUM] BornoTSF profile %s flags=0x%08lX\n",
                             guid, profile.dwFlags);
            }
        }
        enumerator->Release();
    }

    std::wprintf(L"RESULT: %u BornoTSF profile(s) enumerated for LANGID 0x0845.\n",
                 inputProcessorCount);
    manager->Release();
    CoUninitialize();
    return inputProcessorCount == ARRAYSIZE(kProfiles) ? 0 : (registrationFailed ? 4 : 5);
}
