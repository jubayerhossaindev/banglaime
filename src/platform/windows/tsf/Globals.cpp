// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "Globals.h"

#include <initguid.h>
#include <msctf.h>
#include <objbase.h>
#include <shlobj.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <cwchar>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace suborno::tsf {

HINSTANCE g_dllInstance = nullptr;
// Starts at -1: the first DllAddRef brings the count to zero, which the
// server treats as "no live objects yet" rather than "unloadable".
std::atomic<LONG> g_dllRefCount{-1};
CRITICAL_SECTION g_cs{};
UINT g_wmSettingsChanged = 0;

std::atomic<bool> g_isImeEnabled{true};
std::atomic<bool> g_phoneticCorrection{true};
std::atomic<DWORD> g_typingStyle{0};
std::atomic<DWORD> g_currentLayout{static_cast<DWORD>(suborno::engine::LayoutId::AvroPhonetic)};

namespace {

// GetProcAddress returns FARPROC; converting it to the real function
// type through memcpy is the portable spelling (a reinterpret_cast
// between function types is a -Wcast-function-type error under MinGW).
template <typename Fn> Fn ResolveProc(HMODULE module, const char *name) noexcept {
  const FARPROC proc = GetProcAddress(module, name);
  Fn fn = nullptr;
  static_assert(sizeof(fn) == sizeof(proc));
  std::memcpy(&fn, &proc, sizeof(fn));
  return fn;
}

// All profile/item GUIDs share one family prefix and differ only in the
// final byte, so they are minted from that byte instead of being spelled
// out field by field.
constexpr GUID FamilyGuid(unsigned char tag) noexcept {
  return GUID{.Data1 = 0x8c1f4a20,
              .Data2 = 0x6d4e,
              .Data3 = 0x4b12,
              .Data4 = {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, tag}};
}

// TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE is not in the base flags:
// Microsoft documents that when the current input language does not match
// the requested profile's LANGID (Suborno: 0x0845), that flag only marks
// the profile for deferred activation when the input language later
// changes -- and with the flag off, a mismatch fails the call outright.
// It is therefore never used (green baseline 23fe74a); a DONTCARE
// fallback was tried and falsified (CI run 51670264657). Mozc activates
// with FORPROCESS|FORSESSION only;
// GetActiveProfile verification below decides whether it happened.
// Mozc sequence flags: ActivateProfile for this process and every thread
// of the current desktop session.
constexpr DWORD kActivateFlags = TF_IPPMF_FORPROCESS | TF_IPPMF_FORSESSION;

// Balances one CoInitializeEx call. A thread already in another apartment
// mode (RPC_E_CHANGED_MODE) is usable as-is but must not be uninitialized
// here; any other failure is reported to the caller unchanged.
class ComApartment {
public:
  ComApartment() noexcept
      : result_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)),
        owned_(result_ == S_OK || result_ == S_FALSE) {}
  ~ComApartment() {
    if (owned_) {
      CoUninitialize();
    }
  }
  ComApartment(const ComApartment &) = delete;
  ComApartment &operator=(const ComApartment &) = delete;

  [[nodiscard]] bool usable() const noexcept {
    return owned_ || result_ == RPC_E_CHANGED_MODE;
  }
  [[nodiscard]] HRESULT result() const noexcept {
    return result_;
  }

private:
  HRESULT result_;
  bool owned_;
};

struct ProfileMgrDeleter {
  void operator()(ITfInputProcessorProfileMgr *mgr) const noexcept {
    if (mgr != nullptr) {
      mgr->Release();
    }
  }
};
using ProfileMgrPtr = std::unique_ptr<ITfInputProcessorProfileMgr, ProfileMgrDeleter>;

// Create the TSF profile manager. A success code with no object back is
// treated as E_UNEXPECTED, matching what callers have always observed.
HRESULT CreateProfileMgr(ProfileMgrPtr &out) noexcept {
  ITfInputProcessorProfileMgr *raw = nullptr;
  const HRESULT hr =
      CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITfInputProcessorProfileMgr, reinterpret_cast<void **>(&raw));
  out.reset(raw);
  if (SUCCEEDED(hr) && out == nullptr) {
    return E_UNEXPECTED;
  }
  return hr;
}

// Best-effort: make Suborno the user's default input method so a newly
// started app thread begins on the Suborno profile even in per-app
// input-method mode. The activation API used below is
// ITfInputProcessorProfileMgr::ActivateProfile (not a method of
// ITfInputProcessorProfiles, whose activation entry point is
// ActivateLanguageProfile). Microsoft documents TF_IPPMF_FORPROCESS as
// all threads in the process, TF_IPPMF_FORSESSION as all threads in the
// current desktop, and TF_IPPMF_ENABLEPROFILE as enabling the profile for
// the user; it is therefore not a calling-thread-only API. Even so, the
// observed per-app failure showed that session activation alone did not
// make a later-started app thread begin on Suborno, so the default item
// must also be set. In addition,
// WM_INPUTLANGCHANGEREQUEST cannot name this TIP: a text service has no HKL
// (TF_INPUTPROCESSORPROFILE::hkl is NULL for a text service, Microsoft
// Learn -- that NULL is expected, not an error; the bug was treating the
// TIP as an HKL and returning early). Its hklSubstitute is a separate
// substitute keyboard-layout handle (observed as the US layout in the CI
// per-app reproduction, where Notepad typed Roman "bangla"; never assume
// every TIP's substitute is US -- verify the runtime value/KLID), so
// posting that HKL selects a layout, not Suborno.
// Microsoft Learn (InstallLayoutOrTip) documents the psz text-service
// format "0x<LangID>:{CLSID}{ProfileGUID}" -- note the 0x prefix in every
// example on that page. Installation and default selection are kept
// separate (Mozc-inspired sequence; Mozc itself passes one single-profile
// string to both APIs and then activates FORPROCESS|FORSESSION, while
// Suborno's complete captured classic LANGID/KLID/TIP list is its own
// adaptation needing separate preservation/regression testing):
// InstallLayoutOrTip(exactSubornoProfile, 0) installs only the Suborno item
// (complete-list rebuilds proved fragile on consumer Windows), then the
// documented SetDefaultLayoutOrTip(exactSubornoProfile, 0) selects the default
// item. ILOT_DEFPROFILE is deliberately NOT combined with a multi-item list:
// Microsoft does not document which item of such a list becomes default,
// so relying on list ordering would be undocumented behaviour. There is no
// import library for either API, so both are resolved with
// LoadLibrary/GetProcAddress; input.dll is loaded by full System32 path, as
// that page warns loading the wrong DLL compromises the application (DLL search
// order). Bangla/English stays an internal mode, so defaulting to Suborno does
// not force Bangla typing. Returns true when Suborno already is, or Windows
// accepted it as, the default; activation callers may ignore it, app startup
// verifies it.
//
// This runs on every foreground change while Bangla mode is on, so it must
// be a no-op once Suborno already is the default: InstallLayoutOrTip
// rewrites the user's whole input-method configuration, and doing that on
// every focus change can lose changes other processes just made (the
// asynchronous behaviour Keyman's Windows layout-registration notes warn
// about). EnumEnabledLayoutOrTip (same input.dll) enumerates items;
// LOT_DEFAULT in LAYOUTORTIPPROFILE::dwFlags identifies the default item
// (Mozc uses it the same way). Microsoft warns that for an IME language it
// may return more than one IME even when only one is enabled, so count or
// mere presence in the list is never treated as proof of enablement:
// default state comes from LOT_DEFAULT, enablement from the separate TSF
// IsEnabledLanguageProfile check, and active state only from
// GetActiveProfile on the relevant thread. Before any rewrite the classic
// LANGID/KLID/TIP enumerated configuration (not only the previous
// default) is captured. That snapshot is only partially verified:
// Windows 8+ BCP-47 language-list / transient-LANGID preservation is a
// separate representation that EnumEnabledLayoutOrTip does not prove, so
// it is never claimed as a complete configuration backup until tested;
// if capture is impossible or the default is ambiguous, the rewrite is
// aborted instead of risking the user's configuration. After the rewrite
// every pre-existing item is verified present again and re-installed if
// the rewrite dropped it, so a partial list never silently replaces the
// user's configuration. Only rewrite when Suborno is not already the
// exact LOT_DEFAULT entry.

HMODULE LoadSystem32Library(const wchar_t *fileName) noexcept {
  std::array<wchar_t, MAX_PATH> systemDirectory{};
  const UINT length =
      GetSystemDirectoryW(systemDirectory.data(), static_cast<UINT>(systemDirectory.size()));
  if (length == 0 || length >= systemDirectory.size()) {
    return nullptr;
  }
  std::wstring path(systemDirectory.data(), length);
  path += L"\\";
  path += fileName;
  return LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
}

struct LayoutOrTipProfile {
  DWORD dwProfileType = 0;
  LANGID langid = 0;
  CLSID clsid{};
  GUID guidProfile{};
  GUID catid{};
  DWORD dwSubstituteLayout = 0;
  DWORD dwFlags = 0;
  WCHAR szId[MAX_PATH] = {};
};

constexpr DWORD kLotDefault = 0x0001;
constexpr DWORD kLotDisabled = 0x0002;
// DefaultTipConfigured stores the app-version generation for which the
// default-TIP preference was last applied, not a plain boolean. Legacy
// builds wrote 1; that value never equals a real generation, so an
// upgrade/reinstall over a stale marker repairs the default exactly once
// (the proven real-PC failure: uninstall restored the US default but the
// marker survived, and every later automatic path respected it forever).
// Within the same version generation the marker matches and a later
// deliberate user choice of another default is respected.
// The 0x0845 langid epoch bit forces one default repair on upgrade from
// 0x0409 builds of the same version, whose marker would otherwise be
// respected forever while the default still pointed at the old profile.
constexpr DWORD kDefaultTipConfiguredGeneration =
    (1u << 24) | (static_cast<DWORD>(suborno::version::kMajor) << 16) |
    (static_cast<DWORD>(suborno::version::kMinor) << 8) |
    static_cast<DWORD>(suborno::version::kPatch);
constexpr wchar_t kPreviousDefaultInputMethod[] = L"PreviousDefaultInputMethod";
constexpr wchar_t kPreviousInputConfiguration[] = L"PreviousInputConfiguration";

