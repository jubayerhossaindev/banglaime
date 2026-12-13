// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include "Private.h"
#include "Define.h"
#include "../engine/Types.h"

#include <atomic>
#include <string>

static_assert(
    TEXTSERVICE_LANGID == 0x0845 &&
        TEXTSERVICE_LANGID == MAKELANGID(LANG_BANGLA, SUBLANG_BANGLA_BANGLADESH),
    "All Suborno TSF profiles must use Bengali (Bangladesh) LANGID 0x0845.");
static_assert(
    ENGLISH_COMPAT_TEXTSERVICE_LANGID == 0x0409 &&
        ENGLISH_COMPAT_TEXTSERVICE_LANGID == MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US),
    "Hidden compatibility profiles must use the existing English (US) LANGID 0x0409.");

void DllAddRef();
void DllRelease();

namespace suborno::tsf {

inline void SafeRelease(IUnknown* punk) noexcept {
  if (punk != nullptr) {
    punk->Release();
  }
}

extern HINSTANCE g_dllInstance;
extern std::atomic<LONG> g_dllRefCount;
extern CRITICAL_SECTION g_cs;
extern UINT g_wmSettingsChanged;

extern std::atomic<bool> g_isImeEnabled;
extern std::atomic<bool> g_phoneticCorrection;
extern std::atomic<DWORD> g_typingStyle;
extern std::atomic<DWORD> g_currentLayout;

// CLSID & Profile GUIDs (Suborno IME unique identifiers)
extern const CLSID SubornoTSFCLSID;
extern const GUID GuidProfileSuborno;
extern const GUID GuidProfileAvroPhonetic;
extern const GUID GuidProfileKhipro;
extern const GUID GuidProfileNational;
extern const GUID GuidProfileProbhat;
extern const GUID GuidToggleImePreserveKey;
extern const GUID GuidDisplayAttributeInput;
extern const GUID GuidDisplayAttributeConverted;

bool CLSIDToString(REFGUID refGUID, wchar_t* pchA, size_t cchMax);
std::wstring GetModuleDirectory(HINSTANCE hInst);
std::wstring ResolveAssetPath(HINSTANCE hInst, const wchar_t* relativeSubPath);

}  // namespace suborno::tsf
