// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

#include "../../../core/common/Types.h"
#include "Define.h"
#include "Private.h"

#include <atomic>
#include <string>

// Every Suborno profile is registered under English (United States); the
// layout choice is carried by the profile GUID, never by the language id.
static_assert(TEXTSERVICE_LANGID == 0x0409,
              "All Suborno TSF profiles must use English (United States) only.");

// DLL-wide COM lifetime counters, defined by the server translation unit.
void DllAddRef();
void DllRelease();

namespace suborno::tsf {

// Release a COM interface pointer when one is actually held.
inline void SafeRelease(IUnknown *punk) noexcept {
  if (punk != nullptr) {
    punk->Release();
  }
}

// Process-wide state shared by the TSF objects in this DLL.
extern HINSTANCE g_dllInstance;
extern std::atomic<LONG> g_dllRefCount;
extern CRITICAL_SECTION g_cs;
extern UINT g_wmSettingsChanged;

// Settings mirrored into atomics so key handling can read them lock-free.
extern std::atomic<bool> g_isImeEnabled;
extern std::atomic<bool> g_phoneticCorrection;
extern std::atomic<DWORD> g_typingStyle;
extern std::atomic<DWORD> g_currentLayout;

// Identity of the text service and of each registered profile/item.
extern const CLSID SubornoTSFCLSID;
extern const GUID GuidProfileSuborno;
extern const GUID GuidProfileAvroPhonetic;
extern const GUID GuidProfileKhipro;
extern const GUID GuidProfileNational;
extern const GUID GuidProfileProbhat;
extern const GUID GuidToggleImePreserveKey;
extern const GUID GuidLangBarIMEMode;
extern const GUID GuidDisplayAttributeInput;
extern const GUID GuidDisplayAttributeConverted;

// Format a GUID as "{...}" text; false when the buffer cannot hold it.
bool CLSIDToString(REFGUID refGUID, wchar_t *pchA, size_t cchMax);
// Directory containing the module, or empty when it cannot be determined.
std::wstring GetModuleDirectory(HINSTANCE hInst);
// First existing file for a relative asset path, searching the per-user
// override, the install directory, then the machine-wide folder.
std::wstring ResolveAssetPath(HINSTANCE hInst, const wchar_t *relativeSubPath);
// Make the profile for a layout the active one for this session.
HRESULT ActivateLayoutProfile(suborno::engine::LayoutId layout) noexcept;
// Recreate the active Suborno profile in place; S_FALSE when another input
// method (or another language) is currently active.
HRESULT RefreshActiveSubornoProfile() noexcept;

} // namespace suborno::tsf