// Every default-TIP attempt records its outcome step in
// HKCU\Software\Suborno\DefaultTipLastResult (and OutputDebugString), so
// a failure on a real PC is diagnosable from one registry query instead
// of being a silent return. 0 = Suborno is the verified default.
enum class DefaultTipStep : DWORD {
  Ok = 0,
  InputDllLoadFailed = 1,
  ComUnavailable = 2,
  EnumerationEmpty = 3,
  MarkerRespected = 4,
  VerifiedProfilesFailed = 5,
  CaptureConfigurationFailed = 6,
  CaptureDefaultFailed = 7,
  ProcAddressFailed = 8,
  GuidFormatFailed = 9,
  InstallFailed = 10,
  SetDefaultFailed = 11,
  PreservationFailed = 12,
  ReadbackNotDefault = 13,
  SessionActivationFailed = 14,
  // Intermediate explicit-path steps: recorded before each call so a
  // process that dies mid-sequence still leaves where it stopped in
  // DefaultTipLastResult. A completed sequence overwrites them with 0
  // (Ok) or the specific failure step above.
  InstallStarted = 15,
  SetDefaultStarted = 16,
};

void RecordDefaultTipStep(DefaultTipStep step) noexcept {
  const DWORD value = static_cast<DWORD>(step);
  RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"DefaultTipLastResult", REG_DWORD,
                  &value, sizeof(value));
  // Timestamp beside the step code: a step 0 with no time cannot prove
  // the default is still Suborno now (the stale-verification trap).
  FILETIME fileTime{};
  GetSystemTimeAsFileTime(&fileTime);
  ULARGE_INTEGER ticks{};
  ticks.LowPart = fileTime.dwLowDateTime;
  ticks.HighPart = fileTime.dwHighDateTime;
  const ULONGLONG unixSeconds = (ticks.QuadPart - 116444736000000000ULL) / 10000000ULL;
  RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"DefaultTipLastResultTimestamp",
                  REG_QWORD, &unixSeconds, sizeof(unixSeconds));
  std::array<wchar_t, 128> message{};
  _snwprintf_s(message.data(), message.size(), _TRUNCATE,
               L"Suborno diagnostic: default-TIP step result %lu.\n", value);
  OutputDebugStringW(message.data());
}

// Documented InstallLayoutOrTip item string for one enumerated profile:
// "0x<LangID>:{CLSID}{ProfileGUID}" for a TIP, "0x<LangID>:0x<KLID>" for a
// keyboard layout. Empty when the profile cannot be named safely.
bool IsSubornoProfile(const LayoutOrTipProfile &profile) noexcept;

std::wstring FormatLayoutOrTipItem(const LayoutOrTipProfile &profile) noexcept {
  const GUID nullGuid{};
  std::array<wchar_t, 192> item{};
  int written = 0;
  if (!IsEqualGUID(profile.clsid, nullGuid) && !IsEqualGUID(profile.guidProfile, nullGuid)) {
    std::array<wchar_t, 64> clsidText{};
    std::array<wchar_t, 64> profileText{};
    if (StringFromGUID2(profile.clsid, clsidText.data(), static_cast<int>(clsidText.size())) <= 0 ||
        StringFromGUID2(profile.guidProfile, profileText.data(),
                        static_cast<int>(profileText.size())) <= 0) {
      return {};
    }
    written = _snwprintf_s(item.data(), item.size(), _TRUNCATE, L"0x%04X:%s%s", profile.langid,
                           clsidText.data(), profileText.data());
  } else {
    // Keyboard layout: the KLID lives in szId ("KLID or TIP profile for
    // string" in the LAYOUTORTIPPROFILE definition). dwSubstituteLayout
    // is the substitute HKL of a TIP and is 0 for a plain layout, so
    // reading it here produced the null KLID 0x00000000 seen in CI; the
    // old LANGID fallback only coincidentally named the US layout
    // (0x00000409) and would capture/reinstall the wrong item for any
    // layout whose KLID differs from its LANGID (e.g. Dvorak
    // 0x00010409 under 0x0409). Parse szId as hex; an unparsable or zero
    // KLID cannot be named safely, so return empty and let the caller
    // skip/abort instead of rewriting with a fabricated item.
    // szId is documented only as "KLID or TIP profile for string"; in
    // the wild it appears as a bare KLID ("00000409"), a 0x-prefixed
    // KLID, or a full item string ("0x0409:0x00000409"). Accept all
    // three: rejecting a formattable layout here emptied the verified
    // set on a fresh runner, capture failed (step 6), and the whole
    // Mozc enable/default sequence never ran.
    // szId forms in the wild: bare KLID ("00000409"), 0x-prefixed KLID,
    // and full item strings with or without 0x prefixes
    // ("0x0409:0x00000409", "0409:00000409" -- the form EnumEnabledLayoutOrTip
    // actually returned on the CI runner, CI 51697109281 CaptureDiag:
    // rejecting it emptied the verified set and capture never ran at
    // provision). Any colon separates LANGID from KLID; take the KLID.
    const wchar_t *id = profile.szId;
    if (const wchar_t *colon = wcschr(id, L':'); colon != nullptr) {
      id = colon + 1;
    }
    if (id[0] == L'0' && (id[1] == L'x' || id[1] == L'X')) {
      id += 2;
    }
    DWORD layoutId = 0;
    size_t digits = 0;
    for (const wchar_t *p = id; *p != L'\0' && digits < 8; ++p) {
      DWORD digit = 0;
      if (*p >= L'0' && *p <= L'9') {
        digit = static_cast<DWORD>(*p - L'0');
      } else if (*p >= L'a' && *p <= L'f') {
        digit = static_cast<DWORD>(*p - L'a') + 10;
      } else if (*p >= L'A' && *p <= L'F') {
        digit = static_cast<DWORD>(*p - L'A') + 10;
      } else {
        return {};
      }
      layoutId = (layoutId << 4) | digit;
      ++digits;
    }
    if (digits == 0 || layoutId == 0 || id[digits] != L'\0') {
      return {};
    }
    written = _snwprintf_s(item.data(), item.size(), _TRUNCATE, L"0x%04X:0x%08X",
                           static_cast<unsigned int>(profile.langid),
                           static_cast<unsigned int>(layoutId));
  }
  return written > 0 ? std::wstring(item.data(), static_cast<size_t>(written)) : std::wstring{};
}

bool SameLayoutOrTipItem(const LayoutOrTipProfile &a, const LayoutOrTipProfile &b) noexcept {
  // szId carries the KLID for a layout (dwSubstituteLayout is 0 there),
  // so without it two different layouts under one LANGID (US vs Dvorak)
  // would compare equal and preservation could pass with an item lost.
  return a.dwProfileType == b.dwProfileType && a.langid == b.langid &&
         IsEqualCLSID(a.clsid, b.clsid) && IsEqualGUID(a.guidProfile, b.guidProfile) &&
         a.dwSubstituteLayout == b.dwSubstituteLayout && _wcsnicmp(a.szId, b.szId, MAX_PATH) == 0;
}

// Capture the complete pre-Suborno input configuration exactly once
// (REG_MULTI_SZ of item strings; the previous default is captured
// separately). Returns false when the configuration cannot be captured,
// in which case the caller must abort the InstallLayoutOrTip rewrite
// rather than risk losing user items.
// EnumEnabledLayoutOrTip may return every IME of a language even when
// only one is enabled (Microsoft caveat), so enumeration presence alone
// never proves enablement. Each returned TIP is verified individually
// with IsEnabledLanguageProfile (CLSID/LANGID/ProfileGUID); keyboard
// layouts are verified independently (LOT_DISABLED clear and a safely
// formattable KLID item). Non-enabled entries are excluded -- they are
// never blindly reinstalled -- and a failed query aborts the rewrite.
// Transient BCP-47 language profiles (Windows 8+) are not represented by
// this LANGID-based snapshot; that preservation gap is documented in
// docs/PER_APP_ROOT_CAUSE.md and must be validated on real Windows.
std::optional<std::vector<LayoutOrTipProfile>>
VerifiedEnabledProfiles(const std::vector<LayoutOrTipProfile> &profiles) noexcept {
  ITfInputProcessorProfiles *tsfProfiles = nullptr;
  const HRESULT hr =
      CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITfInputProcessorProfiles, reinterpret_cast<void **>(&tsfProfiles));
  if (FAILED(hr) || tsfProfiles == nullptr) {
    return std::nullopt;
  }
  const GUID nullGuid{};
  std::vector<LayoutOrTipProfile> verified;
  for (const LayoutOrTipProfile &profile : profiles) {
    if ((profile.dwFlags & kLotDisabled) != 0 || IsSubornoProfile(profile)) {
      continue;
    }
    if (!IsEqualGUID(profile.clsid, nullGuid) && !IsEqualGUID(profile.guidProfile, nullGuid)) {
      // Consumer Windows enumerates non-keyboard TIPs (handwriting,
      // speech) for the same LANGID; they are not keyboard input
      // methods, must not enter the captured configuration, and a
      // failed enablement query for one must never abort the default
      // repair (the suspected real-PC silent abort: Server CI has no
      // such TIPs, Windows 10 does).
      if (!IsEqualGUID(profile.catid, GUID_TFCAT_TIP_KEYBOARD)) {
        continue;
      }
      BOOL enabled = FALSE;
      if (FAILED(tsfProfiles->IsEnabledLanguageProfile(profile.clsid, profile.langid,
                                                       profile.guidProfile, &enabled))) {
        OutputDebugStringW(L"Suborno diagnostic: IsEnabledLanguageProfile failed for an "
                           L"enumerated TIP; skipping it instead of aborting.\n");
        continue;
      }
      if (enabled == FALSE) {
        continue; // Enumerated but not enabled: do not reinstall it.
      }
    } else if (FormatLayoutOrTipItem(profile).empty()) {
      continue; // Unformattable layout entry: skip, never abort the repair.
    }
    verified.push_back(profile);
  }
  tsfProfiles->Release();
  return verified;
}

bool CapturePreviousInputConfiguration(const std::vector<LayoutOrTipProfile> &profiles) noexcept {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Suborno", 0, nullptr, 0, KEY_READ | KEY_WRITE,
                      nullptr, &key, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  DWORD existingType = 0;
  DWORD existingBytes = 0;
  const bool alreadyCaptured =
      RegQueryValueExW(key, kPreviousInputConfiguration, nullptr, &existingType, nullptr,
                       &existingBytes) == ERROR_SUCCESS &&
      existingType == REG_MULTI_SZ && existingBytes > sizeof(wchar_t);
  if (alreadyCaptured) {
    RegCloseKey(key);
    return true;
  }
  if (profiles.empty()) {
    RegCloseKey(key);
    return false; // Nothing verified to capture: do not rewrite blind.
  }
  std::wstring multi;
  for (const LayoutOrTipProfile &profile : profiles) {
    // Input is the verified-enabled set (see VerifiedEnabledProfiles).
    if ((profile.dwFlags & kLotDisabled) != 0 || IsSubornoProfile(profile)) {
      continue;
    }
    const std::wstring item = FormatLayoutOrTipItem(profile);
    if (item.empty()) {
      RegCloseKey(key);
      return false;
    }
    multi += item;
    multi.push_back(L'\0');
  }
  if (multi.empty()) {
    RegCloseKey(key);
    return false;
  }
  multi.push_back(L'\0');
  const bool saved =
      RegSetValueExW(key, kPreviousInputConfiguration, 0, REG_MULTI_SZ,
                     reinterpret_cast<const BYTE *>(multi.data()),
                     static_cast<DWORD>(multi.size() * sizeof(wchar_t))) == ERROR_SUCCESS;
  RegCloseKey(key);
  return saved;
}

std::vector<LayoutOrTipProfile> EnabledLayoutOrTipProfiles(HMODULE inputDll) noexcept {
  using EnumEnabledFn = UINT(WINAPI *)(LPCWSTR, LPCWSTR, LPCWSTR, LayoutOrTipProfile *, UINT);
  const auto enumEnabled = ResolveProc<EnumEnabledFn>(inputDll, "EnumEnabledLayoutOrTip");
  if (enumEnabled == nullptr) {
    return {};
  }
  const UINT count = enumEnabled(nullptr, nullptr, nullptr, nullptr, 0);
  if (count == 0 || count > 256) {
    return {};
  }
  std::vector<LayoutOrTipProfile> profiles(count);
  const UINT copied = enumEnabled(nullptr, nullptr, nullptr, profiles.data(), count);
  profiles.resize(copied < count ? copied : count);
  return profiles;
}

bool IsSubornoProfile(const LayoutOrTipProfile &profile) noexcept {
  return IsEqualCLSID(profile.clsid, SubornoTSFCLSID) &&
         IsEqualGUID(profile.guidProfile, GuidProfileSuborno) &&
         profile.langid == TEXTSERVICE_LANGID;
}

bool SubornoIsAlreadyDefaultTip(const std::vector<LayoutOrTipProfile> &profiles) noexcept {
  for (const LayoutOrTipProfile &profile : profiles) {
    if (IsSubornoProfile(profile) && (profile.dwFlags & kLotDefault) != 0 &&
        (profile.dwFlags & kLotDisabled) == 0) {
      return true;
    }
  }
  return false;
}

// Capture the user's pre-Suborno default exactly once, before Suborno is
// made default, so uninstall can restore that item instead of always
// forcing the US layout. The default is the unique non-Suborno entry with
// LOT_DEFAULT set and LOT_DISABLED clear. Returns false -- aborting the
// rewrite -- when no such entry exists, when several claim LOT_DEFAULT
// (ambiguous; never guess), or when the value cannot be saved. Silently
// replacing an unknown previous default with the US layout at uninstall
// would not be a restore, so the destructive step is not taken.
bool CapturePreviousDefaultInputMethod(const std::vector<LayoutOrTipProfile> &profiles) noexcept {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Suborno", 0, nullptr, 0, KEY_READ | KEY_WRITE,
                      nullptr, &key, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  DWORD existingType = 0;
  DWORD existingBytes = 0;
  const bool alreadyCaptured =
      RegQueryValueExW(key, kPreviousDefaultInputMethod, nullptr, &existingType, nullptr,
                       &existingBytes) == ERROR_SUCCESS &&
      existingType == REG_SZ && existingBytes > sizeof(wchar_t);
  if (alreadyCaptured) {
    RegCloseKey(key);
    return true;
  }

  const LayoutOrTipProfile *previous = nullptr;
  for (const LayoutOrTipProfile &profile : profiles) {
    if ((profile.dwFlags & kLotDefault) == 0 || (profile.dwFlags & kLotDisabled) != 0 ||
        IsSubornoProfile(profile)) {
      continue;
    }
    if (previous != nullptr) {
      RegCloseKey(key);
      return false; // Ambiguous LOT_DEFAULT: abort, do not guess.
    }
    previous = &profile;
  }
  if (previous == nullptr) {
    RegCloseKey(key);
    return false; // No identifiable previous default: abort the rewrite.
  }

  const std::wstring item = FormatLayoutOrTipItem(*previous);
  bool saved = false;
  if (!item.empty()) {
    saved =
        RegSetValueExW(key, kPreviousDefaultInputMethod, 0, REG_SZ,
                       reinterpret_cast<const BYTE *>(item.c_str()),
                       static_cast<DWORD>((item.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
  }
  RegCloseKey(key);
  return saved;
}

// Capture evidence: capture failure used to leave only an
// OutputDebugString, so CI 51693205779 could show
// PreviousInputConfiguration absent at fresh install and at uninstall
// with no way to tell whether enumeration was empty, verification
// failed, or the write failed. Persist the discriminating facts beside
// the capture itself; uninstall/CI diag reads CaptureDiag verbatim.
bool PreviousCaptureMissing() noexcept {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Suborno", 0, KEY_READ, &key) != ERROR_SUCCESS) {
    return true;
  }
  DWORD type = 0;
  DWORD bytes = 0;
  const bool configPresent = RegQueryValueExW(key, kPreviousInputConfiguration, nullptr, &type,
                                              nullptr, &bytes) == ERROR_SUCCESS &&
                             type == REG_MULTI_SZ && bytes > sizeof(wchar_t);
  type = 0;
  bytes = 0;
  const bool defaultPresent = RegQueryValueExW(key, kPreviousDefaultInputMethod, nullptr, &type,
                                               nullptr, &bytes) == ERROR_SUCCESS &&
                              type == REG_SZ && bytes > sizeof(wchar_t);
  RegCloseKey(key);
  return !configPresent || !defaultPresent;
}

void RecordCaptureDiag(const std::vector<LayoutOrTipProfile> &profiles,
                       const std::optional<std::vector<LayoutOrTipProfile>> &verified,
                       bool captureConfig, bool captureDefault) noexcept {
  std::wstring diag =
      L"profiles=" + std::to_wstring(profiles.size()) + L" verified=" +
      (verified.has_value() ? std::to_wstring(verified->size()) : std::wstring(L"nullopt")) +
      L" captureConfig=" + (captureConfig ? L"1" : L"0") + L" captureDefault=" +
      (captureDefault ? L"1" : L"0") + L" entries=";
  const GUID nullGuid{};
  bool first = true;
  for (const LayoutOrTipProfile &profile : profiles) {
    if (!first) {
      diag.push_back(L';');
    }
    first = false;
    std::array<wchar_t, 64> head{};
    _snwprintf_s(head.data(), head.size(), _TRUNCATE, L"t%lu:%04X:f%lu:", profile.dwProfileType,
                 static_cast<unsigned int>(profile.langid), profile.dwFlags);
    diag += head.data();
    if (IsSubornoProfile(profile)) {
      diag += L"suborno";
    } else if (!IsEqualGUID(profile.clsid, nullGuid) &&
               !IsEqualGUID(profile.guidProfile, nullGuid)) {
      diag += L"tip";
    } else {
      // Layout entry: szId is the KLID evidence capture formatting
      // depends on; record it sanitized (no separators/whitespace).
      for (const wchar_t *p = profile.szId; *p != L'\0' && p < profile.szId + MAX_PATH; ++p) {
        diag.push_back((*p == L';' || *p == L' ' || *p == L'\t') ? L'_' : *p);
      }
      if (profile.szId[0] == L'\0') {
        diag += L"<empty-szId>";
      }
    }
    if (diag.size() > 1024) {
      diag.resize(1024);
      break;
    }
  }
  RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"CaptureDiag", REG_SZ, diag.c_str(),
                  static_cast<DWORD>((diag.size() + 1) * sizeof(wchar_t)));
}

// One capture attempt with evidence. Capture-once inside each capture
// function keeps the first previous configuration; this wrapper only
// adds the persisted diagnosis and is shared by the explicit/install
// path and the automatic already-default fast path (which previously
// returned without ever attempting capture, so a failed provision
// capture was never retried before uninstall).
void AttemptPreviousCapture(
    const std::vector<LayoutOrTipProfile> &profiles,
    const std::optional<std::vector<LayoutOrTipProfile>> &verified) noexcept {
  const std::vector<LayoutOrTipProfile> verifiedProfiles =
      verified.has_value() ? *verified : std::vector<LayoutOrTipProfile>{};
  const bool captureConfig = CapturePreviousInputConfiguration(verifiedProfiles);
  const bool captureDefault = CapturePreviousDefaultInputMethod(verifiedProfiles);
  // Keep the first complete-capture evidence: later attempts return
  // true from the capture-once check even when that attempt's own
  // verified set is empty, and overwriting would replace the real
  // capture diagnosis with a misleading verified=0 (CI 51697109281).
  bool keepExistingDiag = false;
  if (captureConfig && captureDefault) {
    std::array<wchar_t, 512> existing{};
    DWORD existingBytes = static_cast<DWORD>(existing.size() * sizeof(wchar_t));
    keepExistingDiag =
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"CaptureDiag", RRF_RT_REG_SZ,
                     nullptr, existing.data(), &existingBytes) == ERROR_SUCCESS &&
        std::wstring(existing.data()).find(L"captureConfig=1 captureDefault=1") !=
            std::wstring::npos;
  }
  if (!keepExistingDiag) {
    RecordCaptureDiag(profiles, verified, captureConfig, captureDefault);
  }
  if (!captureConfig || !captureDefault) {
    OutputDebugStringW(L"Suborno diagnostic: previous-configuration capture incomplete; "
                       L"see CaptureDiag; continuing with enable/default.\n");
  }
}

} // namespace

constexpr wchar_t kPreviousDefaultOverride[] = L"PreviousDefaultInputMethodOverride";
constexpr wchar_t kPreviousDefaultOverrideAbsent[] = L"PreviousDefaultInputMethodOverrideAbsent";
constexpr wchar_t kSubornoOverrideTip[] =
    L"0845:{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}";

namespace {

// Dynamic REG_SZ read, mirroring the uninstall reader in
// SubornoTsfCleanup.cpp: a fixed 192-wchar buffer silently failed
// (ERROR_MORE_DATA) on a longer stored override, which the old code
// then misread as "absent" and overwrote without capturing the user's
// value. This reader sizes from the registry, caps at 64 KiB, parses
// strictly inside the bytes actually returned (no wcslen/_wcsicmp scan
// of an unterminated buffer), and distinguishes Absent from Error so
// callers never overwrite on a read failure.
struct RegistryStringValue {
  enum class Status { Found, Absent, Error };
  Status status = Status::Error;
  std::wstring value;
};

RegistryStringValue ReadRegistryStringValue(const wchar_t *subKey,
                                            const wchar_t *valueName) noexcept {
  RegistryStringValue result;
  HKEY key = nullptr;
  const LONG openStatus = RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_READ, &key);
  if (openStatus == ERROR_FILE_NOT_FOUND) {
    result.status = RegistryStringValue::Status::Absent;
    return result;
  }
  if (openStatus != ERROR_SUCCESS) {
    return result;
  }
  for (int attempt = 0; attempt < 3; ++attempt) {
    DWORD type = 0;
    DWORD bytes = 0;
    const LONG sizeStatus = RegQueryValueExW(key, valueName, nullptr, &type, nullptr, &bytes);
    if (sizeStatus == ERROR_FILE_NOT_FOUND) {
      result.status = RegistryStringValue::Status::Absent;
      break;
    }
    if (sizeStatus != ERROR_SUCCESS || type != REG_SZ || bytes > 64 * 1024) {
      break;
    }
    std::vector<wchar_t> buffer(bytes / sizeof(wchar_t) + 1, L'\0');
    DWORD returnedBytes = bytes;
    const LONG readStatus = RegQueryValueExW(
        key, valueName, nullptr, &type, reinterpret_cast<BYTE *>(buffer.data()), &returnedBytes);
    if (readStatus == ERROR_MORE_DATA) {
      continue; // Value grew between the two queries; re-size and retry.
    }
    if (readStatus == ERROR_FILE_NOT_FOUND) {
      result.status = RegistryStringValue::Status::Absent;
      break;
    }
    if (readStatus != ERROR_SUCCESS || type != REG_SZ || returnedBytes > bytes) {
      break;
    }
    const wchar_t *const begin = buffer.data();
    const wchar_t *const end = begin + returnedBytes / sizeof(wchar_t);
    const wchar_t *const terminator = std::find(begin, end, L'\0');
    // Non-NUL data after the first terminator is a malformed REG_SZ;
    // refuse it instead of guessing which part the user meant.
    if (std::any_of(terminator, end, [](wchar_t ch) { return ch != L'\0'; })) {
      break;
    }
    result.value.assign(begin, terminator);
    result.status = RegistryStringValue::Status::Found;
    break;
  }
  RegCloseKey(key);
  return result;
}

RegistryStringValue ReadDefaultInputMethodOverride() noexcept {
  return ReadRegistryStringValue(L"Control Panel\\International\\User Profile",
                                 L"InputMethodOverride");
}

// Capture the previous override once for uninstall restore. Checked
// end to end: an existing capture (value or Absent marker) is kept, a
// capture that cannot be read or written-and-read-back returns false,
// and the caller then refuses to overwrite the user's override at
// all. The old code ignored every RegSetValueExW result and overwrote
// anyway, destroying the only copy of the previous value.
bool CapturePreviousOverride(const RegistryStringValue &current) noexcept {
  const RegistryStringValue captured =
      ReadRegistryStringValue(L"Software\\Suborno", kPreviousDefaultOverride);
  if (captured.status == RegistryStringValue::Status::Found) {
    return true; // Capture-once: the first previous value wins.
  }
  if (captured.status == RegistryStringValue::Status::Error) {
    return false;
  }
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Suborno", 0, nullptr, 0, KEY_READ | KEY_WRITE,
                      nullptr, &key, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  bool ok = false;
  DWORD absentType = 0;
  DWORD absentValue = 0;
  DWORD absentBytes = sizeof(absentValue);
  const LONG absentStatus =
      RegQueryValueExW(key, kPreviousDefaultOverrideAbsent, nullptr, &absentType,
                       reinterpret_cast<BYTE *>(&absentValue), &absentBytes);
  if (absentStatus == ERROR_SUCCESS) {
    ok = absentType == REG_DWORD && absentBytes == sizeof(absentValue) && absentValue != 0;
  } else if (absentStatus == ERROR_FILE_NOT_FOUND) {
    if (current.status == RegistryStringValue::Status::Absent || current.value.empty()) {
      const DWORD absent = 1;
      ok = RegSetValueExW(key, kPreviousDefaultOverrideAbsent, 0, REG_DWORD,
                          reinterpret_cast<const BYTE *>(&absent), sizeof(absent)) == ERROR_SUCCESS;
      if (ok) {
        DWORD readbackType = 0;
        DWORD readbackValue = 0;
        DWORD readbackBytes = sizeof(readbackValue);
        ok = RegQueryValueExW(key, kPreviousDefaultOverrideAbsent, nullptr, &readbackType,
                              reinterpret_cast<BYTE *>(&readbackValue),
                              &readbackBytes) == ERROR_SUCCESS &&
             readbackType == REG_DWORD && readbackBytes == sizeof(readbackValue) &&
             readbackValue == absent;
      }
    } else {
      ok = RegSetValueExW(key, kPreviousDefaultOverride, 0, REG_SZ,
                          reinterpret_cast<const BYTE *>(current.value.c_str()),
                          static_cast<DWORD>((current.value.size() + 1) * sizeof(wchar_t))) ==
           ERROR_SUCCESS;
      if (ok) {
        const RegistryStringValue readback =
            ReadRegistryStringValue(L"Software\\Suborno", kPreviousDefaultOverride);
        ok = readback.status == RegistryStringValue::Status::Found &&
             readback.value == current.value;
      }
    }
  }
  RegCloseKey(key);
  return ok;
}

} // namespace

// Product (install provision + explicit Top Bar select) sets the
// documented default-input-method override, capturing the previous
// value once for uninstall restore. Readback is the proof; a registry
// write success alone is not acceptance. An override that cannot be
// read, or whose previous value cannot be captured and read back, is
// never overwritten.
bool EnsureDefaultInputMethodOverride() noexcept {
  const RegistryStringValue current = ReadDefaultInputMethodOverride();
  if (current.status == RegistryStringValue::Status::Found &&
      _wcsicmp(current.value.c_str(), kSubornoOverrideTip) == 0) {
    return true;
  }
  if (current.status == RegistryStringValue::Status::Error || !CapturePreviousOverride(current)) {
    return false;
  }
  if (RegSetKeyValueW(HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile",
                      L"InputMethodOverride", REG_SZ, kSubornoOverrideTip,
                      static_cast<DWORD>((wcslen(kSubornoOverrideTip) + 1) * sizeof(wchar_t))) !=
      ERROR_SUCCESS) {
    return false;
  }
  const RegistryStringValue readback = ReadDefaultInputMethodOverride();
  return readback.status == RegistryStringValue::Status::Found &&
         _wcsicmp(readback.value.c_str(), kSubornoOverrideTip) == 0;
}

bool EnsureSubornoIsDefaultTip(bool explicitUserAction, bool forceReinstall) noexcept {
  // Language-switch latency (real-PC report): foreground/layout paths call
  // this on every focus change, and each call loaded input.dll and
  // enumerated every enabled layout/TIP. A non-explicit call shortly after
  // a verified-default result in this process can trust it; explicit user
  // action always re-verifies, and the window is short enough that an
  // external default change is picked up within seconds.
  static std::atomic<ULONGLONG> lastVerifiedDefaultTick{0};
  constexpr ULONGLONG kVerifiedDefaultCacheMs = 5000;
  if (!explicitUserAction) {
    const ULONGLONG last = lastVerifiedDefaultTick.load(std::memory_order_relaxed);
    if (last != 0 && GetTickCount64() - last < kVerifiedDefaultCacheMs) {
      return true;
    }
  }
  using LayoutOrTipFn = BOOL(WINAPI *)(LPCWSTR, DWORD);
  const HMODULE inputDll = LoadSystem32Library(L"input.dll");
  if (inputDll == nullptr) {
    RecordDefaultTipStep(DefaultTipStep::InputDllLoadFailed);
    return false;
  }
  const ComApartment com;
  if (!com.usable()) {
    RecordDefaultTipStep(DefaultTipStep::ComUnavailable);
    FreeLibrary(inputDll);
    return false;
  }
  const std::vector<LayoutOrTipProfile> profiles = EnabledLayoutOrTipProfiles(inputDll);
  if (profiles.empty()) {
    RecordDefaultTipStep(DefaultTipStep::EnumerationEmpty);
    FreeLibrary(inputDll);
    return false;
  }
  bool isDefault = SubornoIsAlreadyDefaultTip(profiles);
  if (!isDefault && !explicitUserAction) {
    // User-preference preservation: default selection is an installation
    // preference applied once per app-version generation (see
    // kDefaultTipConfiguredGeneration) or by an explicit user action
    // (layout/mode selection). When the marker already holds the current
    // generation, a later non-default state means the user deliberately
    // chose another input method; automatic startup / foreground
    // verification must not silently force Suborno back. A stale or
    // absent marker means this install has not applied its preference
    // yet, so repair proceeds once below.
    DWORD configured = 0;
    DWORD bytes = sizeof(configured);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"DefaultTipConfigured",
                     RRF_RT_REG_DWORD, nullptr, &configured, &bytes) == ERROR_SUCCESS &&
        configured == kDefaultTipConfiguredGeneration) {
      RecordDefaultTipStep(DefaultTipStep::MarkerRespected);
      FreeLibrary(inputDll);
      return false; // Respect the user's later choice; not an error to repair.
    }
  }
  // Explicit user action always runs InstallLayoutOrTip +
  // SetDefaultLayoutOrTip, even when enumeration already shows Suborno
  // as LOT_DEFAULT: on the CI runner that state coexisted with a fresh
  // thread starting on the US layout (type 0x2, LANGID 0x0409), so the
  // enumerated default alone is not proof the per-user input
  // configuration was actually applied. Re-running the documented
  // single-item install + set-default is idempotent. Automatic paths
  // keep the state-aware no-op above (no rewrite on focus changes, and
  // a deliberate later user default is respected via the marker).
  if (isDefault && !explicitUserAction && !forceReinstall) {
    // A failed/absent provision capture must be retried here: this
    // automatic path is what runs on every host startup/foreground
    // change, and returning without capture left uninstall with no
    // previous configuration to restore (CI 51693205779). Capture is
    // capture-once, so a present capture costs one registry query.
    if (PreviousCaptureMissing()) {
      AttemptPreviousCapture(profiles, VerifiedEnabledProfiles(profiles));
    }
    // Fast path (layout switch): enumeration already proves Suborno is
    // the default TIP, so reinstalling it and polling the asynchronous
    // readback only adds latency. Record the verified state exactly as
    // the slow path does below.
    const DWORD configured = kDefaultTipConfiguredGeneration;
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"DefaultTipConfigured", REG_DWORD,
                    &configured, sizeof(configured));
    // Deliberately no override rewrite here: this is
    // the automatic watcher/startup path, and rewriting the override
    // on every foreground change would silently undo a deliberate
    // later English/other InputMethodOverride choice. Only install
    // provision and explicit Top Bar select set the override.
    RecordDefaultTipStep(DefaultTipStep::Ok);
    lastVerifiedDefaultTick.store(GetTickCount64(), std::memory_order_relaxed);
    FreeLibrary(inputDll);
    return true;
  }
  if (!isDefault || explicitUserAction) {
    OutputDebugStringW(explicitUserAction
                           ? L"Suborno diagnostic: explicit default-TIP path; always "
                             L"InstallLayoutOrTip + SetDefaultLayoutOrTip.\n"
                           : L"Suborno diagnostic: automatic default-TIP repair.\n");
    // The verified-default state must be re-earned by the readback
    // below; otherwise a failed explicit re-install would still fall
    // through to step 0 (Ok) on the stale enumeration.
    isDefault = false;
    const std::optional<std::vector<LayoutOrTipProfile>> verified =
        VerifiedEnabledProfiles(profiles);
    const std::vector<LayoutOrTipProfile> verifiedProfiles =
        verified.has_value() ? *verified : std::vector<LayoutOrTipProfile>{};
    if (!verified.has_value() && !explicitUserAction) {
      RecordDefaultTipStep(DefaultTipStep::VerifiedProfilesFailed);
    } else {
      if (!verified.has_value()) {
        // Explicit path: preservation capture is best-effort (below);
        // an unverifiable enumeration must not block the documented
        // install/set-default the user explicitly asked for.
        OutputDebugStringW(L"Suborno diagnostic: verified-profile enumeration failed; "
                           L"explicit install/set-default continues.\n");
      }
      // Capture is best-effort bookkeeping for uninstall restore; it
      // must never gate the Mozc enable -> default sequence. Mozc does
      // not capture a complete configuration before installing/setting
      // its default, and its uninstall falls back to another enabled
      // keyboard when no previous default is known. Gating on capture
      // was the WordPad CI failure: step 6
      // (CaptureConfigurationFailed) aborted before InstallLayoutOrTip
      // ever ran, so Suborno never became default. Preservation of
      // every verified item is still checked after the rewrite below.
      // Capture unconditionally (capture-once inside): LOT_DEFAULT is
      // per-language, so the sole bn-BD TIP reports default even while
      // en-US owns the session, and gating capture on
      // !SubornoIsAlreadyDefaultTip meant the previous configuration
      // was never captured on a fresh install (CI 51689214262:
      // PreviousInputConfiguration absent, uninstall restore 1627,
      // TIP left in the language list).
      AttemptPreviousCapture(profiles, verified);
      const auto installLayoutOrTip = ResolveProc<LayoutOrTipFn>(inputDll, "InstallLayoutOrTip");
      const auto setDefaultLayoutOrTip =
          ResolveProc<LayoutOrTipFn>(inputDll, "SetDefaultLayoutOrTip");
      std::array<wchar_t, 64> clsidText{};
      std::array<wchar_t, 64> profileText{};
      std::array<wchar_t, 160> tip{};
      int written = 0;
      if (installLayoutOrTip == nullptr || setDefaultLayoutOrTip == nullptr) {
        RecordDefaultTipStep(DefaultTipStep::ProcAddressFailed);
      } else if (StringFromGUID2(SubornoTSFCLSID, clsidText.data(),
                                 static_cast<int>(clsidText.size())) <= 0 ||
                 StringFromGUID2(GuidProfileSuborno, profileText.data(),
                                 static_cast<int>(profileText.size())) <= 0 ||
                 (written = _snwprintf_s(tip.data(), tip.size(), _TRUNCATE, L"0x%04X:%s%s",
                                         TEXTSERVICE_LANGID, clsidText.data(),
                                         profileText.data())) <= 0) {
        RecordDefaultTipStep(DefaultTipStep::GuidFormatFailed);
      } else if ((RecordDefaultTipStep(DefaultTipStep::InstallStarted),
                  installLayoutOrTip(tip.data(), 0)) == FALSE) {
        // Single-item install (the Mozc sequence): passing a rebuilt
        // complete list lets one unformattable or stale enumerated item
        // fail the whole call on consumer Windows, which is exactly the
        // state the real PC was in (profile enabled, US default, marker
        // absent, yet no repair). Installing only the Suborno item is
        // idempotent and leaves every other item untouched; preservation
        // is verified below and any dropped item is re-installed
        // individually before the default is re-confirmed.
        RecordDefaultTipStep(DefaultTipStep::InstallFailed);
      } else if ((RecordDefaultTipStep(DefaultTipStep::SetDefaultStarted),
                  setDefaultLayoutOrTip(tip.data(), 0)) == FALSE) {
        RecordDefaultTipStep(DefaultTipStep::SetDefaultFailed);
      } else {
        const auto droppedItems =
            [&verifiedProfiles](const std::vector<LayoutOrTipProfile> &after) {
              std::vector<LayoutOrTipProfile> dropped;
              for (const LayoutOrTipProfile &before : verifiedProfiles) {
                bool present = false;
                for (const LayoutOrTipProfile &now : after) {
                  if (SameLayoutOrTipItem(before, now) && (now.dwFlags & kLotDisabled) == 0) {
                    present = true;
                    break;
                  }
                }
                if (!present) {
                  dropped.push_back(before);
                }
              }
              return dropped;
            };
        // Independent readback: an InstallLayoutOrTip TRUE alone is not
        // acceptance. The LOT_DEFAULT entry must be the exact Suborno
        // identity and every verified item must still be present.
        // Input-configuration changes are applied asynchronously (TSF
        // coalesces refreshes across processes -- the behaviour Keyman's
        // layout-registration notes warn about), so a single immediate
        // enumeration can still show the previous default even though
        // SetDefaultLayoutOrTip returned TRUE. Poll the readback for a
        // bounded window instead of declaring failure on the first stale
        // snapshot; dropped items are re-installed once, then polling
        // continues. This is the WordPad CI failure: the explicit
        // activator surfaced ERROR_INVALID_STATE (0x8007139F) because
        // this readback raced the asynchronous refresh.
        bool reinstalledDropped = false;
        std::vector<LayoutOrTipProfile> after;
        std::vector<LayoutOrTipProfile> dropped;
        for (int attempt = 0; attempt < 250; ++attempt) {
          after = EnabledLayoutOrTipProfiles(inputDll);
          dropped = droppedItems(after);
          if (!dropped.empty() && !reinstalledDropped) {
            reinstalledDropped = true;
            for (const LayoutOrTipProfile &item : dropped) {
              const std::wstring itemText = FormatLayoutOrTipItem(item);
              if (!itemText.empty()) {
                installLayoutOrTip(itemText.c_str(), 0);
              }
            }
            setDefaultLayoutOrTip(tip.data(), 0);
            continue;
          }
          if (dropped.empty() && SubornoIsAlreadyDefaultTip(after)) {
            break;
          }
          Sleep(20);
        }
        if (!dropped.empty()) {
          RecordDefaultTipStep(DefaultTipStep::PreservationFailed);
        } else if (!SubornoIsAlreadyDefaultTip(after)) {
          RecordDefaultTipStep(DefaultTipStep::ReadbackNotDefault);
        } else {
          isDefault = true;
        }
      }
    }
  }
  // SetDefaultLayoutOrTip can fail on a fresh runner while the profile
  // is enabled; the documented override is the product default proof,
  // so explicit/install paths still set+readback it even when the
  // enumeration readback has not caught up (isDefault false).
  if ((isDefault || explicitUserAction || forceReinstall) && !EnsureDefaultInputMethodOverride()) {
    RecordDefaultTipStep(DefaultTipStep::ReadbackNotDefault);
    isDefault = false;
  }
  if (isDefault) {
    // Record the current generation even when Suborno was already the
    // default, so a deliberate later user choice in this version is
    // respected by the automatic paths above.
    const DWORD configured = kDefaultTipConfiguredGeneration;
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"DefaultTipConfigured", REG_DWORD,
                    &configured, sizeof(configured));
    RecordDefaultTipStep(DefaultTipStep::Ok);
    lastVerifiedDefaultTick.store(GetTickCount64(), std::memory_order_relaxed);
  } else {
    lastVerifiedDefaultTick.store(0, std::memory_order_relaxed);
  }
  FreeLibrary(inputDll);
  return isDefault;
}

namespace {

bool IsRegularFile(const std::wstring &path) noexcept {
  const DWORD attrs = GetFileAttributesW(path.c_str());
  return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::optional<std::wstring> KnownFolder(int csidl) {
  std::array<wchar_t, MAX_PATH> buffer{};
  if (FAILED(SHGetFolderPathW(nullptr, csidl, nullptr, 0, buffer.data()))) {
    return std::nullopt;
  }
  return std::wstring(buffer.data());
}

} // namespace

// {7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}
const CLSID SubornoTSFCLSID = {.Data1 = 0x7e4a2d19,
                               .Data2 = 0x5b3c,
                               .Data3 = 0x489f,
                               .Data4 = {0x9a, 0x14, 0xc2, 0xe8, 0xf1, 0xa0, 0x7b, 0x32}};

// {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501} — the single registered profile.
const GUID GuidProfileSuborno = FamilyGuid(0x01);
// Legacy per-layout profiles (...E502-...E505): cleanup only, never
// registered or activated. See Register.cpp.
const GUID GuidProfileAvroPhonetic = FamilyGuid(0x02);
const GUID GuidProfileKhipro = FamilyGuid(0x03);
const GUID GuidProfileNational = FamilyGuid(0x04);
const GUID GuidProfileProbhat = FamilyGuid(0x05);
const GUID GuidToggleImePreserveKey = FamilyGuid(0x10);
const GUID GuidLangBarIMEMode = FamilyGuid(0x11);
const GUID GuidDisplayAttributeInput = FamilyGuid(0x12);
const GUID GuidDisplayAttributeConverted = FamilyGuid(0x13);

namespace {

// Hybrid activation verification: after ActivateProfile, read the active
// keyboard TIP back with GetActiveProfile and require the exact Suborno
// identity (type, LANGID 0x0845, CLSID, single profile GUID). A successful
// ActivateProfile HRESULT alone is not treated as proof that Suborno is
// the active profile.
bool IsSubornoIdentity(const TF_INPUTPROCESSORPROFILE &active) noexcept {
  // Exact identity plus TF_IPP_FLAG_ACTIVE | TF_IPP_FLAG_ENABLED: a merely
  // registered profile is not the active one.
  // profile is not the active one. GetActiveProfile reports the calling
  // thread's active profile, so this verifies this thread only; another
  // application's thread is proven by typing readback in that application,
  // never by querying from a controller/installer process.
  return active.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
         active.langid == TEXTSERVICE_LANGID && IsEqualCLSID(active.clsid, SubornoTSFCLSID) &&
         IsEqualGUID(active.guidProfile, GuidProfileSuborno) &&
         (active.dwFlags & (TF_IPP_FLAG_ACTIVE | TF_IPP_FLAG_ENABLED)) ==
             (TF_IPP_FLAG_ACTIVE | TF_IPP_FLAG_ENABLED);
}

bool ActiveProfileIsSuborno(ITfInputProcessorProfileMgr *manager) noexcept {
  TF_INPUTPROCESSORPROFILE active{};
  return manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &active) == S_OK &&
         IsSubornoIdentity(active);
}

// Per-user enablement is separate from machine registration and from the
// default-item choice: a registered profile that is not enabled for the
// logged-in user can never become that user's default or active TIP.
// IsEnabledLanguageProfile/EnableLanguageProfile are the documented
// ITfInputProcessorProfiles entry points for this state.
enum class ProfileEnabledEvidence {
  Enabled,
  Disabled,
  QueryFailed,
};

// Read-only enablement evidence for this user. QueryFailed is kept
// distinct from Disabled: self-provision must not treat a COM/TSF
// query failure as proof the profile is disabled, and must not treat
// either as proof it was provisioned.
ProfileEnabledEvidence QuerySubornoProfileEnabledForUser() noexcept {
  ITfInputProcessorProfiles *profiles = nullptr;
  const HRESULT hr =
      CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITfInputProcessorProfiles, reinterpret_cast<void **>(&profiles));
  if (FAILED(hr) || profiles == nullptr) {
    return ProfileEnabledEvidence::QueryFailed;
  }
  BOOL enabled = FALSE;
  const HRESULT result = profiles->IsEnabledLanguageProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID,
                                                            GuidProfileSuborno, &enabled);
  profiles->Release();
  if (FAILED(result)) {
    return ProfileEnabledEvidence::QueryFailed;
  }
  return enabled != FALSE ? ProfileEnabledEvidence::Enabled : ProfileEnabledEvidence::Disabled;
}

bool EnsureSubornoProfileEnabledForUser() noexcept {
  ITfInputProcessorProfiles *profiles = nullptr;
  const HRESULT hr =
      CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITfInputProcessorProfiles, reinterpret_cast<void **>(&profiles));
  if (FAILED(hr) || profiles == nullptr) {
    return false;
  }
  BOOL enabled = FALSE;
  HRESULT result = profiles->IsEnabledLanguageProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID,
                                                      GuidProfileSuborno, &enabled);
  if (SUCCEEDED(result) && enabled == FALSE) {
    result = profiles->EnableLanguageProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID,
                                             GuidProfileSuborno, TRUE);
    if (SUCCEEDED(result)) {
      result = profiles->IsEnabledLanguageProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID,
                                                  GuidProfileSuborno, &enabled);
    }
  }
  profiles->Release();
  return SUCCEEDED(result) && enabled != FALSE;
}

// ActivateProfile with TF_IPPMF_FORSESSION (kActivateFlags), then verify
// with GetActiveProfile. One retry covers a transient race with another
// input-method switch; a still-mismatched active profile is reported as
// failure instead of being claimed as activated.

// P0 diagnostic: the actual ActivateProfile call, logged separately so
// ActivateLayoutProfile timing is never mistaken for session activation.
void LogActivateProfileCall(DWORD flags, HRESULT hr, int attempt) noexcept {
  std::array<wchar_t, 256> message{};
  _snwprintf_s(message.data(), message.size(), _TRUNCATE,
               L"Suborno P0DIAG ActivateProfile attempt=%d flags=0x%08lX langid=0x%04X "
               L"hr=0x%08lX sOk=%d pid=%lu tid=%lu tick=%llu\n",
               attempt, static_cast<unsigned long>(flags), TEXTSERVICE_LANGID,
               static_cast<unsigned long>(hr), hr == S_OK ? 1 : 0,
               static_cast<unsigned long>(GetCurrentProcessId()),
               static_cast<unsigned long>(GetCurrentThreadId()),
               static_cast<unsigned long long>(GetTickCount64()));
  OutputDebugStringW(message.data());
}

// Switch the calling thread's current input language to 0x0845 before
// ActivateProfile (see Globals.h). Logged with the language before and
// after, so a CI/PC trace shows whether the thread actually left
// English (0x0409) or ChangeCurrentLanguage itself failed.
HRESULT ChangeCurrentLanguageToSubornoImpl() noexcept {
  const ComApartment com;
  if (!com.usable()) {
    std::array<wchar_t, 192> message{};
    _snwprintf_s(message.data(), message.size(), _TRUNCATE,
                 L"Suborno P0DIAG ChangeCurrentLanguage langid=0x%04X hr=0x%08lX "
                 L"(COM apartment unavailable) pid=%lu tid=%lu tick=%llu\n",
                 TEXTSERVICE_LANGID, static_cast<unsigned long>(com.result()),
                 static_cast<unsigned long>(GetCurrentProcessId()),
                 static_cast<unsigned long>(GetCurrentThreadId()),
                 static_cast<unsigned long long>(GetTickCount64()));
    OutputDebugStringW(message.data());
    return com.result();
  }
  ITfInputProcessorProfiles *profiles = nullptr;
  HRESULT hr =
      CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITfInputProcessorProfiles, reinterpret_cast<void **>(&profiles));
  LANGID before = 0;
  LANGID after = 0;
  HRESULT beforeHr = E_UNEXPECTED;
  HRESULT afterHr = E_UNEXPECTED;
  if (SUCCEEDED(hr) && profiles != nullptr) {
    beforeHr = profiles->GetCurrentLanguage(&before);
    hr = profiles->ChangeCurrentLanguage(TEXTSERVICE_LANGID);
    afterHr = profiles->GetCurrentLanguage(&after);
    profiles->Release();
  } else if (SUCCEEDED(hr)) {
    hr = E_UNEXPECTED;
  }
  const DWORD languageHr = static_cast<DWORD>(hr);
  RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"ChangeLanguageLastHr", REG_DWORD,
                  &languageHr, sizeof(languageHr));
  const DWORD languageAfter = after;
  RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"ChangeLanguageAfter", REG_DWORD,
                  &languageAfter, sizeof(languageAfter));
  std::array<wchar_t, 320> message{};
  _snwprintf_s(message.data(), message.size(), _TRUNCATE,
               L"Suborno P0DIAG ChangeCurrentLanguage langid=0x%04X hr=0x%08lX "
               L"before=0x%04X beforeHr=0x%08lX after=0x%04X afterHr=0x%08lX "
               L"pid=%lu tid=%lu tick=%llu\n",
               TEXTSERVICE_LANGID, static_cast<unsigned long>(hr), before,
               static_cast<unsigned long>(beforeHr), after, static_cast<unsigned long>(afterHr),
               static_cast<unsigned long>(GetCurrentProcessId()),
               static_cast<unsigned long>(GetCurrentThreadId()),
               static_cast<unsigned long long>(GetTickCount64()));
  OutputDebugStringW(message.data());
  return hr;
}

// Unified activation for every path (explicit Top Bar select, toggle-on,
// whole-desktop recovery, install moment, foreground watcher): no
// WM_INPUTLANGCHANGEREQUEST at all. That message carries an HKL, not a
// TIP GUID, so it selects a keyboard layout rather than this text
// service, and a request processed by the target thread after
// ActivateProfile can deactivate the TIP (CI #1187 Deactivate 2 ms after
// ActivateEx; CI #1189/#1190 physical Top Bar Notepad ActivateEx then
// Deactivate ~520-530 ms later). The no-request watcher path passed the
// CI #1189 one-select session leg (Notepad -> VS Code -> Chrome -> Edge
// -> both Windows Terminal windows), so explicit selection now uses
// exactly that mechanism instead of a second, divergent one.
// ChangeCurrentLanguage below switches only the calling thread;
// ActivateProfile FORPROCESS|FORSESSION is the session switch, and
// GetActiveProfile verification is controller-thread evidence only --
// target proof is the target process's ActivateEx + exact readback.
HRESULT ActivateSubornoProfileAndVerify(ITfInputProcessorProfileMgr *manager) noexcept {
  // Green-baseline sequence (23fe74a, CI run 51522497486 4/4): switch
  // the calling thread to 0x0845, ActivateProfile
  // FORPROCESS|FORSESSION only, GetActiveProfile verification, one
  // identical retry. DONTCARE / ENABLEPROFILE / ActivateLanguageProfile
  // fallbacks and a fresh-process retry were each tried against the
  // install-provision E_FAIL and falsified (CI runs 51670264657,
  // 51670707871, 51671120750: every attempt E_FAIL/E_INVALIDARG in the
  // provision thread, while DefaultTipLastResult=0). The provision
  // thread simply cannot session-activate; see
  // ProvisionSubornoForInstall for how install handles that honestly.
  const auto attemptActivation = [manager](int attempt) noexcept {
    const HRESULT languageHr = ChangeCurrentLanguageToSubornoImpl();
    if (FAILED(languageHr)) {
      OutputDebugStringW(L"Suborno diagnostic: ChangeCurrentLanguage(0x0845) failed; "
                         L"continuing to ActivateProfile, verification decides.\n");
    }
    const HRESULT hr =
        manager->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID, SubornoTSFCLSID,
                                 GuidProfileSuborno, nullptr, kActivateFlags);
    LogActivateProfileCall(kActivateFlags, hr, attempt);
    const DWORD activateHr = static_cast<DWORD>(hr);
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"ActivateProfileLastHr", REG_DWORD,
                    &activateHr, sizeof(activateHr));
    return hr;
  };
  HRESULT hr = attemptActivation(1);
  if (FAILED(hr)) {
    return hr;
  }
  if (ActiveProfileIsSuborno(manager)) {
    return S_OK;
  }
  hr = attemptActivation(2);
  if (FAILED(hr)) {
    return hr;
  }
  return ActiveProfileIsSuborno(manager) ? S_OK : HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
}

} // namespace

HRESULT ChangeCurrentLanguageToSuborno() noexcept {
  return ChangeCurrentLanguageToSubornoImpl();
}

ActiveProfileDiagnosis DiagnoseActiveKeyboardProfile() noexcept {
  const ComApartment com;
  if (!com.usable()) {
    return ActiveProfileDiagnosis::QueryFailed;
  }
  ProfileMgrPtr manager;
  if (FAILED(CreateProfileMgr(manager))) {
    return ActiveProfileDiagnosis::QueryFailed;
  }
  TF_INPUTPROCESSORPROFILE active{};
  const HRESULT hr = manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &active);
  if (hr == S_FALSE) {
    OutputDebugStringW(L"Suborno diagnostic: no active keyboard profile (S_FALSE).\n");
    return ActiveProfileDiagnosis::NoActiveProfile;
  }
  if (hr != S_OK) {
    OutputDebugStringW(L"Suborno diagnostic: GetActiveProfile query failed.\n");
    return ActiveProfileDiagnosis::QueryFailed;
  }
  if (IsSubornoIdentity(active)) {
    OutputDebugStringW(L"Suborno diagnostic: Suborno TIP is the active profile.\n");
    return ActiveProfileDiagnosis::SubornoActive;
  }
  // Case A of the final directive: another profile (typically the US
  // keyboard) owns this thread, so Roman output is a Windows TIP
  // selection/default problem, not an internal layout problem.
  std::array<wchar_t, 64> clsidText{};
  std::array<wchar_t, 64> profileText{};
  StringFromGUID2(active.clsid, clsidText.data(), static_cast<int>(clsidText.size()));
  StringFromGUID2(active.guidProfile, profileText.data(), static_cast<int>(profileText.size()));
  std::array<wchar_t, 256> message{};
  _snwprintf_s(message.data(), message.size(), _TRUNCATE,
               L"Suborno diagnostic: other profile active (type=%lu "
               L"langid=0x%04X clsid=%s "
               L"profile=%s flags=0x%08lX).\n",
               active.dwProfileType, active.langid, clsidText.data(), profileText.data(),
               active.dwFlags);
  OutputDebugStringW(message.data());
  return ActiveProfileDiagnosis::OtherProfileActive;
}

HRESULT ActivateLayoutProfile(suborno::engine::LayoutId /*layout*/,
                              bool requestForegroundActivation, bool /*refreshIfAlreadyActive*/,
                              bool explicitUserAction) noexcept {
  const ULONGLONG startedAt = GetTickCount64();
  // Single-profile design: every internal layout uses GuidProfileSuborno.
  // The layout argument is kept for call-site clarity; TSF instances reload
  // the selected layout from HKCU on focus, on registry change, and before
  // each keystroke, so a layout switch never cycles the profile.
  const ComApartment com;
  if (!com.usable()) {
    return com.result();
  }

  ProfileMgrPtr manager;
  HRESULT hr = CreateProfileMgr(manager);
  if (FAILED(hr)) {
    return hr;
  }

  if (!requestForegroundActivation) {
    // Bangla mode off: diagnose only, never pull the foreground app away
    // from its current input method and never rewrite the default item.
    return DiagnoseActiveKeyboardProfile() == ActiveProfileDiagnosis::QueryFailed
               ? HRESULT_FROM_WIN32(ERROR_INVALID_STATE)
               : S_OK;
  }

  // Final directive sequence: per-user enablement first, then the default
  // item (state-aware no-op when Suborno already is the default, so the
  // user's whole input configuration is not rewritten on focus changes).
  // TF_IPPMF_FORSESSION runs here only for an explicit user action
  // (Top Bar layout/mode selection, below). The foreground watcher uses
  // ActivateSubornoForForegroundApp below, and the install-moment
  // session activation is the other exception, once per install.
  // OtherProfileActive is NOT
  // automatically a failure -- the user may intentionally have selected
  // another input method. Global session activation exists only as the
  // separate explicit command below.
  const bool enabledForUser = EnsureSubornoProfileEnabledForUser();
  const bool defaultTipReady = EnsureSubornoIsDefaultTip(explicitUserAction);
  {
    std::array<wchar_t, 160> timing{};
    _snwprintf_s(timing.data(), timing.size(), _TRUNCATE,
                 L"Suborno timing: ActivateLayoutProfile explicit=%d took %llu ms.\n",
                 explicitUserAction ? 1 : 0,
                 static_cast<unsigned long long>(GetTickCount64() - startedAt));
    OutputDebugStringW(timing.data());
  }
  if (!enabledForUser) {
    return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
  }
  // A non-default state on this automatic path may be the user's
  // deliberate later choice, which is respected instead of reported as a
  // failure. An explicit user action (layout/mode selection) is different:
  // the user asked for Suborno, so a default that could not be ensured is
  // a real failure and must not be hidden behind S_OK.
  if (explicitUserAction && !defaultTipReady) {
    return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
  }
  if (explicitUserAction) {
    // Explicit Top Bar layout/mode selection must also activate the
    // 0x0845 profile for the session, not only repair the default.
    // Proven on the user PC (2026-12-23): with the profile under
    // 0x0845, clicking the Top Bar menu (a separate process/thread on
    // the English layout) deactivated Suborno in Notepad -- UNADVISE,
    // INACTIVE, then the US layout became active and typing was Roman
    // -- because this path never re-activated the profile. Under the
    // old 0x0409 registration Suborno shared the English language, so
    // the missing activation was hidden. The foreground watcher repeats
    // session activation for each newly foreground app while Bangla
    // mode remains on; English/mode-off disables that watcher path.
    return ActivateSubornoProfileAndVerify(manager.get());
  }
  return S_OK;
}

HRESULT ActivateSubornoForWholeDesktopExplicitly() noexcept {
  // Explicit global recovery only (see Globals.h): FORSESSION affects
  // every thread on the current desktop and may replace other
  // applications' active input method.
  const ComApartment com;
  if (!com.usable()) {
    return com.result();
  }
  ProfileMgrPtr manager;
  const HRESULT hr = CreateProfileMgr(manager);
  if (FAILED(hr)) {
    return hr;
  }
  if (!EnsureSubornoProfileEnabledForUser() || !EnsureSubornoIsDefaultTip(true, true)) {
    return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
  }
  return ActivateSubornoProfileAndVerify(manager.get());
}

HRESULT ProvisionSubornoForInstall() noexcept {
  // Install provision gate = per-user enablement + verified default
  // (InstallLayoutOrTip/SetDefaultLayoutOrTip readback + override,
  // DefaultTipLastResult step 0). Session activation is attempted and
  // its HRESULT recorded, but it does not gate: in the silent
  // provision thread ChangeCurrentLanguage/ActivateProfile return
  // E_FAIL even with the default verified (CI evidence above), and the
  // green baseline 23fe74a passed 4/4 with this same activation
  // because the [Run] entry ignored the provision exit code. The
  // batch installer change to gate Setup success on that exit code
  // therefore broke install without any typing regression. The
  // session switch itself is owned by the first user-context host
  // startup (InstallSessionActivationPending, re-armed by Setup on
  // every install) and by explicit Top Bar selection, where the same
  // activation sequence is proven by the typing E2E legs.
  const ComApartment com;
  if (!com.usable()) {
    return com.result();
  }
  ProfileMgrPtr manager;
  const HRESULT hr = CreateProfileMgr(manager);
  if (FAILED(hr)) {
    return hr;
  }
  if (!EnsureSubornoProfileEnabledForUser() || !EnsureSubornoIsDefaultTip(true, true)) {
    return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
  }
  const HRESULT activationHr = ActivateSubornoProfileAndVerify(manager.get());
  const DWORD recorded = static_cast<DWORD>(activationHr);
  RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"ProvisionActivationHr", REG_DWORD,
                  &recorded, sizeof(recorded));
  if (FAILED(activationHr)) {
    OutputDebugStringW(L"Suborno diagnostic: provision session activation deferred to host "
                       L"startup; enable+default verified.\n");
  }
  return S_OK;
}

HRESULT DeactivateSubornoProfileForSession() noexcept {
  const ComApartment com;
  if (!com.usable()) {
    return com.result();
  }
  ProfileMgrPtr manager;
  const HRESULT hr = CreateProfileMgr(manager);
  if (FAILED(hr)) {
    return hr;
  }
  return manager->DeactivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID,
                                    SubornoTSFCLSID, GuidProfileSuborno, nullptr, kActivateFlags);
}

HRESULT ActivateSubornoForForegroundApp(bool banglaModeEnabled) noexcept {
  if (!banglaModeEnabled) {
    return S_FALSE;
  }
  const ComApartment com;
  if (!com.usable()) {
    return com.result();
  }
  ProfileMgrPtr manager;
  const HRESULT hr = CreateProfileMgr(manager);
  if (FAILED(hr)) {
    return hr;
  }
  if (!EnsureSubornoProfileEnabledForUser()) {
    return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
  }
  // Keep the persistent default verified without rewriting it on every
  // app switch. A respected deliberate default (marker) does not block
  // the Bangla-mode foreground activation the user selected in Suborno.
  (void)EnsureSubornoIsDefaultTip(false);
  // The target app is already foreground and this host stays hidden /
  // no-activate. Do not wait for its HKL to report 0x0845: a TIP may
  // keep reporting the US HKL even after ActivateEx, and blocking the
  // host UI thread here would delay the activation itself. Do not post
  // WM_INPUTLANGCHANGEREQUEST either: it is asynchronous, and when the
  // target thread processes it after ActivateProfile it switches that
  // thread to the Bangla keyboard layout and deactivates the TIP
  // (CI #1187 Deactivate 2 ms after ActivateEx; CI #1188 second
  // Windows Terminal window typed Roman). Hidden FORSESSION
  // ActivateProfile while the app is foreground, with no language
  // request, passed the CI #1189 one-select session leg (Notepad ->
  // VS Code -> Chrome -> Edge -> both Windows Terminal windows);
  // the language request alone was falsified in CI #1177.
  return ActivateSubornoProfileAndVerify(manager.get());
}

HRESULT ActivateSubornoSessionOnceAtInstall(bool banglaModeEnabled) noexcept {
  // Mozc install sequence (enable -> default -> session activation),
  // applied once per install from the first user-context Suborno.exe
  // startup after that install -- never from the elevated installer,
  // layout selection, mode switching, ordinary startup, or foreground
  // handling. The installer re-arms InstallSessionActivationPending on
  // every install, including a same-version reinstall: the version
  // generation alone cannot be the gate, because GetActiveProfile
  // verifies only this thread, so a consumed generation marker proved
  // nothing about Explorer or any other app thread (the real-PC
  // regression: marker 0x10008, default verified, mode on, yet rename
  // and text files typed Roman and no later same-version setup ever
  // retried). Without a pending install request, a matching generation
  // marker means a later deliberate Win+Space choice is respected.
  DWORD pending = 0;
  DWORD pendingBytes = sizeof(pending);
  const bool installPending =
      RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"InstallSessionActivationPending",
                   RRF_RT_REG_DWORD, nullptr, &pending, &pendingBytes) == ERROR_SUCCESS &&
      pending != 0;
  if (!banglaModeEnabled) {
    OutputDebugStringW(L"Suborno diagnostic: install session activation skipped, "
                       L"Bangla mode is off; pending request not consumed.\n");
    return S_FALSE;
  }
  DWORD activated = 0;
  DWORD bytes = sizeof(activated);
  if (!installPending &&
      RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"SessionActivatedGeneration",
                   RRF_RT_REG_DWORD, nullptr, &activated, &bytes) == ERROR_SUCCESS &&
      activated == kDefaultTipConfiguredGeneration) {
    return S_FALSE; // No new install; respect later choices.
  }
  const ComApartment com;
  if (!com.usable()) {
    RecordDefaultTipStep(DefaultTipStep::SessionActivationFailed);
    return com.result();
  }
  ProfileMgrPtr manager;
  const HRESULT hr = CreateProfileMgr(manager);
  if (FAILED(hr)) {
    RecordDefaultTipStep(DefaultTipStep::SessionActivationFailed);
    return hr;
  }
  // Enable, then default (non-explicit: a same-version deliberate user
  // default is respected and session activation does not run), then the
  // one session activation. Default verification must succeed first.
  if (!EnsureSubornoProfileEnabledForUser() || !EnsureSubornoIsDefaultTip(false)) {
    OutputDebugStringW(L"Suborno diagnostic: install session activation not run; "
                       L"enable/default verification did not succeed (see "
                       L"DefaultTipLastResult).\n");
    if (installPending) {
      // A deliberate same-version US default (step 4) is a user choice,
      // not a failure to retry on every startup: consume the install
      // request so ordinary startups stay quiet. Any other step keeps
      // the request pending for the next startup.
      DWORD step = 0;
      DWORD stepBytes = sizeof(step);
      if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"DefaultTipLastResult",
                       RRF_RT_REG_DWORD, nullptr, &step, &stepBytes) == ERROR_SUCCESS &&
          step == static_cast<DWORD>(DefaultTipStep::MarkerRespected)) {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno",
                           L"InstallSessionActivationPending");
      }
    }
    return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
  }
  const HRESULT activation = ActivateSubornoProfileAndVerify(manager.get());
  if (FAILED(activation)) {
    RecordDefaultTipStep(DefaultTipStep::SessionActivationFailed);
    return activation;
  }
  const DWORD generation = kDefaultTipConfiguredGeneration;
  RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"SessionActivatedGeneration", REG_DWORD,
                  &generation, sizeof(generation));
  RegDeleteKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"InstallSessionActivationPending");
  RecordDefaultTipStep(DefaultTipStep::Ok);
  OutputDebugStringW(L"Suborno diagnostic: install session activation completed for "
                     L"this install; pending request consumed.\n");
  return S_OK;
}

namespace {
void RecordSelfProvisionEvidence(const wchar_t *stage, bool banglaModeEnabled) noexcept {
  const std::wstring evidence =
      std::wstring(L"stage=") + stage + L" banglaMode=" + (banglaModeEnabled ? L"1" : L"0");
  RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"SelfProvisionEvidence", REG_SZ,
                  evidence.c_str(), static_cast<DWORD>((evidence.size() + 1) * sizeof(wchar_t)));
}
} // namespace

HRESULT SelfProvisionInputForCurrentUserIfNeeded(bool banglaModeEnabled) noexcept {
  // Evidence first, in this user's own HKCU/TSF state (see Globals.h):
  // the generation marker alone proved nothing on the real PC (marker
  // consumed, Explorer still Roman), and profile enablement alone does
  // not prove the default was ever provisioned for this account. Both
  // must hold before startup stands down.
  DWORD configured = 0;
  DWORD configuredBytes = sizeof(configured);
  const bool markerCurrent =
      RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"DefaultTipConfigured",
                   RRF_RT_REG_DWORD, nullptr, &configured, &configuredBytes) == ERROR_SUCCESS &&
      configured == kDefaultTipConfiguredGeneration;
  const ComApartment com;
  if (!com.usable()) {
    return com.result();
  }
  const ProfileEnabledEvidence evidence = QuerySubornoProfileEnabledForUser();
  if (markerCurrent && evidence == ProfileEnabledEvidence::Enabled) {
    RecordSelfProvisionEvidence(L"already-provisioned", banglaModeEnabled);
    return S_FALSE; // Already provisioned; deliberate choices stand.
  }
  if (!banglaModeEnabled && evidence == ProfileEnabledEvidence::Enabled) {
    // English mode with the profile already available: nothing to do,
    // and no attempt-cap budget spent, so English-mode startups can
    // never exhaust the cap before Bangla is chosen.
    RecordSelfProvisionEvidence(L"english-mode-enabled", banglaModeEnabled);
    return S_FALSE;
  }

  // Bounded attempts per generation, persisted before the attempt so a
  // crash/hang inside provisioning still counts. The cap stops a
  // permanently failing first-run provision from repeating the heavy
  // InstallLayoutOrTip + readback poll on every sign-in; explicit Top
  // Bar layout/mode selection is the uncapped user-driven repair, and
  // a newer generation resets the counter.
  constexpr DWORD kMaxSelfProvisionAttempts = 3;
  DWORD attemptGeneration = 0;
  DWORD attemptGenerationBytes = sizeof(attemptGeneration);
  const bool attemptGenerationCurrent =
      RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"SelfProvisionGeneration",
                   RRF_RT_REG_DWORD, nullptr, &attemptGeneration,
                   &attemptGenerationBytes) == ERROR_SUCCESS &&
      attemptGeneration == kDefaultTipConfiguredGeneration;
  DWORD attempts = 0;
  if (attemptGenerationCurrent) {
    DWORD attemptsBytes = sizeof(attempts);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"SelfProvisionAttempts",
                     RRF_RT_REG_DWORD, nullptr, &attempts, &attemptsBytes) != ERROR_SUCCESS) {
      attempts = 0;
    }
  }
  if (attempts >= kMaxSelfProvisionAttempts) {
    OutputDebugStringW(L"Suborno diagnostic: first-run self-provision attempt cap "
                       L"reached for this generation; explicit layout/mode selection "
                       L"remains the repair path.\n");
    RecordSelfProvisionEvidence(L"attempt-cap", banglaModeEnabled);
    return HRESULT_FROM_WIN32(ERROR_RETRY);
  }
  const DWORD generation = kDefaultTipConfiguredGeneration;
  const DWORD nextAttempts = attempts + 1;
  if (RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"SelfProvisionGeneration",
                      REG_DWORD, &generation, sizeof(generation)) != ERROR_SUCCESS ||
      RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"SelfProvisionAttempts", REG_DWORD,
                      &nextAttempts, sizeof(nextAttempts)) != ERROR_SUCCESS) {
    // Without a persisted counter the loop bound cannot be honoured;
    // fail this startup attempt instead of provisioning unbounded.
    OutputDebugStringW(L"Suborno diagnostic: first-run self-provision attempt "
                       L"counter could not be persisted; not attempting.\n");
    return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
  }

  if (!banglaModeEnabled) {
    // Deliberate English / StartAs=English: make the profile available
    // for Win+Space, but never set the default, never activate, and
    // never write DefaultTipConfigured -- that marker would make a
    // later Bangla start respect the English default as if this user
    // had already been provisioned.
    if (!EnsureSubornoProfileEnabledForUser()) {
      OutputDebugStringW(L"Suborno diagnostic: first-run self-provision could not "
                         L"enable the profile for this user (English mode kept).\n");
      return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
    }
    OutputDebugStringW(L"Suborno diagnostic: first-run self-provision enabled the "
                       L"profile for this user; English default/mode respected.\n");
    return S_FALSE;
  }

  // Bangla mode on and this user lacks provision evidence: run the
  // exact --provision-input path in-process (enable -> force
  // InstallLayoutOrTip/SetDefaultLayoutOrTip + override -> session
  // ActivateProfile verify). This is the Run-as-administrator install
  // case: the account that actually signs in gets Bangla input without
  // re-running Setup.
  RecordSelfProvisionEvidence(L"provisioning", banglaModeEnabled);
  const HRESULT provision = ActivateSubornoForWholeDesktopExplicitly();
  if (FAILED(provision)) {
    OutputDebugStringW(L"Suborno diagnostic: first-run self-provision failed; see "
                       L"DefaultTipLastResult step code.\n");
    return provision;
  }
  // The provision path records the generation marker with an unchecked
  // registry write; verify it landed. Without the marker the next
  // startup would provision again, and resetting the attempt counter
  // below would make that loop unbounded.
  DWORD configuredAfter = 0;
  DWORD configuredAfterBytes = sizeof(configuredAfter);
  if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"DefaultTipConfigured",
                   RRF_RT_REG_DWORD, nullptr, &configuredAfter,
                   &configuredAfterBytes) != ERROR_SUCCESS ||
      configuredAfter != kDefaultTipConfiguredGeneration) {
    OutputDebugStringW(L"Suborno diagnostic: first-run self-provision marker "
                       L"readback failed; attempt stays counted.\n");
    return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
  }
  // Provisioned now: record the session generation and consume any
  // install-pending request so host startup does not repeat the same
  // session activation, and clear the attempt counter.
  RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"SessionActivatedGeneration", REG_DWORD,
                  &generation, sizeof(generation));
  RegDeleteKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"InstallSessionActivationPending");
  const DWORD zeroAttempts = 0;
  RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"SelfProvisionAttempts", REG_DWORD,
                  &zeroAttempts, sizeof(zeroAttempts));
  OutputDebugStringW(L"Suborno diagnostic: first-run self-provision completed for "
                     L"this user.\n");
  return S_OK;
}

HRESULT RefreshActiveSubornoProfile() noexcept {
  // Diagnose only: no deactivate/reactivate cycle. Active instances reload
  // configuration via RegNotifyChangeKeyValue notification marshalled to
  // their owning TSF thread, on OnSetFocus, and before each keystroke.
  switch (DiagnoseActiveKeyboardProfile()) {
  case ActiveProfileDiagnosis::SubornoActive:
    return S_OK;
  case ActiveProfileDiagnosis::OtherProfileActive:
  case ActiveProfileDiagnosis::NoActiveProfile:
    return S_FALSE; // Another input method owns the session; leave it.
  case ActiveProfileDiagnosis::QueryFailed:
    return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
  }
  return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
}

bool CLSIDToString(REFGUID refGUID, wchar_t *pchA, size_t cchMax) {
  if (pchA == nullptr || cchMax < CLSID_STRLEN + 1) {
    return false;
  }
  return StringFromGUID2(refGUID, pchA, static_cast<int>(cchMax)) > 0;
}

std::wstring GetModuleDirectory(HINSTANCE hInst) {
  std::array<wchar_t, MAX_PATH> path{};
  const DWORD length = GetModuleFileNameW(hInst, path.data(), static_cast<DWORD>(path.size()));
  if (length == 0 || length >= path.size()) {
    return {};
  }
  std::wstring directory(path.data(), length);
  if (const size_t slash = directory.find_last_of(L"\\/"); slash != std::wstring::npos) {
    directory.resize(slash);
  }
  return directory;
}

std::wstring ResolveAssetPath(HINSTANCE hInst, const wchar_t *relativeSubPath) {
  if (relativeSubPath == nullptr) {
    return {};
  }

  // Search order is part of the behavior: a per-user override wins over the
  // installed copy, which wins over the machine-wide folder.
  std::vector<std::wstring> candidates;
  if (const auto appData = KnownFolder(CSIDL_APPDATA)) {
    candidates.push_back(*appData + L"\\Suborno\\" + relativeSubPath);
  }
  if (const std::wstring moduleDir = GetModuleDirectory(hInst); !moduleDir.empty()) {
    candidates.push_back(moduleDir + L"\\assets\\" + relativeSubPath);
    candidates.push_back(moduleDir + L"\\" + relativeSubPath);
  }
  if (const auto programData = KnownFolder(CSIDL_COMMON_APPDATA)) {
    candidates.push_back(*programData + L"\\Suborno\\" + relativeSubPath);
  }

  for (const std::wstring &candidate : candidates) {
    if (IsRegularFile(candidate)) {
      return candidate;
    }
  }
  return {};
}

} // namespace suborno::tsf
