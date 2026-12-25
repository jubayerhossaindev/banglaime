// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF (Copyright (C) 2026 Jayed Ahsan Saad)

#include "SubornoTSF.h"
#include "../../../core/common/UsQwertyKey.h"
#include "../../../core/unicode/Unicode.h"
#include "CandidateWindow.h"
#include "Define.h"
#include "DisplayAttribute.h"
#include "DllWindowClass.h"
#include "Globals.h"
#include "LanguageBar.h"
#include "SettingsStore.h"
#include "com/ComBoundary.h"

#include <atomic>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <new>

namespace suborno::tsf {

namespace {

class Compartment {
public:
  Compartment(IUnknown *object, TfClientId clientId, REFGUID guid)
      : object_(object), clientId_(clientId), guid_(guid) {
    if (object_)
      object_->AddRef();
  }

  ~Compartment() {
    if (object_)
      object_->Release();
  }

  HRESULT GetBool(BOOL &value) const {
    value = FALSE;
    ITfCompartment *compartment = nullptr;
    const HRESULT acquireResult = Acquire(&compartment);
    if (FAILED(acquireResult))
      return acquireResult;

    VARIANT variant{};
    VariantInit(&variant);
    const HRESULT result = compartment->GetValue(&variant);
    if (result == S_OK && variant.vt == VT_I4) {
      value = variant.lVal != 0 ? TRUE : FALSE;
    }
    VariantClear(&variant);
    compartment->Release();
    return result;
  }

  HRESULT SetBool(BOOL value) const {
    ITfCompartment *compartment = nullptr;
    const HRESULT acquireResult = Acquire(&compartment);
    if (FAILED(acquireResult))
      return acquireResult;

    VARIANT variant{};
    variant.vt = VT_I4;
    variant.lVal = value != FALSE ? 1 : 0;
    const HRESULT result = compartment->SetValue(clientId_, &variant);
    compartment->Release();
    return result;
  }

private:
  HRESULT Acquire(ITfCompartment **compartment) const {
    if (!compartment)
      return E_POINTER;
    *compartment = nullptr;
    if (!object_)
      return E_FAIL;

    ITfCompartmentMgr *manager = nullptr;
    HRESULT result =
        object_->QueryInterface(IID_ITfCompartmentMgr, reinterpret_cast<void **>(&manager));
    if (FAILED(result))
      return result;
    if (!manager)
      return E_UNEXPECTED;
    result = manager->GetCompartment(guid_, compartment);
    manager->Release();
    if (SUCCEEDED(result) && !*compartment)
      return E_UNEXPECTED;
    return result;
  }

  IUnknown *object_ = nullptr;
  TfClientId clientId_ = TF_CLIENTID_NULL;
  GUID guid_{};
};

void AppendDiagnosticText(const std::wstring &path, const std::string &text);
std::string &DiagnosticBuffer() {
  static std::string buffer;
  return buffer;
}
SRWLOCK &DiagnosticBufferLock() {
  static SRWLOCK lock = SRWLOCK_INIT;
  return lock;
}
const std::wstring &DiagnosticPath() {
  static const std::wstring path = [] {
    wchar_t logPath[MAX_PATH]{};
    const DWORD pathLength =
        GetEnvironmentVariableW(L"SUBORNO_TSF_DIAGNOSTICS", logPath, ARRAYSIZE(logPath));
    if (pathLength == 0 || pathLength >= ARRAYSIZE(logPath))
      return std::wstring{};
    return std::wstring(logPath, pathLength);
  }();
  return path;
}
void FlushTsfDiagnostics() {
  if (DiagnosticPath().empty())
    return;
  std::string flushText;
  AcquireSRWLockExclusive(&DiagnosticBufferLock());
  flushText.swap(DiagnosticBuffer());
  ReleaseSRWLockExclusive(&DiagnosticBufferLock());
  if (!flushText.empty())
    AppendDiagnosticText(DiagnosticPath(), flushText);
}

void TraceTsfActivation(const char *phase, HRESULT result = S_OK, WPARAM key = 0) {
  // Resolve the opt-in diagnostic destination once. In normal installations
  // this leaves the hot keyboard path with only a cached empty-string check.
  const std::wstring &diagnosticPath = DiagnosticPath();
  if (diagnosticPath.empty())
    return;

  // Forensic identity: pid/tid prove WHICH process/thread this callback ran
  // in (e.g. inside a fresh WordPad process vs a helper/verifier process).
  // layout/mode are separate state: CurrentLayout selects the internal
  // layout, ImeEnabled is the Bangla/English mode. Opt-in only via
  // SUBORNO_TSF_DIAGNOSTICS; no keystroke content is recorded, only the VK.
  SYSTEMTIME now{};
  GetLocalTime(&now);
  static std::atomic<unsigned long long> sequence{0};
  const unsigned long long seq = sequence.fetch_add(1) + 1;
  char line[640]{};
  const int lineLength = std::snprintf(
      line, sizeof(line),
      "%04u-%02u-%02uT%02u:%02u:%02u.%03u seq=%llu tick=%llu %s pid=%lu tid=%lu layout=%lu "
      "imeEnabled=%d hr=0x%08lX key=0x%08llX\n",
      now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds, seq,
      static_cast<unsigned long long>(GetTickCount64()), phase,
      static_cast<unsigned long>(GetCurrentProcessId()),
      static_cast<unsigned long>(GetCurrentThreadId()),
      static_cast<unsigned long>(g_currentLayout.load()), g_isImeEnabled.load() ? 1 : 0,
      static_cast<unsigned long>(result), static_cast<unsigned long long>(key));
  if (lineLength <= 0 || static_cast<size_t>(lineLength) >= sizeof(line))
    return;

  // Buffered: production keystrokes never do a synchronous file write.
  // Lines accumulate in memory and flush at 8 KiB, on focus loss, and on
  // Deactivate (FlushTsfDiagnostics). OutputDebugStringW mirrors every
  // line for DebugView capture on a real PC without any file setup.
  OutputDebugStringA(line);
  std::string flushText;
  AcquireSRWLockExclusive(&DiagnosticBufferLock());
  DiagnosticBuffer().append(line, static_cast<size_t>(lineLength));
  if (DiagnosticBuffer().size() >= 8192)
    flushText.swap(DiagnosticBuffer());
  ReleaseSRWLockExclusive(&DiagnosticBufferLock());
  if (!flushText.empty())
    AppendDiagnosticText(diagnosticPath, flushText);
}

void AppendDiagnosticText(const std::wstring &path, const std::string &text) {
  HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    return;
  DWORD bytesWritten = 0;
  WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &bytesWritten, nullptr);
  CloseHandle(file);
}

// Flush any buffered diagnostic lines (focus loss / Deactivate). The
// buffer lives inside TraceTsfActivation; a zero-length marker line is
// not emitted, flushing is driven by the size threshold plus this call
// through a sentinel phase that forces the swap.

// P0 stage 3 evidence: actual compartment values inside THIS process/thread,
// read at key time. -1 = compartment absent/unreadable (GetValue not S_OK),
// which is itself diagnostic: an absent OPENCLOSE reads as closed to TSF.
long ReadCompartmentLong(IUnknown *object, TfClientId clientId, REFGUID guid) {
  Compartment compartment(object, clientId, guid);
  BOOL value = FALSE;
  if (compartment.GetBool(value) != S_OK)
    return -1;
  return value ? 1 : 0;
}

} // namespace

SubornoTSF::CompartmentSnapshot SubornoTSF::ReadCompartments(ITfContext *pContext) const {
  CompartmentSnapshot snapshot;
  if (pThreadMgr_) {
    snapshot.openClose =
        ReadCompartmentLong(pThreadMgr_, tfClientId_, GUID_COMPARTMENT_KEYBOARD_OPENCLOSE);
    snapshot.conversion = ReadCompartmentLong(pThreadMgr_, tfClientId_,
                                              GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION);
  }
  if (pContext) {
    snapshot.disabled =
        ReadCompartmentLong(pContext, tfClientId_, GUID_COMPARTMENT_KEYBOARD_DISABLED);
    snapshot.emptyContext =
        ReadCompartmentLong(pContext, tfClientId_, GUID_COMPARTMENT_EMPTYCONTEXT);
  }
  return snapshot;
}

void SubornoTSF::TraceKeyStage(const char *stage, ITfContext *pContext, WPARAM wParam,
                               const char *detail) const {
  // Opt-in only: compartment/registry reads on every keystroke slow the
  // hot path enough to reorder async edit sessions against the sync
  // space commit (CI: eaten keys, empty document). Zero cost when off.
  if (DiagnosticPath().empty())
    return;
  const CompartmentSnapshot compartments = ReadCompartments(pContext);
  // Registry vs memory vs compartment, side by side: persisted ImeEnabled
  // never proves this instance's g_isImeEnabled or the compartment state.
  DWORD registryImeEnabled = 0xFFFFFFFF;
  DWORD registryBytes = sizeof(registryImeEnabled);
  RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"ImeEnabled", RRF_RT_REG_DWORD, nullptr,
               &registryImeEnabled, &registryBytes);
  char phase[384]{};
  std::snprintf(phase, sizeof(phase),
                "%s detail=%s registryImeEnabled=%lu memoryImeEnabled=%d openClose=%ld "
                "conversion=%ld disabled=%ld emptyContext=%ld composing=%d clientId=%lu "
                "clsidData1=0x%08lX profileData1=0x%08lX langid=0x%04X",
                stage, detail, static_cast<unsigned long>(registryImeEnabled),
                g_isImeEnabled.load() ? 1 : 0, compartments.openClose, compartments.conversion,
                compartments.disabled, compartments.emptyContext, IsComposing() ? 1 : 0,
                static_cast<unsigned long>(tfClientId_),
                static_cast<unsigned long>(SubornoTSFCLSID.Data1),
                static_cast<unsigned long>(GuidProfileSuborno.Data1),
                static_cast<unsigned>(TEXTSERVICE_LANGID));
  TraceTsfActivation(phase, S_OK, wParam);
}

void SubornoTSF::TraceActiveProfileIdentity(const char *stage) const {
  if (DiagnosticPath().empty())
    return;
  // Phase 3: complete active identity from THIS thread (the target
  // context), never from a controller/verifier process.
  ITfInputProcessorProfileMgr *manager = nullptr;
  const HRESULT createResult =
      CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITfInputProcessorProfileMgr, reinterpret_cast<void **>(&manager));
  if (FAILED(createResult) || !manager) {
    TraceTsfActivation(stage, FAILED(createResult) ? createResult : E_NOINTERFACE);
    return;
  }
  TF_INPUTPROCESSORPROFILE active{};
  const HRESULT result = manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &active);
  manager->Release();
  char phase[384]{};
  std::snprintf(phase, sizeof(phase),
                "%s getActiveProfile type=%lu langid=0x%04X clsidData1=0x%08lX "
                "profileData1=0x%08lX flags=0x%08lX isSuborno=%d",
                stage, static_cast<unsigned long>(active.dwProfileType),
                static_cast<unsigned>(active.langid),
                static_cast<unsigned long>(active.clsid.Data1),
                static_cast<unsigned long>(active.guidProfile.Data1),
                static_cast<unsigned long>(active.dwFlags),
                (IsEqualCLSID(active.clsid, SubornoTSFCLSID) &&
                 IsEqualGUID(active.guidProfile, GuidProfileSuborno))
                    ? 1
                    : 0);
  TraceTsfActivation(phase, result);
}

namespace {

std::wstring Utf8ToWide(std::string_view utf8) {
  const std::u16string u16 = suborno::engine::unicode::Utf8ToUtf16(utf8);
  return std::wstring(reinterpret_cast<const wchar_t *>(u16.data()), u16.size());
}

std::string WideToUtf8(std::wstring_view wide) {
  const std::u16string_view u16(reinterpret_cast<const char16_t *>(wide.data()), wide.size());
  return suborno::engine::unicode::Utf16ToUtf8(u16);
}

class EditSession final : public ITfEditSession {
public:
  using Callback = std::function<HRESULT(TfEditCookie)>;

  // The callback captures the owning SubornoTSF as a raw `this`. An
  // asynchronous session (TF_ES_ASYNCDONTCARE, including the sync-refused
  // fallback below) can run after Deactivate and after TSF drops its last
  // reference to the text service, so the session itself must keep both
  // the owner and the context alive until DoEditSession has run.
  EditSession(ITfContext *context, SubornoTSF *owner, Callback cb)
      : pContext_(context), pOwner_(owner), cb_(std::move(cb)) {
    if (pContext_)
      pContext_->AddRef();
    if (pOwner_)
      pOwner_->AddRef();
    DllAddRef();
  }
  ~EditSession() {
    if (pOwner_)
      pOwner_->Release();
    if (pContext_)
      pContext_->Release();
    DllRelease();
  }

  STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void **ppvObj) override {
    if (!ppvObj)
      return E_INVALIDARG;
    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfEditSession)) {
      *ppvObj = static_cast<ITfEditSession *>(this);
      AddRef();
      return S_OK;
    }
    *ppvObj = nullptr;
    return E_NOINTERFACE;
  }
  STDMETHODIMP_(ULONG) AddRef() override {
    return static_cast<ULONG>(InterlockedIncrement(&refCount_));
  }
  STDMETHODIMP_(ULONG) Release() override {
    const LONG cr = InterlockedDecrement(&refCount_);
    if (cr == 0)
      delete this;
    return static_cast<ULONG>(cr);
  }
  STDMETHODIMP DoEditSession(TfEditCookie ec) override {
    return com::InvokeComBoundary([this, ec] { return cb_ ? cb_(ec) : E_FAIL; });
  }

private:
  ITfContext *pContext_ = nullptr;
  SubornoTSF *pOwner_ = nullptr;
  Callback cb_;
  LONG refCount_ = 1;
};

HRESULT RunEditSession(ITfContext *pContext, TfClientId clientId, DWORD flags, SubornoTSF *owner,
                       EditSession::Callback cb) {
  if (!pContext)
    return E_INVALIDARG;
  auto *session = new (std::nothrow) EditSession(pContext, owner, std::move(cb));
  if (!session)
    return E_OUTOFMEMORY;
  HRESULT hrSession = S_OK;
  const HRESULT hr = pContext->RequestEditSession(clientId, session, flags, &hrSession);
  session->Release();
  return SUCCEEDED(hr) ? hrSession : hr;
}

// Synchronous first, asynchronous fallback. Sync keeps char sessions ahead
// of the synchronous space commit (async char + sync commit reordered in
// CI and committed an empty composition). But a host may refuse a sync
// read/write edit session outright (document locked during key dispatch,
// e.g. console/Terminal contexts): RequestEditSession then fails without
// running the callback, the key is already eaten, and nothing is inserted.
// The last green head (79068c9) ran these sessions async and Terminal
// passed, so on a refused sync request fall back to that exact async
// behaviour instead of dropping the key. Retry only when the callback
// never ran, so a session that executed and failed is never duplicated.
HRESULT RunEditSessionSyncWithAsyncFallback(ITfContext *pContext, TfClientId clientId,
                                            SubornoTSF *owner, EditSession::Callback cb) {
  // Shared, not a stack reference: the tracked callback must never dangle
  // if a host defers even a nominally synchronous session.
  auto executed = std::make_shared<bool>(false);
  EditSession::Callback tracked = [executed, cb](TfEditCookie ec) {
    *executed = true;
    return cb(ec);
  };
  const HRESULT hr =
      RunEditSession(pContext, clientId, TF_ES_SYNC | TF_ES_READWRITE, owner, tracked);
  if (SUCCEEDED(hr) || *executed)
    return hr;
  wchar_t message[160]{};
  _snwprintf_s(message, ARRAYSIZE(message), _TRUNCATE,
               L"Suborno sync edit session refused hr=0x%08lX pid=%lu tid=%lu; "
               L"retrying async (green-head behaviour)\n",
               static_cast<unsigned long>(hr), static_cast<unsigned long>(GetCurrentProcessId()),
               static_cast<unsigned long>(GetCurrentThreadId()));
  OutputDebugStringW(message);
  TraceTsfActivation("sync edit session refused; async fallback", hr);
  return RunEditSession(pContext, clientId, TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, owner,
                        std::move(cb));
}

// COM identity is the IUnknown pointer: the same context/composition
// object may hand out different interface pointers, so a plain pointer
// comparison can report a mismatch for the very same object.
bool SameComObject(IUnknown *lhs, IUnknown *rhs) {
  if (!lhs || !rhs)
    return false;
  if (lhs == rhs)
    return true;
  IUnknown *lhsIdentity = nullptr;
  IUnknown *rhsIdentity = nullptr;
  const HRESULT lhsResult =
      lhs->QueryInterface(IID_IUnknown, reinterpret_cast<void **>(&lhsIdentity));
  const HRESULT rhsResult =
      rhs->QueryInterface(IID_IUnknown, reinterpret_cast<void **>(&rhsIdentity));
  const bool same = SUCCEEDED(lhsResult) && SUCCEEDED(rhsResult) && lhsIdentity != nullptr &&
                    lhsIdentity == rhsIdentity;
  if (lhsIdentity)
    lhsIdentity->Release();
  if (rhsIdentity)
    rhsIdentity->Release();
  return same;
}

} // namespace

HRESULT SubornoTSF::CreateInstance(_In_ IUnknown *pUnkOuter, REFIID riid, _Outptr_ void **ppvObj) {
  return com::InvokeComBoundary(
      [pUnkOuter, riid, ppvObj] { return CreateInstanceImpl(pUnkOuter, riid, ppvObj); });
}

HRESULT SubornoTSF::CreateInstanceImpl(IUnknown *pUnkOuter, REFIID riid, void **ppvObj) {
  if (!ppvObj)
    return E_INVALIDARG;
  *ppvObj = nullptr;
  if (pUnkOuter != nullptr)
    return CLASS_E_NOAGGREGATION;

  auto *obj = new (std::nothrow) SubornoTSF();
  if (!obj)
    return E_OUTOFMEMORY;

  const HRESULT hr = obj->QueryInterface(riid, ppvObj);
  obj->Release();
  return hr;
}

SubornoTSF::SubornoTSF() {
  DllAddRef();
}

SubornoTSF::~SubornoTSF() {
  // Backstop for a missed Deactivate: never leave the singleton
  // candidate window holding a handler that captures this instance.
  CandidateWindow::GetInstance().ClearOnSelect(this);
  if (pLangBarButton_ != nullptr) {
    // The shell may outlive this instance holding the button; sever the
    // owner pointer before releasing our reference so a late click can
    // never dereference the destroyed text service.
    pLangBarButton_->DetachOwner();
    pLangBarButton_->Release();
    pLangBarButton_ = nullptr;
  }
  DllRelease();
}

STDMETHODIMP SubornoTSF::QueryInterface(REFIID riid, _Outptr_ void **ppvObj) {
  if (!ppvObj)
    return E_INVALIDARG;
  *ppvObj = nullptr;

  if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfTextInputProcessor)) {
    *ppvObj = static_cast<ITfTextInputProcessor *>(this);
  } else if (IsEqualIID(riid, IID_ITfTextInputProcessorEx)) {
    *ppvObj = static_cast<ITfTextInputProcessorEx *>(this);
  } else if (IsEqualIID(riid, IID_ITfThreadMgrEventSink)) {
    *ppvObj = static_cast<ITfThreadMgrEventSink *>(this);
  } else if (IsEqualIID(riid, IID_ITfTextEditSink)) {
    *ppvObj = static_cast<ITfTextEditSink *>(this);
  } else if (IsEqualIID(riid, IID_ITfKeyEventSink)) {
    *ppvObj = static_cast<ITfKeyEventSink *>(this);
  } else if (IsEqualIID(riid, IID_ITfCompositionSink)) {
    *ppvObj = static_cast<ITfCompositionSink *>(this);
  } else if (IsEqualIID(riid, IID_ITfDisplayAttributeProvider)) {
    *ppvObj = static_cast<ITfDisplayAttributeProvider *>(this);
  } else if (IsEqualIID(riid, IID_ITfActiveLanguageProfileNotifySink)) {
    *ppvObj = static_cast<ITfActiveLanguageProfileNotifySink *>(this);
  } else if (IsEqualIID(riid, IID_ITfInputProcessorProfileActivationSink)) {
    *ppvObj = static_cast<ITfInputProcessorProfileActivationSink *>(this);
  } else if (IsEqualIID(riid, IID_ITfThreadFocusSink)) {
    *ppvObj = static_cast<ITfThreadFocusSink *>(this);
  } else if (IsEqualIID(riid, IID_ITfFunctionProvider)) {
    *ppvObj = static_cast<ITfFunctionProvider *>(this);
  } else if (IsEqualIID(riid, IID_ITfFnGetPreferredTouchKeyboardLayout)) {
    *ppvObj = static_cast<ITfFnGetPreferredTouchKeyboardLayout *>(this);
  } else if (IsEqualIID(riid, IID_ITfFunction)) {
    *ppvObj = static_cast<ITfFunction *>(this);
  }

  if (*ppvObj) {
    AddRef();
    return S_OK;
  }
  return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) SubornoTSF::AddRef() {
  return static_cast<ULONG>(InterlockedIncrement(&refCount_));
}

STDMETHODIMP_(ULONG) SubornoTSF::Release() {
  const LONG cr = InterlockedDecrement(&refCount_);
  assert(cr >= 0);
  if (cr == 0) {
    delete this;
  }
  return static_cast<ULONG>(cr);
}

void SubornoTSF::InitEngineResources() {
  ReloadAutoCorrectDictionaryIfChanged();
  const std::wstring khiproPath = ResolveAssetPath(g_dllInstance, L"layouts\\bn-khipro.mim");
  if (!khiproPath.empty()) {
    const std::u16string u16(reinterpret_cast<const char16_t *>(khiproPath.data()),
                             khiproPath.size());
    engine_.LoadKhiproSpec(suborno::engine::unicode::Utf16ToUtf8(u16));
  }
  // Learnt choices are layout-scoped. This runs before ReloadSettings,
  // so the engine's own current layout is still the default (or a stale
  // layout from a previous activation in this process): bind any legacy
  // unscoped rows explicitly to the layout this activation will start
  // in, mirroring ReloadSettings' initial-activation rule. If loading
  // changed the rows (legacy binding, canonicalised scoped keys, nukta
  // normalisation, dropped corrupt rows), rewrite the store once so the
  // binding is persisted and cannot rebind to a different layout on a
  // later activation.
  const auto persistedSettings = SettingsStore::Load();
  const suborno::engine::LayoutId loadLayout = persistedSettings.rememberLastLayout
                                                   ? persistedSettings.currentLayout
                                                   : persistedSettings.defaultLayout;
  const auto storedChoices = SettingsStore::LoadLearntChoices();
  engine_.SetLearntChoices(storedChoices, loadLayout);
  if (engine_.LearntChoices() != storedChoices) {
    SettingsStore::SaveLearntChoices(engine_.LearntChoices());
  }
  // Re-baseline the learnt revisions on the next ReloadSettings: this
  // load (and any migration rewrite above) is the current truth.
  learntChoicesRevisionValid_ = false;
  learntWordsClearRevisionValid_ = false;
}

void SubornoTSF::ReloadAutoCorrectDictionaryIfChanged() {
  // Called up to three times per keystroke; the registry + file-stat
  // probe is throttled to 100 ms once a fingerprint exists. A dictionary
  // republish is still picked up within 100 ms.
  const ULONGLONG nowTick = GetTickCount64();
  if (autoCorrectDictionaryFingerprintValid_ && autoCorrectDictionaryCheckTick_ != 0 &&
      nowTick - autoCorrectDictionaryCheckTick_ < 100) {
    return;
  }
  autoCorrectDictionaryCheckTick_ = nowTick;
  // Layout Editor publishes a monotonically increasing per-user revision after
  // atomically replacing autocorrect.sbd. Read this inexpensive DWORD before each key so
  // a same-size/same-timestamp replacement cannot leave a stale TSF dictionary.
  DWORD dictionaryRevision = 0;
  DWORD revisionSize = sizeof(dictionaryRevision);
  const LONG revisionResult =
      RegGetValueW(HKEY_CURRENT_USER, SUBORNO_REG_KEY, L"AutoCorrectDictionaryRevision",
                   RRF_RT_REG_DWORD, nullptr, &dictionaryRevision, &revisionSize);
  const bool hasRevision = revisionResult == ERROR_SUCCESS;
  const bool revisionChanged =
      hasRevision && (!autoCorrectDictionaryRevisionValid_ ||
                      dictionaryRevision != autoCorrectDictionaryRevision_);

  // The sorted .sbd image (dictc output, memory-mapped at load) is
  // the only runtime dictionary: no JSON/TSV parsing on the
  // keystroke path. A per-user autocorrect.sbd written by the
  // Layout Editor wins over the installed copy through
  // ResolveAssetPath's search order.
  const std::wstring dictionaryPath =
      ResolveAssetPath(g_dllInstance, L"dictionaries\\autocorrect.sbd");
  if (dictionaryPath.empty()) {
    TraceTsfActivation("No auto-correct dictionary asset is currently available");
    return;
  }

  WIN32_FILE_ATTRIBUTE_DATA attributes{};
  if (!GetFileAttributesExW(dictionaryPath.c_str(), GetFileExInfoStandard, &attributes)) {
    TraceTsfActivation("Unable to inspect auto-correct dictionary metadata",
                       HRESULT_FROM_WIN32(GetLastError()));
    return;
  }

  const ULONGLONG writeTime =
      (static_cast<ULONGLONG>(attributes.ftLastWriteTime.dwHighDateTime) << 32U) |
      attributes.ftLastWriteTime.dwLowDateTime;
  const ULONGLONG fileSize =
      (static_cast<ULONGLONG>(attributes.nFileSizeHigh) << 32U) | attributes.nFileSizeLow;

  if (!revisionChanged && autoCorrectDictionaryFingerprintValid_ &&
      dictionaryPath == autoCorrectDictionaryPath_ &&
      writeTime == autoCorrectDictionaryWriteTime_ && fileSize == autoCorrectDictionarySize_) {
    return;
  }

  const auto *pathData = reinterpret_cast<const char16_t *>(dictionaryPath.data());
  const std::u16string utf16Path(pathData, dictionaryPath.size());
  const std::string utf8Path = suborno::engine::unicode::Utf16ToUtf8(utf16Path);
  const bool dictionaryWasLoaded = autoCorrectDictionaryFingerprintValid_;
  if (!engine_.LoadAutoCorrectDictionary(utf8Path)) {
    // Do not cache failed attempts. The dictionary parser preserves the last
    // valid in-memory entries, and a later key event retries the changed file.
    TraceTsfActivation("Changed auto-correct dictionary could not be loaded", E_FAIL);
    return;
  }

  if (dictionaryWasLoaded) {
    // Explicit dictionary edit: a learnt choice for an edited key would
    // otherwise shadow the updated rule indefinitely. Prune returns
    // layout-scoped storage keys, so removal deletes exactly the pruned
    // layouts' rows (plus any legacy unscoped row for the same keys).
    for (const std::string &key : engine_.PruneLearntChoicesConflictingWithDictionary()) {
      SettingsStore::RemoveLearntChoice(key);
    }
  }
  autoCorrectDictionaryPath_ = dictionaryPath;
  autoCorrectDictionaryWriteTime_ = writeTime;
  autoCorrectDictionarySize_ = fileSize;
  autoCorrectDictionaryFingerprintValid_ = true;
  if (hasRevision) {
    autoCorrectDictionaryRevision_ = dictionaryRevision;
    autoCorrectDictionaryRevisionValid_ = true;
  }
  TraceTsfActivation("Reloaded changed per-user auto-correct dictionary", S_OK,
                     hasRevision ? dictionaryRevision : 0);
}

void SubornoTSF::ReloadLearntStateIfChanged() {
  const auto readRevision = [](const wchar_t *name, DWORD &revision) {
    DWORD bytes = sizeof(revision);
    return RegGetValueW(HKEY_CURRENT_USER, SUBORNO_REG_KEY, name, RRF_RT_REG_DWORD, nullptr,
                        &revision, &bytes) == ERROR_SUCCESS;
  };
  // An absent value is revision 0, not "unknown": the first clear ever
  // creates it at 1, and that change must clear memory too -- treating
  // first sight as baseline would swallow exactly that first clear.
  DWORD choicesRevision = 0;
  readRevision(SettingsStore::kLearntChoicesRevisionValue.data(), choicesRevision);
  {
    if (!learntChoicesRevisionValid_) {
      // First sight is the baseline InitEngineResources loaded from;
      // only a later change means another process rewrote the store.
      learntChoicesRevision_ = choicesRevision;
      learntChoicesRevisionValid_ = true;
    } else if (choicesRevision != learntChoicesRevision_) {
      learntChoicesRevision_ = choicesRevision;
      engine_.SetLearntChoices(SettingsStore::LoadLearntChoices(),
                               engine_.GetSettings().currentLayout);
      TraceTsfActivation("Reloaded learnt choices after external clear/save");
    }
  }
  DWORD wordsRevision = 0;
  readRevision(SettingsStore::kLearntWordsClearRevisionValue.data(), wordsRevision);
  {
    if (!learntWordsClearRevisionValid_) {
      learntWordsClearRevision_ = wordsRevision;
      learntWordsClearRevisionValid_ = true;
    } else if (wordsRevision != learntWordsClearRevision_) {
      learntWordsClearRevision_ = wordsRevision;
      engine_.ClearLearntWords();
      TraceTsfActivation("Cleared in-memory learnt words after external clear");
    }
  }
}

void SubornoTSF::ReloadSettings() {
  ReloadAutoCorrectDictionaryIfChanged();
  // Before the settings-revision fast path below: a learnt clear does
  // not change any SettingsState field, so the fast path would return
  // with cleared words still promoted from memory.
  ReloadLearntStateIfChanged();
  // Per-keystroke fast path: OnTestKeyDown + OnKeyDown both reload, and
  // a full Load() is ~35 registry reads. SettingsStore::Save bumps
  // SettingsRevision on every write, so one DWORD read proves nothing
  // changed. The first load in an instance always loads in full
  // (settingsRevisionValid_ starts false).
  const auto readRevision = [](DWORD &revision) {
    DWORD revisionBytes = sizeof(revision);
    return RegGetValueW(HKEY_CURRENT_USER, SUBORNO_REG_KEY, L"SettingsRevision", RRF_RT_REG_DWORD,
                        nullptr, &revision, &revisionBytes) == ERROR_SUCCESS;
  };
  DWORD revisionBefore = 0;
  const bool hasRevisionBefore = readRevision(revisionBefore);
  // Fast path only on a stable (even) revision: an odd revision means a
  // writer is mid-Save (or crashed there), so it proves nothing about
  // the fields this instance holds. The revision match alone is also
  // not proof against a writer that bypasses SettingsStore::Save and
  // writes CurrentLayout/ImeEnabled directly (no revision bump): the
  // registry watcher fires, this reload no-ops, and an already-open
  // app keeps typing the stale layout (CI 51693205779 Chrome Khipro
  // typed বাক্সলা under stale Borno). Two DWORD reads keep the fast
  // path honest for the typing-critical fields.
  if (hasRevisionBefore && settings_detail::IsStableSettingsRevision(revisionBefore) &&
      settingsRevisionValid_ && revisionBefore == settingsRevision_) {
    const auto readDword = [](const wchar_t *name, DWORD &value) {
      DWORD bytes = sizeof(value);
      return RegGetValueW(HKEY_CURRENT_USER, SUBORNO_REG_KEY, name, RRF_RT_REG_DWORD, nullptr,
                          &value, &bytes) == ERROR_SUCCESS;
    };
    DWORD layoutValue = 0;
    DWORD modeValue = 0;
    const bool layoutExists = readDword(L"CurrentLayout", layoutValue);
    const bool modeExists = readDword(L"ImeEnabled", modeValue);
    const auto &memory = engine_.GetSettings();
    if (settings_detail::ExternalLayoutModeMatchesMemory(layoutExists, layoutValue, modeExists,
                                                         modeValue, memory.currentLayout,
                                                         memory.imeEnabled)) {
      return;
    }
    TraceTsfActivation("ReloadSettings external layout/mode write bypassed revision");
  }
  const bool previousImeEnabled = engine_.GetSettings().imeEnabled;
  // Persisted settings are the mode/layout truth in every thread.
  // StartAs is a session-start preference, applied once and persisted
  // by the host at startup (apps/desktop/main.cpp); it must never be
  // re-applied per ActivateEx here. The old initial-activation
  // override forced imeEnabled in memory only (StartAs=English:
  // registry on / memory off, so the watcher and Top Bar disagreed
  // with typing; StartAs=Bangla: memory on after a deliberate English
  // choice) and reset the layout on every activation when
  // rememberLastLayout was off, again diverging from the registry.
  const auto st = SettingsStore::Load();
  // Cache only after Load, and only a revision that was present, stable
  // and unchanged across it. The old code cached whatever it read first
  // -- including an odd mid-Save revision -- before loading, so a writer
  // that crashed leaving that odd revision froze this instance on a
  // possibly torn snapshot forever (every later check matched the cache).
  DWORD revisionAfter = 0;
  const bool hasRevisionAfter = readRevision(revisionAfter);
  if (settings_detail::SettingsRevisionCacheIsSound(hasRevisionBefore, revisionBefore,
                                                    hasRevisionAfter, revisionAfter)) {
    settingsRevision_ = revisionAfter;
    settingsRevisionValid_ = true;
  } else {
    settingsRevisionValid_ = false;
  }
  engine_.SetSettings(st);
  CandidateWindow::GetInstance().ApplySettings(st);
  SyncGlobalSettings();
  if (pThreadMgr_ && previousImeEnabled != st.imeEnabled) {
    const HRESULT compartmentResult = SyncKeyboardOpenCloseCompartment();
    if (FAILED(compartmentResult)) {
      TraceTsfActivation("ReloadSettings keyboard compartment sync failed", compartmentResult);
    }
  }
  if (pLangBarButton_) {
    pLangBarButton_->UpdateUI();
  }
}

namespace {

struct SettingsWatcherContext {
  HWND window;
  HANDLE stopEvent;
  UINT message;
};

// Versioned, refcounted registration shared by every watcher instance:
// a fixed name would survive a DLL unload/reload in the host process
// with a stale window procedure (see DllWindowClass.h).
DllWindowClass &SettingsWatcherClass() {
  static DllWindowClass windowClass;
  return windowClass;
}

} // namespace

DWORD WINAPI SubornoTSF::SettingsWatcherThreadProc(LPVOID param) {
  // Owns only the context copy; never touches COM, the engine, or any
  // thread-affine TSF object. Change notifications are marshalled to the
  // owning TSF thread with PostMessage.
  const SettingsWatcherContext context = *static_cast<SettingsWatcherContext *>(param);
  delete static_cast<SettingsWatcherContext *>(param);

  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Suborno", 0, KEY_NOTIFY, &key) !=
      ERROR_SUCCESS) {
    return 0;
  }
  HANDLE notifyEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  if (notifyEvent == nullptr) {
    RegCloseKey(key);
    return 0;
  }
  for (;;) {
    if (RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_CHANGE_NAME,
                                notifyEvent, TRUE) != ERROR_SUCCESS) {
      break;
    }
    HANDLE waits[2] = {context.stopEvent, notifyEvent};
    const DWORD waitResult = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
    if (waitResult != WAIT_OBJECT_0 + 1) {
      break; // Stop requested or wait failed.
    }
    PostMessageW(context.window, context.message, 0, 0);
  }
  CloseHandle(notifyEvent);
  RegCloseKey(key);
  return 0;
}

LRESULT CALLBACK SubornoTSF::SettingsWatcherWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                                    LPARAM lParam) {
  auto *self = reinterpret_cast<SubornoTSF *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (self != nullptr && self->settingsChangedMessage_ != 0 &&
      msg == self->settingsChangedMessage_) {
    // Runs on the owning TSF thread (the window was created there), so
    // reloading engine configuration here is thread-affine safe. An active
    // composition is left untouched; the new layout applies to the next
    // composition, and focus/keystroke reloads cover the rest.
    self->ReloadSettings();
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void SubornoTSF::StartSettingsWatcher() {
  if (settingsWatcherWindow_ != nullptr) {
    return;
  }
  settingsChangedMessage_ = RegisterWindowMessageW(SUBORNO_SYNC_MSG_NAME);
  if (settingsChangedMessage_ == 0) {
    return;
  }
  const wchar_t *className = SettingsWatcherClass().Acquire(
      SUBORNO_SETTINGS_WATCHER_CLASS, &SubornoTSF::SettingsWatcherWndProc, 0, nullptr);
  if (className == nullptr) {
    return;
  }
  settingsWatcherClassAcquired_ = true;

  settingsWatcherWindow_ = CreateWindowExW(0, className, nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE,
                                           nullptr, g_dllInstance, nullptr);
  if (settingsWatcherWindow_ == nullptr) {
    SettingsWatcherClass().Release();
    settingsWatcherClassAcquired_ = false;
    return;
  }
  SetWindowLongPtrW(settingsWatcherWindow_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
  settingsWatcherStopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  if (settingsWatcherStopEvent_ == nullptr) {
    DestroyWindow(settingsWatcherWindow_);
    settingsWatcherWindow_ = nullptr;
    SettingsWatcherClass().Release();
    settingsWatcherClassAcquired_ = false;
    return;
  }
  auto *context = new (std::nothrow) SettingsWatcherContext{.window = settingsWatcherWindow_,
                                                            .stopEvent = settingsWatcherStopEvent_,
                                                            .message = settingsChangedMessage_};
  if (context == nullptr) {
    CloseHandle(settingsWatcherStopEvent_);
    settingsWatcherStopEvent_ = nullptr;
    DestroyWindow(settingsWatcherWindow_);
    settingsWatcherWindow_ = nullptr;
    SettingsWatcherClass().Release();
    settingsWatcherClassAcquired_ = false;
    return;
  }
  settingsWatcherThread_ =
      CreateThread(nullptr, 0, &SubornoTSF::SettingsWatcherThreadProc, context, 0, nullptr);
  if (settingsWatcherThread_ == nullptr) {
    delete context;
    CloseHandle(settingsWatcherStopEvent_);
    settingsWatcherStopEvent_ = nullptr;
    DestroyWindow(settingsWatcherWindow_);
    settingsWatcherWindow_ = nullptr;
    SettingsWatcherClass().Release();
    settingsWatcherClassAcquired_ = false;
  }
}

void SubornoTSF::StopSettingsWatcher() {
  if (settingsWatcherStopEvent_ != nullptr) {
    SetEvent(settingsWatcherStopEvent_);
  }
  if (settingsWatcherThread_ != nullptr) {
    // The watcher only waits and PostMessages, so joining cannot deadlock
    // against TSF state held by this thread.
    WaitForSingleObject(settingsWatcherThread_, INFINITE);
    CloseHandle(settingsWatcherThread_);
    settingsWatcherThread_ = nullptr;
  }
  if (settingsWatcherStopEvent_ != nullptr) {
    CloseHandle(settingsWatcherStopEvent_);
    settingsWatcherStopEvent_ = nullptr;
  }
  if (settingsWatcherWindow_ != nullptr) {
    SetWindowLongPtrW(settingsWatcherWindow_, GWLP_USERDATA, 0);
    DestroyWindow(settingsWatcherWindow_);
    settingsWatcherWindow_ = nullptr;
  }
  if (settingsWatcherClassAcquired_) {
    // Unregisters the class once the last watcher window is gone, so
    // nothing stale is left registered if the DLL unloads after this.
    SettingsWatcherClass().Release();
    settingsWatcherClassAcquired_ = false;
  }
}

void SubornoTSF::SyncGlobalSettings() {
  const auto &st = engine_.GetSettings();
  g_isImeEnabled.store(st.imeEnabled);
  g_phoneticCorrection.store(st.phoneticAutoCorrect);
  g_typingStyle.store(static_cast<DWORD>(st.typingStyle));
  g_currentLayout.store(static_cast<DWORD>(st.currentLayout));
}

HRESULT SubornoTSF::SyncKeyboardOpenCloseCompartment() {
  if (!pThreadMgr_) {
    return E_UNEXPECTED;
  }

  const bool shouldBeOpen = engine_.GetSettings().imeEnabled;
  const GUID &keyboardCompartment = GUID_COMPARTMENT_KEYBOARD_OPENCLOSE;
  Compartment keyboardOpenClose(pThreadMgr_, tfClientId_, keyboardCompartment);
  // Write only on change: unconditional SetValue on every focus/activation
  // fires compartment change notifications into the host app (Chromium
  // advises this compartment) even when the value is already correct, and
  // the resulting context churn can leave the focused context marked
  // empty/disabled at key time. An absent compartment (GetBool not S_OK)
  // still gets the explicit write, preserving the unconditional-sync fix.
  BOOL currentValue = FALSE;
  const HRESULT readResult = keyboardOpenClose.GetBool(currentValue);
  if (readResult == S_OK && (currentValue != FALSE) == shouldBeOpen) {
    return S_OK;
  }
  const HRESULT result = keyboardOpenClose.SetBool(shouldBeOpen ? TRUE : FALSE);
  const char *mode = shouldBeOpen ? "Keyboard mode open" : "Keyboard mode closed";
  TraceTsfActivation(mode, result);
  return result;
}

namespace {
// True only while the user is physically switching input with
// Win+Space. No hook and no polling: read once inside (de)activation.
// Space is required so Win+E or Win+D never count as a language choice.
// This alone was NOT enough (real-PC proof 2026-12-24: Win+Space worked
// once, then English stopped staying): the normal gesture releases
// Space before Win, and the profile change commits on Win release, so
// by Deactivate time Space is already up and this check misses. The
// profile-activation sink below is the documented signal; this key
// check remains as a second, independent signal.
bool IsWinSpaceHeld() noexcept {
  const auto down = [](int key) noexcept { return (GetAsyncKeyState(key) & 0x8000) != 0; };
  return down(VK_SPACE) && (down(VK_LWIN) || down(VK_RWIN));
}

bool IsWinHeld() noexcept {
  const auto down = [](int key) noexcept { return (GetAsyncKeyState(key) & 0x8000) != 0; };
  return down(VK_LWIN) || down(VK_RWIN);
}

// True when this TSF thread owns the foreground window. A profile
// switch away from Suborno in the foreground thread is the user's
// deliberate English choice (Win+Space commit, Alt+Shift). The same
// deactivation while another window is foreground is focus churn --
// e.g. clicking the Top Bar deactivates Suborno in the app behind it
// (real-PC proof 2026-12-23) -- and must not turn Bangla mode off,
// because the layout select that follows re-activates it.
bool IsForegroundThread() noexcept {
  const HWND foreground = GetForegroundWindow();
  if (foreground == nullptr) {
    return false;
  }
  DWORD processId = 0;
  const DWORD threadId = GetWindowThreadProcessId(foreground, &processId);
  return threadId != 0 && threadId == GetCurrentThreadId();
}

// The host process (Suborno.exe, Top Bar) also loads this DLL; its
// thread deactivates on every focus churn. Writing a pending English
// choice from the host overwrites the real app's pending choice
// (CI 51618581255: Win+Space English never learned) and, resolved by
// the watcher, flipped mode off after the Top Bar click itself
// (CI 51615962644). Host deactivation is never a user choice.
bool IsOwnHostProcess() noexcept {
  std::array<wchar_t, MAX_PATH> image{};
  const DWORD length = GetModuleFileNameW(nullptr, image.data(), static_cast<DWORD>(image.size()));
  if (length == 0 || length >= image.size()) {
    return false;
  }
  const std::wstring_view path(image.data(), length);
  const auto slash = path.find_last_of(L'\\');
  const std::wstring_view base = slash == std::wstring_view::npos ? path : path.substr(slash + 1);
  return _wcsicmp(base.data(), L"Suborno.exe") == 0;
}

// Explicit clear of a pending English choice, own process only:
// returning to Suborno in the process that recorded the choice
// cancels it, but a session activation reaching any other process
// (or the host) must never erase that app's unresolved choice
// before the host watcher resolves it. The unconditional clear in
// ActivateEx did exactly that, so a Win+Space English choice could
// vanish when activation fanned out to a background app first.
void ClearPendingEnglishChoiceIfOwnProcess() noexcept {
  SettingsStore::PendingEnglishChoice pending;
  // A young pending choice must survive this activation: the host
  // watcher reactivates Bangla within ~100 ms of a Win+Space English
  // switch (CI log: pending written, ActivateEx 94 ms later), and
  // clearing the token here erased the choice before the host timer
  // could resolve it same-pid. Returning to Bangla after English was
  // already persisted (mode off) still cancels immediately, as does
  // a matured token the host somehow left behind.
  const bool youngUnresolved = SettingsStore::ReadPendingEnglishChoice(pending) &&
                               settings_detail::PendingEnglishAgeMs(
                                   pending, static_cast<std::uint32_t>(GetTickCount64())) < 1500 &&
                               SettingsStore::Load().imeEnabled;
  if (!youngUnresolved && SettingsStore::ReadPendingEnglishChoice(pending) &&
      pending.processId == GetCurrentProcessId()) {
    // Compare-and-swap on the token just read: a newer choice from
    // another process that landed in between is never erased here.
    SettingsStore::ClearPendingEnglishChoice(pending);
  }
}

// True only when a profile/layout change in this thread can be the
// user's deliberate switch: never in the own host process (Top Bar
// focus churn loads this DLL too), and only while this thread is
// foreground, Win is still held mid-gesture, or the Win+Space gesture
// was recorded in this thread moments ago (the switch commits on Win
// release, when the switcher UI owns foreground and Space is up).
// Background session-activation fan-out satisfies none of these and
// must never persist a global mode choice.
// Known residual (slice AI): a mouse language-switcher choice has no
// Win key and no Win+Space gesture tick, and the shell switcher UI --
// not the app thread -- may own foreground when the English-layout
// sink / Deactivate runs, so this guard can reject a deliberate mouse
// English choice. The old host HKL discriminator no longer covers that
// case: HKL was falsified as a decision signal (it reports 0x0409 even
// while Bangla typing works, and a recycled HWND could inherit a stale
// "was Bangla" verdict), so it survives only as a watcher-log field.
// Widening this guard to "shell
// foreground" is NOT proven safe: explorer foreground also means a
// desktop/taskbar/Start click, and no log yet records which process,
// window class, thread-focus age or last-input age a real mouse
// switch presents here versus background fan-out. The probe trace
// below records exactly that identity (diagnostics opt-in only) so
// the discriminator can be chosen from CI/PC evidence, not guessed;
// until then the guard stays as is and guardless persist stays out.
bool IsDeliberateSwitchContext(ULONGLONG winSpaceGestureTick) noexcept {
  if (IsOwnHostProcess()) {
    return false;
  }
  return IsForegroundThread() || IsWinHeld() || IsWinSpaceHeld() ||
         (winSpaceGestureTick != 0 && GetTickCount64() - winSpaceGestureTick < 3000);
}

// Mouse-switcher probe (slice AI): one diagnostic line at every
// English-choice decision point naming the foreground window's
// process/thread/class/image, this thread's focus/kill-focus and
// gesture ages, the last-input age and any pending English choice.
// That is the discriminating evidence a shell-foreground or
// recent-thread-focus guard would need; without it such a guard is
// indistinguishable from the guardless persist slice P removed.
// Diagnostics opt-in only: with SUBORNO_TSF_DIAGNOSTICS unset this
// returns before any window/process query, so production cost is
// one cached empty-string check. Behaviour is unchanged.
void TraceSwitchContextIdentity(const char *context, ULONGLONG threadFocusTick,
                                ULONGLONG threadKillFocusTick,
                                ULONGLONG winSpaceGestureTick) noexcept {
  if (DiagnosticPath().empty()) {
    return;
  }
  const HWND foreground = GetForegroundWindow();
  DWORD foregroundPid = 0;
  const DWORD foregroundTid = foreground ? GetWindowThreadProcessId(foreground, &foregroundPid) : 0;
  std::array<wchar_t, 64> windowClass{};
  if (foreground) {
    GetClassNameW(foreground, windowClass.data(), static_cast<int>(windowClass.size()));
  }
  std::array<wchar_t, MAX_PATH> image{};
  if (foregroundPid != 0) {
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, foregroundPid);
    if (process) {
      DWORD size = static_cast<DWORD>(image.size());
      QueryFullProcessImageNameW(process, 0, image.data(), &size);
      CloseHandle(process);
    }
  }
  const std::wstring_view imagePath(image.data());
  const auto slash = imagePath.find_last_of(L'\\');
  const std::wstring_view imageBase =
      slash == std::wstring_view::npos ? imagePath : imagePath.substr(slash + 1);
  std::array<char, 128> classUtf8{};
  WideCharToMultiByte(CP_UTF8, 0, windowClass.data(), -1, classUtf8.data(),
                      static_cast<int>(classUtf8.size()), nullptr, nullptr);
  std::array<char, 128> imageUtf8{};
  WideCharToMultiByte(CP_UTF8, 0, imageBase.data(), static_cast<int>(imageBase.size()),
                      imageUtf8.data(), static_cast<int>(imageUtf8.size()) - 1, nullptr, nullptr);
  LASTINPUTINFO lastInput{sizeof(LASTINPUTINFO), 0};
  const long long lastInputAgeMs =
      GetLastInputInfo(&lastInput)
          ? static_cast<long long>(static_cast<DWORD>(GetTickCount64()) - lastInput.dwTime)
          : -1LL;
  SettingsStore::PendingEnglishChoice pending;
  const bool hasPending = SettingsStore::ReadPendingEnglishChoice(pending);
  const ULONGLONG now = GetTickCount64();
  const auto ageMs = [now](ULONGLONG tick) noexcept {
    return tick != 0 ? static_cast<long long>(now - tick) : -1LL;
  };
  char phase[512]{};
  std::snprintf(phase, sizeof(phase),
                "SwitchContextProbe context=%s foregroundPid=%lu foregroundTid=%lu "
                "foregroundClass=%s foregroundImage=%s foregroundThread=%d ownHost=%d "
                "threadFocusAgeMs=%lld threadKillFocusAgeMs=%lld gestureAgeMs=%lld "
                "lastInputAgeMs=%lld pendingPid=%lu pendingAgeMs=%lld",
                context, static_cast<unsigned long>(foregroundPid),
                static_cast<unsigned long>(foregroundTid), classUtf8.data(), imageUtf8.data(),
                IsForegroundThread() ? 1 : 0, IsOwnHostProcess() ? 1 : 0, ageMs(threadFocusTick),
                ageMs(threadKillFocusTick), ageMs(winSpaceGestureTick), lastInputAgeMs,
                hasPending ? static_cast<unsigned long>(pending.processId) : 0UL,
                hasPending ? static_cast<long long>(settings_detail::PendingEnglishAgeMs(
                                 pending, static_cast<std::uint32_t>(now)))
                           : -1LL);
  TraceTsfActivation(phase);
  FlushTsfDiagnostics();
}

// Makes a Windows profile switch (Win+Space / Alt+Shift to English, or
// back to Suborno) behave like choosing English/Bangla in the Top Bar:
// the persisted mode follows the user's choice, so the foreground
// watcher -- which re-checks persisted mode on every foreground event
// and every retry -- respects it instead of reactivating Bangla.
// Returns true when the persisted mode now equals the choice (saved, or
// already there); false when the guard rejected the context or the save
// failed, so callers do not clear a pending choice over a mode that was
// never persisted. The deliberate-switch guard lives HERE, identical on
// every path: call sites supply identity/policy proof (which profile,
// which direction) and the gesture tick, never their own divergent
// own-host/foreground/Win pre-guards -- those had drifted apart (the
// Bangla paths rejected the recent-gesture context the English paths
// accepted, and one English path required foreground alone).
bool PersistProfileChoice(bool banglaMode, const char *caller,
                          ULONGLONG winSpaceGestureTick) noexcept {
  // English direction needs positive switch proof, not foreground
  // alone: switching to an already-open app whose thread still has
  // English active deactivates Suborno in the app being left while
  // that thread is still foreground at delivery, so a foreground-only
  // guard persists English on a plain app switch (real-PC proof
  // 2026-12-25, latest build: Top Bar flipped to English on every
  // app change). Win held / a recorded Win+Space or Alt+Shift
  // gesture is the positive proof; foreground-only English falls to
  // the pending choice, which resolves English only when the same
  // app stays foreground (mouse switcher) and cancels on app switch.
  if (!banglaMode && !IsOwnHostProcess() && !IsWinHeld() && !IsWinSpaceHeld() &&
      !(winSpaceGestureTick != 0 && GetTickCount64() - winSpaceGestureTick < 3000)) {
    char weakPhase[192]{};
    std::snprintf(weakPhase, sizeof(weakPhase),
                  "PersistProfileChoice caller=%s want=0 deferred (foreground-only, "
                  "pending choice decides)",
                  caller);
    TraceTsfActivation(weakPhase);
    FlushTsfDiagnostics();
    // Record the pending choice here too: Deactivate may already have
    // run (or never runs for this sink), and without a token the
    // same-pid resolution that learns a mouse-switcher English choice
    // has nothing to resolve. On an app switch the host cancels this
    // token as other-pid and reactivates Bangla instead.
    SettingsStore::WritePendingEnglishChoice(GetCurrentProcessId());
    return false;
  }
  if (!IsDeliberateSwitchContext(winSpaceGestureTick)) {
    char guardPhase[192]{};
    std::snprintf(guardPhase, sizeof(guardPhase),
                  "PersistProfileChoice caller=%s want=%d ignored (own-host/background)", caller,
                  banglaMode ? 1 : 0);
    TraceTsfActivation(guardPhase);
    FlushTsfDiagnostics();
    return false;
  }
  auto settings = SettingsStore::Load();
  char phase[256]{};
  std::snprintf(phase, sizeof(phase),
                "PersistProfileChoice caller=%s want=%d before=%d foregroundThread=%d winHeld=%d "
                "winSpaceHeld=%d",
                caller, banglaMode ? 1 : 0, settings.imeEnabled ? 1 : 0,
                IsForegroundThread() ? 1 : 0, IsWinHeld() ? 1 : 0, IsWinSpaceHeld() ? 1 : 0);
  TraceTsfActivation(phase);
  if (settings.imeEnabled == banglaMode) {
    TraceTsfActivation("PersistProfileChoice noop already-desired");
    FlushTsfDiagnostics();
    return true;
  }
  settings.imeEnabled = banglaMode;
  const bool saved = SettingsStore::Save(settings);
  TraceTsfActivation(saved ? "PersistProfileChoice saved" : "PersistProfileChoice SAVE-FAILED",
                     saved ? S_OK : E_FAIL);
  FlushTsfDiagnostics();
  if (saved) {
    SettingsStore::NotifySettingsChanged();
  }
  return saved;
}
} // namespace

STDMETHODIMP SubornoTSF::ActivateEx(ITfThreadMgr *pThreadMgr, TfClientId tfClientId,
                                    DWORD dwFlags) {
  return com::InvokeComBoundary([this, pThreadMgr, tfClientId, dwFlags] {
    return ActivateExImpl(pThreadMgr, tfClientId, dwFlags);
  });
}

HRESULT SubornoTSF::ActivateExImpl(ITfThreadMgr *pThreadMgr, TfClientId tfClientId, DWORD dwFlags) {
  TraceTsfActivation("ActivateEx begin");
  if (!pThreadMgr) {
    TraceTsfActivation("ActivateEx null thread manager", E_INVALIDARG);
    return E_INVALIDARG;
  }
  // Suborno is (re)activating here: cancel this process's own pending
  // English choice, never another app's (see helper above). A failed
  // activation above must not clear anything either.
  ClearPendingEnglishChoiceIfOwnProcess();

  pThreadMgr_ = pThreadMgr;
  pThreadMgr_->AddRef();
  tfClientId_ = tfClientId;
  activateFlags_ = dwFlags;

  InitEngineResources();
  // Returning to Suborno with Win+Space has the same released-Space
  // timing as leaving it: Space (and usually Win) is already up when
  // ActivateEx runs, so a key-state check cannot prove the choice.
  // Activation in the foreground thread while persisted mode is off is
  // the user's external selection (Win+Space, mouse switcher, or
  // Alt+Shift): every internal activation path either persists Bangla
  // mode first (Top Bar / Ctrl+Alt+B), checks it before activating
  // (foreground watcher and retry chain), or does not activate at all
  // when mode is off (startup / install session). The startup mode
  // preference is applied once by the host at session start and is
  // never consulted here: consulting it per activation made LastState
  // force Bangla in every new app after a deliberate English choice.
  // An explicit switch back to Suborno wins; the deliberate-switch
  // guard inside PersistProfileChoice is the proof (foreground thread,
  // Win held, or recent Win+Space gesture -- never own-host, never
  // background session-activation fan-out).
  const auto persisted = SettingsStore::Load();
  if (!persisted.imeEnabled) {
    TraceTsfActivation("ActivateEx with mode off: Bangla choice if deliberate");
    PersistProfileChoice(true, "ActivateEx-external", winSpaceGestureTick_);
  }
  ReloadSettings();
  StartSettingsWatcher();
  TraceTsfActivation(g_isImeEnabled.load() ? "ActivateEx IME enabled" : "ActivateEx IME disabled");

  if (!InitThreadMgrEventSink()) {
    TraceTsfActivation("InitThreadMgrEventSink failed", E_FAIL);
    Deactivate();
    return E_FAIL;
  }
  TraceTsfActivation("InitThreadMgrEventSink succeeded");

  if (!InitKeyEventSink()) {
    TraceTsfActivation("InitKeyEventSink failed", E_FAIL);
    Deactivate();
    return E_FAIL;
  }
  TraceTsfActivation("InitKeyEventSink succeeded");

  if (!InitPreservedKeys()) {
    TraceTsfActivation("InitPreservedKeys failed", E_FAIL);
    Deactivate();
    return E_FAIL;
  }
  TraceTsfActivation(preservedKeyRegistered_ ? "InitPreservedKeys succeeded"
                                             : "InitPreservedKeys not preserved");

  // Auxiliary only: failure must not kill typing (key sink already live).
  if (!InitActiveLanguageProfileNotifySink()) {
    TraceTsfActivation("InitActiveLanguageProfileNotifySink failed (non-fatal)", E_FAIL);
  } else {
    TraceTsfActivation("InitActiveLanguageProfileNotifySink succeeded");
  }

  // Auxiliary only: failure must not kill typing (key sink already live).
  // This sink is how a Win+Space switch to English is learned after
  // Space is released; without it the watcher overrides the choice.
  if (!InitProfileActivationSink()) {
    TraceTsfActivation("InitProfileActivationSink failed (non-fatal)", E_FAIL);
  } else {
    TraceTsfActivation("InitProfileActivationSink succeeded");
  }

  // Auxiliary only: failure must not kill typing (key sink already live).
  if (!InitThreadFocusSink()) {
    TraceTsfActivation("InitThreadFocusSink failed (non-fatal)", E_FAIL);
  } else {
    TraceTsfActivation("InitThreadFocusSink succeeded");
  }

  // Auxiliary only: failure must not kill typing (key sink already live).
  if (!InitDisplayAttributeGuidAtom()) {
    TraceTsfActivation("InitDisplayAttributeGuidAtom failed (non-fatal)", E_FAIL);
  } else {
    TraceTsfActivation("InitDisplayAttributeGuidAtom succeeded");
  }

  if (!InitFunctionProvider()) {
    TraceTsfActivation("InitFunctionProvider failed", E_FAIL);
    Deactivate();
    return E_FAIL;
  }
  TraceTsfActivation("InitFunctionProvider succeeded");

  if (!InitLanguageBar()) {
    TraceTsfActivation("InitLanguageBar failed", E_FAIL);
  } else {
    TraceTsfActivation("InitLanguageBar succeeded");
  }

  ITfDocumentMgr *pDocMgrFocus = nullptr;
  if (SUCCEEDED(pThreadMgr_->GetFocus(&pDocMgrFocus)) && pDocMgrFocus) {
    InitTextEditSink(pDocMgrFocus);
    pDocMgrFocus->Release();
  }

  CandidateWindow::GetInstance().SetOnSelect(
      [this](size_t idx) {
        if (pContext_) {
          // Capture the context by value: the queued async session keeps
          // it (and this instance) alive, while the pContext_ member is
          // released and nulled by EndComposition/Deactivate and must not
          // be re-read when the session eventually runs.
          ITfContext *ctx = pContext_;
          RunEditSession(ctx, tfClientId_, TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, this,
                         [this, ctx, idx](TfEditCookie ec) {
                           if (pContext_ != ctx) {
                             // Composition already committed/cancelled or
                             // the instance deactivated while queued.
                             return S_OK;
                           }
                           return DoEditSessionCandidateSelect(ec, ctx, idx, false);
                         });
        } else if (showingNextWordPredictions_ && pThreadMgr_) {
          ITfDocumentMgr *pDoc = nullptr;
          ITfContext *pTopCtx = nullptr;
          if (SUCCEEDED(pThreadMgr_->GetFocus(&pDoc)) && pDoc) {
            if (SUCCEEDED(pDoc->GetTop(&pTopCtx)) && pTopCtx) {
              const std::wstring wCand = CandidateWindow::GetInstance().GetCandidate(idx);
              const std::string utf8 = WideToUtf8(wCand);
              showingNextWordPredictions_ = false;
              CandidateWindow::GetInstance().ClearCandidates();
              if (!utf8.empty()) {
                RunEditSession(
                    pTopCtx, tfClientId_, TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, this,
                    [this, pTopCtx, utf8](TfEditCookie ec) {
                      const HRESULT hr = DoEditSessionDirectUtf8(ec, pTopCtx, utf8 + " ");
                      if (SUCCEEDED(hr)) {
                        TraceKeyStage("stage8 commit", pTopCtx, 0, "next-word-prediction-inserted");
                        FlushTsfDiagnostics();
                      }
                      return hr;
                    });
              }
              pTopCtx->Release();
            }
            pDoc->Release();
          }
        }
      },
      this);

  TraceActiveProfileIdentity("stage1 ActivateEx");
  TraceKeyStage("stage1-3 ActivateEx active-profile", nullptr, 0,
                g_isImeEnabled.load() ? "imeEnabled-true" : "imeEnabled-FALSE");
  SyncKeyboardOpenCloseCompartment();
  // Ready barrier: publish only now, at the end of a successful
  // ActivateEx on THIS target thread, with the key sink live and
  // the compartment synced. The host bounded-waits on this token
  // instead of blindly re-activating; host-thread GetActiveProfile
  // success alone never proved this thread was ready. Failure to
  // publish only loses the proof (host falls back to its bounded
  // chain), never typing.
  SettingsStore::PublishTargetReady(GetCurrentProcessId(), GetCurrentThreadId());
  TraceTsfActivation("ActivateEx completed");
  // Evidence must be observable while this thread stays active and
  // focused: the buffer otherwise flushes only at 8 KiB, on focus loss,
  // or on Deactivate, so a ready-check polling the diagnostic file can
  // never see ActivateEx evidence for a healthy foreground target
  // (CI #1178/#1179: lines appeared only together with Deactivate).
  // Opt-in diagnostics only, once per activation, never per keystroke.
  FlushTsfDiagnostics();
  return S_OK;
}

STDMETHODIMP SubornoTSF::Deactivate() {
  return com::InvokeComBoundary([this] { return DeactivateImpl(); });
}

HRESULT SubornoTSF::DeactivateImpl() {
  char deactivatePhase[256]{};
  std::snprintf(deactivatePhase, sizeof(deactivatePhase),
                "Deactivate called foregroundThread=%d winHeld=%d winSpaceHeld=%d "
                "gestureAgeMs=%lld",
                IsForegroundThread() ? 1 : 0, IsWinHeld() ? 1 : 0, IsWinSpaceHeld() ? 1 : 0,
                winSpaceGestureTick_ != 0
                    ? static_cast<long long>(GetTickCount64() - winSpaceGestureTick_)
                    : -1LL);
  TraceTsfActivation(deactivatePhase);
  FlushTsfDiagnostics();
  StopSettingsWatcher();
  // This thread is no longer ready: CAS-clear only our own token so
  // a newer activation's proof (same or another thread) survives.
  SettingsStore::ClearTargetReadyIfOwnThread(GetCurrentProcessId(), GetCurrentThreadId());
  // CI evidence 2026-12-24 (run 51595934292): Win+Space to English
  // produced exactly one Deactivate in the foreground Notepad thread
  // (foregroundThread=1, winHeld=0, gestureAgeMs=-1) and NO
  // keyboard-layout profile-activation sink callback at all -- the
  // sink is unadvised here in Deactivate before English activates, so
  // waiting for that callback can never learn the choice. Foreground
  // Deactivate is therefore the deliberate-switch signal: profile
  // deactivation in the thread the user is typing in only happens on
  // an input switch (Win+Space / Alt+Shift / mouse switcher), not on
  // focus churn (Top Bar click deactivates behind a non-foreground
  // thread, foregroundThread=0). App-close deactivation is covered by
  // the E2E close/reopen leg asserting mode stays Bangla.
  // Close discriminator (CI 51598744389/51600143191: foreground
  // Deactivate alone also fires when Notepad closes, flipping mode
  // off for the next app): ask this thread who is active NOW. On a
  // Win+Space switch the incoming English layout is already the
  // active profile; on app close Suborno is still active while the
  // thread tears down. Only the former is a deliberate choice.
  bool activeIsSuborno = true;
  {
    ITfInputProcessorProfileMgr *manager = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfInputProcessorProfileMgr,
                                   reinterpret_cast<void **>(&manager))) &&
        manager) {
      TF_INPUTPROCESSORPROFILE active{};
      const HRESULT activeResult = manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &active);
      manager->Release();
      char activePhase[256]{};
      std::snprintf(activePhase, sizeof(activePhase),
                    "Deactivate active-profile type=%lu langid=0x%04X clsidData1=0x%08lX "
                    "profileData1=0x%08lX",
                    static_cast<unsigned long>(active.dwProfileType),
                    static_cast<unsigned>(active.langid),
                    static_cast<unsigned long>(active.clsid.Data1),
                    static_cast<unsigned long>(active.guidProfile.Data1));
      TraceTsfActivation(activePhase, activeResult);
      FlushTsfDiagnostics();
      // S_FALSE discriminator: GetActiveProfile returns S_FALSE
      // when NO profile is active (thread teardown/app close) and
      // S_FALSE passes SUCCEEDED(), so the zeroed profile read as
      // "other profile active" and recorded a pending English
      // choice for a plain close. Only S_OK proves an incoming
      // profile exists; S_FALSE/FAILED keep activeIsSuborno and
      // write nothing (same rule as DiagnoseActiveKeyboardProfile).
      if (activeResult == S_OK) {
        activeIsSuborno = IsEqualCLSID(active.clsid, SubornoTSFCLSID) &&
                          IsEqualGUID(active.guidProfile, GuidProfileSuborno);
      }
    }
  }
  TraceSwitchContextIdentity("Deactivate", lastThreadFocusTick_, lastThreadKillFocusTick_,
                             winSpaceGestureTick_);
  if (!activeIsSuborno && IsDeliberateSwitchContext(winSpaceGestureTick_)) {
    TraceTsfActivation("Deactivate in foreground, other profile active: pending English");
    SettingsStore::WritePendingEnglishChoice(GetCurrentProcessId());
    FlushTsfDiagnostics();
  }
  RequestSimpleCommit();
  showingNextWordPredictions_ = false;
  // The candidate window is a process-wide singleton that outlives this
  // instance; its select handler captures `this`, so it must be cleared
  // here or a later click would call into a deactivated/freed instance.
  // Owner-checked: another instance's handler is left untouched.
  CandidateWindow::GetInstance().ClearOnSelect(this);
  CandidateWindow::GetInstance().ClearCandidates();
  CandidateWindow::GetInstance().Destroy();

  UninitLanguageBar();
  UninitFunctionProvider();
  InitTextEditSink(nullptr);
  UninitThreadFocusSink();
  UninitProfileActivationSink();
  UninitActiveLanguageProfileNotifySink();
  UninitPreservedKeys();
  UninitKeyEventSink();
  UninitThreadMgrEventSink();

  if (pComposition_ || !engine_.RawKeys().empty()) {
    // RequestSimpleCommit above did not run or its write failed:
    // releasing the composition alone would leave the engine holding
    // raw keys for the next activation of this instance.
    DropStaleCompositionState("deactivate-commit-failed");
  } else if (pContext_) {
    pContext_->Release();
    pContext_ = nullptr;
  }
  if (pThreadMgr_) {
    pThreadMgr_->Release();
    pThreadMgr_ = nullptr;
  }
  tfClientId_ = TF_CLIENTID_NULL;
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnInitDocumentMgr(_In_ ITfDocumentMgr * /*pDocMgr*/) {
  return S_OK;
}
STDMETHODIMP SubornoTSF::OnUninitDocumentMgr(_In_ ITfDocumentMgr * /*pDocMgr*/) {
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnSetFocus(_In_ ITfDocumentMgr *pDocMgrFocus,
                                    _In_ ITfDocumentMgr *pDocMgrPrevFocus) {
  return com::InvokeComBoundary([this, pDocMgrFocus, pDocMgrPrevFocus] {
    return OnSetFocusImpl(pDocMgrFocus, pDocMgrPrevFocus);
  });
}

HRESULT SubornoTSF::OnSetFocusImpl(ITfDocumentMgr *pDocMgrFocus,
                                   ITfDocumentMgr * /*pDocMgrPrevFocus*/) {
  TraceTsfActivation(pDocMgrFocus ? "OnSetFocus document manager"
                                  : "OnSetFocus null document manager");
  if (pDocMgrFocus != nullptr) {
    // Native focus lifecycle: this instance owns the newly focused
    // document, so reload the latest internal layout/mode from HKCU.
    // This never activates the TIP in another app; Windows default-TIP
    // selection decides which profile a thread starts with.
    ReloadSettings();
    // Mode state sync: the keyboard open/close compartment must mirror
    // the fresh registry mode on every focus gain, even when the
    // in-memory value did not change (an external compartment change
    // would otherwise leave this thread stale).
    if (pThreadMgr_) {
      SyncKeyboardOpenCloseCompartment();
    }
  }
  InitTextEditSink(pDocMgrFocus);
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnPushContext(_In_ ITfContext * /*pContext*/) {
  return S_OK;
}
STDMETHODIMP SubornoTSF::OnPopContext(_In_ ITfContext * /*pContext*/) {
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnEndEdit(_In_ ITfContext * /*pContext*/, TfEditCookie /*ecReadOnly*/,
                                   _In_ ITfEditRecord * /*pEditRecord*/) {
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnSetFocus(BOOL fForeground) {
  return com::InvokeComBoundary([this, fForeground] { return OnSetFocusImpl(fForeground); });
}

HRESULT SubornoTSF::OnSetFocusImpl(BOOL fForeground) {
  TraceTsfActivation(fForeground ? "OnSetFocus key sink foreground"
                                 : "OnSetFocus key sink background");
  if (!fForeground) {
    FlushTsfDiagnostics();
    RequestSimpleCommit();
    showingNextWordPredictions_ = false;
    CandidateWindow::GetInstance().Hide();
  } else {
    // Keyboard focus gained: synchronize the internal layout with the
    // latest Top Bar selection before the next keystroke.
    ReloadSettings();
    if (pThreadMgr_) {
      SyncKeyboardOpenCloseCompartment();
    }
  }
  return S_OK;
}

bool SubornoTSF::IsKeyboardDisabled(ITfContext *pContext) const {
  // These compartments are scoped to the focused ITfContext, not ITfThreadMgr.
  // Reading them from the thread manager can report stale or unrelated state
  // and incorrectly allow raw keystrokes to bypass the active text service.
  if (!pThreadMgr_ || !pContext)
    return true;

  BOOL disabled = FALSE;
  Compartment compDisabled(pContext, tfClientId_, GUID_COMPARTMENT_KEYBOARD_DISABLED);
  const HRESULT disabledResult = compDisabled.GetBool(disabled);
  if (SUCCEEDED(disabledResult) && disabled)
    return true;

  BOOL emptyContext = FALSE;
  Compartment compEmpty(pContext, tfClientId_, GUID_COMPARTMENT_EMPTYCONTEXT);
  const HRESULT emptyContextResult = compEmpty.GetBool(emptyContext);
  return SUCCEEDED(emptyContextResult) && emptyContext;
}

wchar_t SubornoTSF::TranslateVirtualKey(UINT vk) const {
  // Own US QWERTY table only. Never LoadKeyboardLayout/ToUnicodeEx here:
  // loading the English layout inside OnTestKeyDown deactivated the
  // Bangla profile on the user PC and ate the first letter (2026-12-23,
  // see UsQwertyKey.h).
  const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
  bool capsLock = (GetKeyState(VK_CAPITAL) & 0x0001) != 0;
  if (engine_.GetSettings().ignoreCapsLock) {
    capsLock = false;
  }
  return static_cast<wchar_t>(suborno::engine::UsQwertyChar(vk, shift, capsLock));
}

bool SubornoTSF::IsToggleShortcut(WPARAM wParam) const {
  const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
  const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
  const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
  const bool win = ((GetKeyState(VK_LWIN) & 0x8000) != 0) || ((GetKeyState(VK_RWIN) & 0x8000) != 0);

  // Ctrl+Alt+B is deliberately not handled here: the desktop host owns
  // it through RegisterHotKey so the toggle works in every app, including
  // one still on the US layout where this key sink never sees the key.
  // Handling it here as well would double-toggle where Suborno is active.

  using suborno::engine::LayoutShortcut;
  switch (engine_.GetSettings().layoutShortcut) {
  case LayoutShortcut::F1:
    return (wParam == VK_F1) && !ctrl && !alt && !shift;
  case LayoutShortcut::F2:
    return (wParam == VK_F2) && !ctrl && !alt && !shift;
  case LayoutShortcut::F3:
    return (wParam == VK_F3) && !ctrl && !alt && !shift;
  case LayoutShortcut::F4:
    return (wParam == VK_F4) && !ctrl && !alt && !shift;
  case LayoutShortcut::F10:
    return (wParam == VK_F10) && !ctrl && !alt && !shift;
  case LayoutShortcut::F12:
    return (wParam == VK_F12) && !ctrl && !alt && !shift;
  case LayoutShortcut::CtrlSpace:
    return (wParam == VK_SPACE) && ctrl && !alt && !shift;
  case LayoutShortcut::AltShift:
    return (wParam == VK_SHIFT) && alt && !ctrl;
  case LayoutShortcut::WinSpace:
    return (wParam == VK_SPACE) && win && !ctrl && !alt;
  case LayoutShortcut::CtrlAltB:
    // Owned by the desktop host hotkey (see above); never double-toggle.
    return false;
  default:
    return false;
  }
}

SubornoTSF::KeyAction SubornoTSF::ClassifyKeyDown(ITfContext *pContext, WPARAM wParam,
                                                  char &outAscii, size_t &outCandIdx,
                                                  const char **outReason) const {
  outAscii = '\0';
  outCandIdx = 0;
  const auto reason = [outReason](const char *value) {
    if (outReason)
      *outReason = value;
  };
  reason("unclassified");
  if (IsKeyboardDisabled(pContext)) {
    reason("keyboard-disabled-or-empty-context");
    return KeyAction::None;
  }

  if (IsToggleShortcut(wParam)) {
    return KeyAction::ToggleIme;
  }

  const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
  const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
  const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

  if (ctrl) {
    if (g_isImeEnabled.load() && wParam == VK_BACK && IsComposing()) {
      reason("ctrl-backspace-cancel");
      return KeyAction::Cancel;
    }
    reason("ctrl-chord");
    return KeyAction::None;
  }
  if (alt || !g_isImeEnabled.load()) {
    reason(alt ? "alt-chord" : "ime-mode-off");
    return KeyAction::None;
  }

  const auto &st = engine_.GetSettings();

  if (CandidateWindow::GetInstance().IsVisible()) {
    if (wParam == VK_UP || wParam == VK_LEFT) {
      if (showingNextWordPredictions_ ||
          st.orientation == suborno::engine::CandidateOrientation::Horizontal || wParam == VK_UP) {
        return KeyAction::CandidatePrev;
      }
    }
    if (wParam == VK_DOWN || wParam == VK_TAB ||
        (wParam == VK_RIGHT &&
         st.orientation == suborno::engine::CandidateOrientation::Horizontal)) {
      return KeyAction::CandidateNext;
    }
    if (st.selectCandidateWithNumbers && !shift && wParam >= '1' && wParam <= '9') {
      const size_t idx = static_cast<size_t>(wParam - '1');
      if (idx < CandidateWindow::GetInstance().GetCandidateCount()) {
        outCandIdx = idx;
        return KeyAction::CandidateSelect;
      }
    }
    if (IsComposing() && (wParam == VK_SPACE || wParam == VK_RETURN)) {
      return KeyAction::CommitAndForward;
    }
    if (showingNextWordPredictions_ && wParam == VK_ESCAPE) {
      return KeyAction::Cancel;
    }
  }

  if (IsComposing()) {
    if (wParam == VK_BACK)
      return KeyAction::Backspace;
    if (wParam == VK_ESCAPE)
      return KeyAction::Cancel;
    if (wParam == VK_RETURN || wParam == VK_SPACE)
      return KeyAction::CommitAndForward;
    if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_HOME || wParam == VK_END) {
      return KeyAction::CommitAndForward;
    }
  }

  if (st.mapNumpadToBanglaNumbers && wParam >= VK_NUMPAD0 && wParam <= VK_NUMPAD9) {
    outAscii = static_cast<char>('0' + (wParam - VK_NUMPAD0));
    return KeyAction::NumpadDigit;
  }

  const wchar_t wch = TranslateVirtualKey(static_cast<UINT>(wParam));
  if (wch >= 0x21 && wch <= 0x7E) {
    outAscii = static_cast<char>(wch);
    reason("input-char");
    return KeyAction::InputChar;
  }
  reason("untranslatable-key");
  return KeyAction::None;
}

STDMETHODIMP SubornoTSF::OnTestKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam,
                                       BOOL *pIsEaten) {
  if (pIsEaten != nullptr) {
    *pIsEaten = FALSE;
  }
  return com::InvokeComBoundary([this, pContext, wParam, lParam, pIsEaten] {
    return OnTestKeyDownImpl(pContext, wParam, lParam, pIsEaten);
  });
}

HRESULT SubornoTSF::OnTestKeyDownImpl(ITfContext *pContext, WPARAM wParam, LPARAM /*lParam*/,
                                      BOOL *pIsEaten) {
  if (!pIsEaten)
    return E_INVALIDARG;

  // TSF invokes OnTestKeyDown before OnKeyDown. Refresh the shared user dictionary
  // here as well as persisted mode: the active TSF instance can live in another client
  // process and does not receive the Layout Editor's profile-refresh notification.
  ReloadAutoCorrectDictionaryIfChanged();
  ReloadSettings();
  if ((wParam == VK_SHIFT && (GetAsyncKeyState(VK_MENU) & 0x8000) != 0) ||
      (wParam == VK_MENU && (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0)) {
    // Alt+Shift gesture: same positive switch proof as Win+Space, so
    // the English direction of PersistProfileChoice can tell a real
    // switch from an app-switch deactivation.
    winSpaceGestureTick_ = GetTickCount64();
    TraceTsfActivation("Alt+Shift gesture recorded in target thread");
    FlushTsfDiagnostics();
  }
  if (wParam == VK_SPACE && IsWinHeld()) {
    // Win+Space gesture seen in the target thread: the switch commits
    // on Win release, when Space is already up and the switcher UI owns
    // foreground, so Deactivate/onActivated guards alone miss it.
    winSpaceGestureTick_ = GetTickCount64();
    TraceTsfActivation("Win+Space gesture recorded in target thread");
    FlushTsfDiagnostics();
  }

  char ch = '\0';
  size_t candIdx = 0;
  const char *reason = "unclassified";
  *pIsEaten =
      (ClassifyKeyDown(pContext, wParam, ch, candIdx, &reason) != KeyAction::None) ? TRUE : FALSE;
  TraceKeyStage(*pIsEaten ? "stage4-5 OnTestKeyDown eaten" : "stage4-6 OnTestKeyDown REJECTED",
                pContext, wParam, reason);
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam,
                                   BOOL *pIsEaten) {
  if (pIsEaten != nullptr) {
    *pIsEaten = FALSE;
  }
  return com::InvokeComBoundary([this, pContext, wParam, lParam, pIsEaten] {
    return OnKeyDownImpl(pContext, wParam, lParam, pIsEaten);
  });
}

HRESULT SubornoTSF::OnKeyDownImpl(ITfContext *pContext, WPARAM wParam, LPARAM /*lParam*/,
                                  BOOL *pIsEaten) {
  if (!pIsEaten)
    return E_INVALIDARG;

  // Reload here as well as in OnTestKeyDown: with a single TSF profile a
  // layout switch does not reactivate this instance, and not every app runs
  // the test-key phase before delivering the key. The registry settings are
  // the source of truth for the internal layout.
  ReloadAutoCorrectDictionaryIfChanged();
  ReloadSettings();
  if ((wParam == VK_SHIFT && (GetAsyncKeyState(VK_MENU) & 0x8000) != 0) ||
      (wParam == VK_MENU && (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0)) {
    // Alt+Shift gesture: same positive switch proof as Win+Space, so
    // the English direction of PersistProfileChoice can tell a real
    // switch from an app-switch deactivation.
    winSpaceGestureTick_ = GetTickCount64();
    TraceTsfActivation("Alt+Shift gesture recorded in target thread");
    FlushTsfDiagnostics();
  }
  if (wParam == VK_SPACE && IsWinHeld()) {
    // Win+Space gesture seen in the target thread: the switch commits
    // on Win release, when Space is already up and the switcher UI owns
    // foreground, so Deactivate/onActivated guards alone miss it.
    winSpaceGestureTick_ = GetTickCount64();
    TraceTsfActivation("Win+Space gesture recorded in target thread");
    FlushTsfDiagnostics();
  }

  char ch = '\0';
  size_t candIdx = 0;
  const char *reason = "unclassified";
  const KeyAction action = ClassifyKeyDown(pContext, wParam, ch, candIdx, &reason);
  *pIsEaten = (action != KeyAction::None) ? TRUE : FALSE;
  TraceKeyStage(*pIsEaten ? "stage4-5 OnKeyDown eaten" : "stage4-6 OnKeyDown REJECTED", pContext,
                wParam, reason);

  switch (action) {
  case KeyAction::ToggleIme:
    ToggleImeFromUi();
    break;
  case KeyAction::InputChar:
    // Synchronous: async char sessions can lag behind the synchronous
    // space commit, which then commits an empty composition and the
    // document stays empty (CI Notepad Borno: expected text, got '').
    showingNextWordPredictions_ = false;
    RunEditSessionSyncWithAsyncFallback(
        pContext, tfClientId_, this,
        [this, pContext, ch](TfEditCookie ec) { return DoEditSessionChar(ec, pContext, ch); });
    break;
  case KeyAction::NumpadDigit: {
    const char *bn = suborno::engine::MapAsciiDigitToBanglaUtf8(ch);
    if (bn) {
      showingNextWordPredictions_ = false;
      const std::string utf8(bn);
      RunEditSessionSyncWithAsyncFallback(
          pContext, tfClientId_, this, [this, pContext, utf8](TfEditCookie ec) {
            if (IsComposing()) {
              DoEditSessionCommit(ec, pContext, false);
            }
            const HRESULT hr = DoEditSessionDirectUtf8(ec, pContext, utf8);
            if (SUCCEEDED(hr)) {
              TraceKeyStage("stage8 commit", pContext, 0, "numpad-digit-bengali-unicode-inserted");
              FlushTsfDiagnostics();
            }
            return hr;
          });
    }
    break;
  }
  case KeyAction::Backspace:
    RunEditSessionSyncWithAsyncFallback(
        pContext, tfClientId_, this,
        [this, pContext](TfEditCookie ec) { return DoEditSessionBackspace(ec, pContext); });
    break;
  case KeyAction::Cancel:
    showingNextWordPredictions_ = false;
    RunEditSessionSyncWithAsyncFallback(
        pContext, tfClientId_, this,
        [this, pContext](TfEditCookie ec) { return DoEditSessionCancel(ec, pContext); });
    break;
  case KeyAction::Commit:
    RunEditSessionSyncWithAsyncFallback(
        pContext, tfClientId_, this,
        [this, pContext](TfEditCookie ec) { return DoEditSessionCommit(ec, pContext, false); });
    break;
  case KeyAction::CommitAndForward: {
    const bool showNextWordPredictions = (wParam == VK_SPACE);
    const int selIdx = CandidateWindow::GetInstance().IsVisible()
                           ? CandidateWindow::GetInstance().GetSelectedIndex()
                           : 0;
    // Commit synchronously in the TSF key callback.
    //
    // Space is eaten and inserted by the IME itself: returning
    // *pIsEaten = FALSE here does not reliably deliver the space to the
    // application (OnTestKeyDown already reported the key as eaten, so no
    // WM_CHAR is generated; verified in Notepad, where every inter-word
    // space was lost). Other keys (Return, arrows, Home/End) keep the
    // commit-then-forward behaviour so the application performs its own
    // newline/caret movement.
    const bool appendSpace = (wParam == VK_SPACE);
    const HRESULT commitResult = RunEditSession(
        pContext, tfClientId_, TF_ES_SYNC | TF_ES_READWRITE, this,
        [this, pContext, selIdx, showNextWordPredictions, appendSpace](TfEditCookie ec) {
          if (CandidateWindow::GetInstance().IsVisible() && !showingNextWordPredictions_) {
            return DoEditSessionCandidateSelect(ec, pContext, static_cast<size_t>(selIdx),
                                                showNextWordPredictions, appendSpace);
          }
          return DoEditSessionCommit(ec, pContext, showNextWordPredictions, appendSpace);
        });
    if (FAILED(commitResult)) {
      TraceTsfActivation("OnKeyDown commit-before-forward failed", commitResult, wParam);
      *pIsEaten = TRUE;
    } else {
      *pIsEaten = appendSpace ? TRUE : FALSE;
    }
    break;
  }
  case KeyAction::CandidateSelect:
    RunEditSessionSyncWithAsyncFallback(
        pContext, tfClientId_, this, [this, pContext, candIdx](TfEditCookie ec) {
          if (showingNextWordPredictions_) {
            const std::wstring wCand = CandidateWindow::GetInstance().GetCandidate(candIdx);
            const std::string utf8 = WideToUtf8(wCand);
            showingNextWordPredictions_ = false;
            CandidateWindow::GetInstance().ClearCandidates();
            if (!utf8.empty()) {
              const HRESULT hr = DoEditSessionDirectUtf8(ec, pContext, utf8 + " ");
              if (SUCCEEDED(hr)) {
                TraceKeyStage("stage8 commit", pContext, 0, "next-word-prediction-inserted");
                FlushTsfDiagnostics();
              }
              return hr;
            }
            return S_OK;
          }
          return DoEditSessionCandidateSelect(ec, pContext, candIdx, false);
        });
    break;
  case KeyAction::CandidateNext:
    CandidateWindow::GetInstance().SelectNext();
    break;
  case KeyAction::CandidatePrev:
    CandidateWindow::GetInstance().SelectPrev();
    break;
  default:
    break;
  }
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnTestKeyUp(ITfContext * /*pContext*/, WPARAM /*wParam*/,
                                     LPARAM /*lParam*/, BOOL *pIsEaten) {
  if (!pIsEaten)
    return E_INVALIDARG;
  *pIsEaten = FALSE;
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnKeyUp(ITfContext * /*pContext*/, WPARAM /*wParam*/, LPARAM /*lParam*/,
                                 BOOL *pIsEaten) {
  if (!pIsEaten)
    return E_INVALIDARG;
  *pIsEaten = FALSE;
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnPreservedKey(ITfContext *pContext, REFGUID rguid, BOOL *pIsEaten) {
  if (pIsEaten != nullptr) {
    *pIsEaten = FALSE;
  }
  return com::InvokeComBoundary(
      [this, pContext, rguid, pIsEaten] { return OnPreservedKeyImpl(pContext, rguid, pIsEaten); });
}

HRESULT SubornoTSF::OnPreservedKeyImpl(ITfContext * /*pContext*/, REFGUID rguid, BOOL *pIsEaten) {
  if (!pIsEaten)
    return E_INVALIDARG;
  if (IsEqualGUID(rguid, GuidToggleImePreserveKey)) {
    ToggleImeFromUi();
    *pIsEaten = TRUE;
    return S_OK;
  }
  *pIsEaten = FALSE;
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnCompositionTerminated(TfEditCookie ecWrite,
                                                 _In_ ITfComposition *pComposition) {
  return com::InvokeComBoundary(
      [this, ecWrite, pComposition] { return OnCompositionTerminatedImpl(ecWrite, pComposition); });
}

HRESULT SubornoTSF::OnCompositionTerminatedImpl(TfEditCookie /*ecWrite*/,
                                                ITfComposition *pComposition) {
  if (!SameComObject(pComposition_, pComposition)) {
    // Termination of a composition that is no longer current (one
    // abandoned after a context mismatch, or our own EndComposition
    // echoing back): it must not cancel the engine or clear a
    // newer composition started in another context.
    TraceKeyStage("composition-terminated-non-current-ignored", pContext_, 0, "stale-composition");
    return S_OK;
  }
  engine_.ProcessCancel();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
  if (pComposition_) {
    pComposition_->Release();
    pComposition_ = nullptr;
  }
  if (pContext_) {
    pContext_->Release();
    pContext_ = nullptr;
  }
  return S_OK;
}

STDMETHODIMP SubornoTSF::EnumDisplayAttributeInfo(_Out_ IEnumTfDisplayAttributeInfo **ppEnum) {
  if (!ppEnum)
    return E_INVALIDARG;
  *ppEnum = new (std::nothrow)::suborno::tsf::EnumDisplayAttributeInfo();
  return (*ppEnum != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP SubornoTSF::GetDisplayAttributeInfo(_In_ REFGUID guidInfo,
                                                 _Out_ ITfDisplayAttributeInfo **ppInfo) {
  if (!ppInfo)
    return E_INVALIDARG;
  *ppInfo = nullptr;
  if (IsEqualGUID(guidInfo, GuidDisplayAttributeInput)) {
    *ppInfo = new (std::nothrow)
        DisplayAttributeInfo(guidInfo, L"Suborno Composing Input", kInputDisplayAttr);
  } else if (IsEqualGUID(guidInfo, GuidDisplayAttributeConverted)) {
    *ppInfo = new (std::nothrow)
        DisplayAttributeInfo(guidInfo, L"Suborno Converted Text", kConvertedDisplayAttr);
  } else {
    return E_INVALIDARG;
  }
  return (*ppInfo != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP SubornoTSF::OnActivated(_In_ REFCLSID clsid, _In_ REFGUID guidProfile,
                                     _In_ BOOL isActivated) {
  return com::InvokeComBoundary([this, clsid, guidProfile, isActivated] {
    return OnActivatedImpl(clsid, guidProfile, isActivated);
  });
}

HRESULT SubornoTSF::OnActivatedImpl(REFCLSID clsid, REFGUID guidProfile, BOOL isActivated) {
  char langPhase[320]{};
  std::snprintf(langPhase, sizeof(langPhase),
                "OnActivated-langprofile %s clsidData1=0x%08lX profileData1=0x%08lX "
                "foregroundThread=%d winHeld=%d winSpaceHeld=%d gestureAgeMs=%lld",
                isActivated ? "enabled" : "disabled", static_cast<unsigned long>(clsid.Data1),
                static_cast<unsigned long>(guidProfile.Data1), IsForegroundThread() ? 1 : 0,
                IsWinHeld() ? 1 : 0, IsWinSpaceHeld() ? 1 : 0,
                winSpaceGestureTick_ != 0
                    ? static_cast<long long>(GetTickCount64() - winSpaceGestureTick_)
                    : -1LL);
  TraceTsfActivation(langPhase, S_OK, guidProfile.Data1);
  FlushTsfDiagnostics();
  const GUID nullGuid{};
  if (IsEqualCLSID(clsid, nullGuid) && IsEqualGUID(guidProfile, nullGuid)) {
    // Documented language-change notification: identity is NULL, so
    // re-query this thread's active profile instead of ignoring it.
    ITfInputProcessorProfileMgr *manager = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfInputProcessorProfileMgr,
                                   reinterpret_cast<void **>(&manager))) &&
        manager) {
      TF_INPUTPROCESSORPROFILE active{};
      const HRESULT hr = manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &active);
      manager->Release();
      // S_FALSE = no active profile (teardown), not "other profile
      // active": it passes SUCCEEDED() with a zeroed profile, so
      // only S_OK may record a pending English choice here.
      if (hr == S_OK) {
        const bool subornoActive = IsEqualCLSID(active.clsid, SubornoTSFCLSID) &&
                                   IsEqualGUID(active.guidProfile, GuidProfileSuborno);
        TraceTsfActivation(subornoActive ? "OnActivated NULL identity: Suborno active"
                                         : "OnActivated NULL identity: other profile active",
                           hr);
        TraceSwitchContextIdentity("OnActivated-null-identity", lastThreadFocusTick_,
                                   lastThreadKillFocusTick_, winSpaceGestureTick_);
        if (subornoActive) {
          ClearPendingEnglishChoiceIfOwnProcess();
        } else if (IsDeliberateSwitchContext(winSpaceGestureTick_)) {
          SettingsStore::WritePendingEnglishChoice(GetCurrentProcessId());
        }
      }
    }
    FlushTsfDiagnostics();
    return S_OK;
  }
  if (!IsEqualCLSID(clsid, SubornoTSFCLSID))
    return S_OK;

  // Single-profile design: only GuidProfileSuborno is registered. Ignore
  // legacy per-layout GUIDs (…E502-…E505) if a stale registration ever
  // activates one; the layout comes from the registry settings below.
  if (!IsEqualGUID(guidProfile, GuidProfileSuborno))
    return S_OK;

  if (isActivated) {
    // Existing instance re-selected without a fresh ActivateEx:
    // cancel this process's own pending English choice, or the
    // watcher timer would flip English after the user already
    // returned to Bangla. Other processes' choices stay untouched.
    ClearPendingEnglishChoiceIfOwnProcess();
    // Finish the outgoing profile's composition before changing the active layout.
    RequestSimpleCommit();
    showingNextWordPredictions_ = false;
    CandidateWindow::GetInstance().ClearCandidates();

    // An existing TSF instance receives this callback when Windows activates
    // its profile. Refresh the per-user dictionary before the next key event.
    TraceTsfActivation("OnActivated refreshing auto-correct dictionary", S_OK, guidProfile.Data1);
    ReloadAutoCorrectDictionaryIfChanged();

    // The profile no longer encodes the layout: take currentLayout (and
    // every other preference) from the per-user registry settings, which
    // the desktop app owns. Do not write settings back here -- the registry
    // is the source of truth and a write could clobber a concurrent change.
    // Same external-selection rule as ActivateEx, for an existing
    // instance that receives profile activation without a fresh
    // ActivateEx: activation with persisted mode off is the user
    // choosing Suborno again, so Bangla mode follows -- proven by the
    // one deliberate-switch guard inside PersistProfileChoice, with no
    // per-activation startup-preference check. Background activation
    // (session activation reaching other apps) is rejected by that
    // guard; internal paths persist mode on before activating.
    {
      const auto persisted = SettingsStore::Load();
      if (!persisted.imeEnabled) {
        TraceTsfActivation("OnActivated with mode off: Bangla choice if deliberate");
        PersistProfileChoice(true, "OnActivated-langprofile", winSpaceGestureTick_);
      }
    }
    const auto settings = SettingsStore::Load();
    engine_.SetSettings(settings);
    CandidateWindow::GetInstance().ApplySettings(settings);
    SyncGlobalSettings();
    TraceActiveProfileIdentity("stage1 OnActivated");
    TraceKeyStage("stage1-3 OnActivated suborno-selected", nullptr, guidProfile.Data1,
                  g_isImeEnabled.load() ? "imeEnabled-true" : "imeEnabled-FALSE");
    const HRESULT keyboardModeResult = SyncKeyboardOpenCloseCompartment();
    if (FAILED(keyboardModeResult)) {
      TraceTsfActivation("OnActivated keyboard open/close synchronization failed",
                         keyboardModeResult, guidProfile.Data1);
    }

    if (pLangBarButton_) {
      pLangBarButton_->SetStatus(TF_LBI_STATUS_HIDDEN, FALSE);
      pLangBarButton_->UpdateUI();
    }
  } else {
    if (pLangBarButton_) {
      pLangBarButton_->SetStatus(TF_LBI_STATUS_HIDDEN, TRUE);
    }
    // The Suborno profile was deactivated in this thread. When this
    // thread is foreground (or Win is still held mid Win+Space), that
    // is the user switching to English in the app they are typing in:
    // persist English so the foreground watcher and its retry chain
    // stand down instead of reactivating Bangla on focus return.
    // Deactivation while another window is foreground is focus churn
    // (Top Bar click, app switch) and changes nothing.
    TraceSwitchContextIdentity("OnActivated-langprofile-deactivated", lastThreadFocusTick_,
                               lastThreadKillFocusTick_, winSpaceGestureTick_);
    TraceTsfActivation("OnActivated Suborno deactivated: English choice if deliberate");
    if (PersistProfileChoice(false, "OnActivated-langprofile-deactivated", winSpaceGestureTick_)) {
      // English is already persisted explicitly; a pending choice
      // recorded for this same switch must not linger and re-flip
      // the mode after the user re-enables Bangla. Only on success: a
      // guard-rejected or failed persist leaves the pending choice for
      // the host to resolve.
      ClearPendingEnglishChoiceIfOwnProcess();
    }
    FlushTsfDiagnostics();
  }
  return S_OK;
}

// ITfInputProcessorProfileActivationSink (Microsoft Learn: "called when
// an input processor profile is activated or deactivated"; dwFlags
// TF_IPSINK_FLAG_ACTIVE is on when the profile is activated, and a
// keyboard-layout profile reports TF_PROFILETYPE_KEYBOARDLAYOUT with
// CLSID_NULL/GUID_NULL). This fires in this thread when a keyboard
// layout (English) takes over after Win+Space / Alt+Shift, including
// after Space was already released -- the case the key-state check in
// Deactivate misses.
STDMETHODIMP SubornoTSF::OnActivated(_In_ DWORD dwProfileType, _In_ LANGID langid,
                                     _In_ REFCLSID clsid, _In_ REFGUID catid,
                                     _In_ REFGUID guidProfile, _In_ HKL hkl, _In_ DWORD dwFlags) {
  return com::InvokeComBoundary(
      [this, dwProfileType, langid, clsid, catid, guidProfile, hkl, dwFlags] {
        return OnActivatedImpl(dwProfileType, langid, clsid, catid, guidProfile, hkl, dwFlags);
      });
}

HRESULT SubornoTSF::OnActivatedImpl(DWORD dwProfileType, LANGID langid, REFCLSID clsid,
                                    REFGUID catid, REFGUID guidProfile, HKL hkl, DWORD dwFlags) {
  const bool isActive = (dwFlags & TF_IPSINK_FLAG_ACTIVE) != 0;
  char sinkPhase[384]{};
  std::snprintf(
      sinkPhase, sizeof(sinkPhase),
      "ProfileActivationSink %s type=%lu langid=0x%04X clsidData1=0x%08lX "
      "catidData1=0x%08lX profileData1=0x%08lX hkl=0x%08llX flags=0x%08lX "
      "foregroundThread=%d winHeld=%d winSpaceHeld=%d gestureAgeMs=%lld",
      isActive ? "active" : "inactive", static_cast<unsigned long>(dwProfileType),
      static_cast<unsigned>(langid), static_cast<unsigned long>(clsid.Data1),
      static_cast<unsigned long>(catid.Data1), static_cast<unsigned long>(guidProfile.Data1),
      static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(hkl)),
      static_cast<unsigned long>(dwFlags), IsForegroundThread() ? 1 : 0, IsWinHeld() ? 1 : 0,
      IsWinSpaceHeld() ? 1 : 0,
      winSpaceGestureTick_ != 0 ? static_cast<long long>(GetTickCount64() - winSpaceGestureTick_)
                                : -1LL);
  TraceTsfActivation(sinkPhase, S_OK, guidProfile.Data1);
  FlushTsfDiagnostics();
  // Positive identity proof before any mode decision. Microsoft Learn
  // (TF_INPUTPROCESSORPROFILE): a keyboard-layout profile reports
  // clsid == CLSID_NULL and guidProfile == GUID_NULL; a text service
  // reports its own CLSID/profile GUID. The old English branch checked
  // only type+active+langid, so a speech/handwriting-category callback
  // or a TIP with a non-Bangla langid could persist English. Category:
  // Suborno is registered under GUID_TFCAT_TIP_KEYBOARD and only that
  // category may move the mode. For a plain keyboard layout the catid
  // Windows reports is not documented, so keyboard-or-null is accepted
  // there (speech/handwriting categories are still excluded) and
  // catidData1 is logged above so CI/PC evidence can tighten this.
  const bool keyboardCategory = IsEqualGUID(catid, GUID_TFCAT_TIP_KEYBOARD);
  const bool englishLayoutProven =
      dwProfileType == TF_PROFILETYPE_KEYBOARDLAYOUT && isActive &&
      IsEqualCLSID(clsid, CLSID_NULL) && IsEqualGUID(guidProfile, GUID_NULL) &&
      (keyboardCategory || IsEqualGUID(catid, GUID_NULL)) && langid != TEXTSERVICE_LANGID;
  if (englishLayoutProven) {
    // A non-Bangla keyboard layout (English) became active in this
    // thread. This used to persist English guardlessly, on the theory
    // that the sink is only advised while Suborno is active here --
    // but the own host thread and background threads under
    // session-activation fan-out satisfy that too, so Top Bar / focus
    // churn flipped the global mode off. The one deliberate-switch
    // guard inside PersistProfileChoice decides: own host never
    // counts, and the switch must be foreground, Win-held, or follow
    // the Win+Space gesture recorded in this thread (switcher UI
    // foreground, Win already released). A fresh app inheriting
    // English never reaches here, because this sink is only advised
    // while Suborno is active in the thread.
    TraceSwitchContextIdentity("ProfileActivationSink-english-layout", lastThreadFocusTick_,
                               lastThreadKillFocusTick_, winSpaceGestureTick_);
    TraceTsfActivation("ProfileActivationSink English layout active: English choice if deliberate");
    PersistProfileChoice(false, "ProfileActivationSink-english-layout", winSpaceGestureTick_);
    FlushTsfDiagnostics();
    return S_OK;
  }
  if (dwProfileType == TF_PROFILETYPE_KEYBOARDLAYOUT && isActive) {
    // Keyboard-layout callback without the full positive proof above
    // (or the Bangla langid): never a mode decision, but traced so a
    // real switch that fails the proof is visible in CI/PC logs instead
    // of silently unlearned.
    TraceTsfActivation("ProfileActivationSink keyboard layout: identity proof incomplete, ignored");
    FlushTsfDiagnostics();
    return S_OK;
  }
  const bool subornoProven = dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
                             IsEqualCLSID(clsid, SubornoTSFCLSID) &&
                             IsEqualGUID(guidProfile, GuidProfileSuborno) && keyboardCategory &&
                             langid == TEXTSERVICE_LANGID;
  if (subornoProven && isActive) {
    const auto persisted = SettingsStore::Load();
    if (!persisted.imeEnabled) {
      TraceTsfActivation("ProfileActivationSink Suborno active: Bangla choice if deliberate");
      PersistProfileChoice(true, "ProfileActivationSink-suborno-active", winSpaceGestureTick_);
      FlushTsfDiagnostics();
    }
    return S_OK;
  }
  if (subornoProven && !isActive) {
    TraceTsfActivation("ProfileActivationSink Suborno inactive: English choice if deliberate");
    PersistProfileChoice(false, "ProfileActivationSink-suborno-inactive", winSpaceGestureTick_);
    FlushTsfDiagnostics();
  }
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnSetThreadFocus() {
  return com::InvokeComBoundary([this] { return OnSetThreadFocusImpl(); });
}

HRESULT SubornoTSF::OnSetThreadFocusImpl() {
  lastThreadFocusTick_ = GetTickCount64();
  TraceTsfActivation("OnSetThreadFocus");
  ReloadSettings();
  SyncKeyboardOpenCloseCompartment();
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnKillThreadFocus() {
  return com::InvokeComBoundary([this] { return OnKillThreadFocusImpl(); });
}

HRESULT SubornoTSF::OnKillThreadFocusImpl() {
  lastThreadKillFocusTick_ = GetTickCount64();
  TraceTsfActivation("OnKillThreadFocus");
  RequestSimpleCommit();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().Hide();
  return S_OK;
}

STDMETHODIMP SubornoTSF::GetType(_Out_ GUID *pguid) {
  if (!pguid)
    return E_INVALIDARG;
  *pguid = GUID_NULL;
  return S_OK;
}

STDMETHODIMP SubornoTSF::GetDescription(_Out_ BSTR *pbstrDesc) {
  if (!pbstrDesc)
    return E_INVALIDARG;
  *pbstrDesc = SysAllocString(L"Suborno IME Touch Keyboard Provider");
  return (*pbstrDesc != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP SubornoTSF::GetFunction(_In_ REFGUID rguid, _In_ REFIID riid,
                                     _Outptr_ IUnknown **ppunk) {
  if (!ppunk)
    return E_INVALIDARG;
  *ppunk = nullptr;
  if (IsEqualGUID(rguid, GUID_NULL) &&
      (IsEqualIID(riid, IID_ITfFnGetPreferredTouchKeyboardLayout) ||
       IsEqualIID(riid, IID_ITfFunction))) {
    return QueryInterface(riid, reinterpret_cast<void **>(ppunk));
  }
  return E_NOINTERFACE;
}

STDMETHODIMP SubornoTSF::GetDisplayName(_Out_ BSTR *pbstrDisplayName) {
  if (!pbstrDisplayName)
    return E_INVALIDARG;
  *pbstrDisplayName = SysAllocString(L"Suborno Touch Keyboard");
  return (*pbstrDisplayName != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP SubornoTSF::GetLayout(_Out_ TKBLayoutType *ptkblayoutType,
                                   _Out_ WORD *pwPreferredLayoutId) {
  if (!ptkblayoutType || !pwPreferredLayoutId)
    return E_INVALIDARG;
  *ptkblayoutType = TKBLT_OPTIMIZED;
  *pwPreferredLayoutId = TKBL_CLASSIC_TRADITIONAL_CHINESE_PHONETIC;
  return S_OK;
}

void SubornoTSF::ToggleImeFromUi() {
  RequestSimpleCommit();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
  const auto previousSettings = engine_.GetSettings();
  engine_.ToggleImeEnabled();
  if (!SettingsStore::Save(engine_.GetSettings())) {
    const bool preferencesRestored = SettingsStore::Save(previousSettings);
    engine_.SetSettings(preferencesRestored ? previousSettings : SettingsStore::Load());
    SyncGlobalSettings();
    SettingsStore::NotifySettingsChanged();
    const HRESULT compartmentResult = SyncKeyboardOpenCloseCompartment();
    TraceTsfActivation(
        preferencesRestored
            ? "ToggleImeFromUi persistence failed; previous registry preferences restored"
            : "ToggleImeFromUi persistence and registry rollback failed; reloaded saved settings",
        FAILED(compartmentResult) ? compartmentResult : E_FAIL);
    if (pLangBarButton_) {
      pLangBarButton_->UpdateUI();
    }
    return;
  }
  SyncGlobalSettings();
  SettingsStore::NotifySettingsChanged();
  const HRESULT keyboardModeResult = SyncKeyboardOpenCloseCompartment();
  if (FAILED(keyboardModeResult)) {
    TraceTsfActivation("ToggleImeFromUi keyboard compartment sync failed", keyboardModeResult);
  }
  if (pLangBarButton_) {
    pLangBarButton_->UpdateUI();
  }
}

void SubornoTSF::SwitchLayoutFromUi(suborno::engine::LayoutId layout) {
  RequestSimpleCommit();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();

  const auto previousSettings = engine_.GetSettings();
  engine_.SwitchToLayout(layout);
  if (!SettingsStore::Save(engine_.GetSettings())) {
    const bool preferencesRestored = SettingsStore::Save(previousSettings);
    engine_.SetSettings(preferencesRestored ? previousSettings : SettingsStore::Load());
    SyncGlobalSettings();
    SettingsStore::NotifySettingsChanged();
    if (preferencesRestored) {
      TraceTsfActivation("SwitchLayoutFromUi persist failed; previous settings restored", E_FAIL);
    } else {
      TraceTsfActivation("SwitchLayoutFromUi persist and rollback failed; settings reloaded",
                         E_FAIL);
    }
    if (pLangBarButton_) {
      pLangBarButton_->UpdateUI();
    }
    return;
  }

  SyncGlobalSettings();
  SettingsStore::NotifySettingsChanged();
  if (pLangBarButton_) {
    pLangBarButton_->UpdateUI();
  }
}

void SubornoTSF::DropStaleCompositionState(const char *reason) {
  // Deliberately no EndComposition: only an edit cookie issued for the
  // owning context may end its composition, and the caller either has
  // a different context's cookie or none at all. Releasing our
  // references leaves the already-typed text in the old document for
  // the host to terminate (OnCompositionTerminated ignores a
  // composition that is no longer current). What must not survive is
  // the engine state: stale raw keys would merge into the next word
  // typed in the new context.
  TraceKeyStage("composition-state-dropped", pContext_, 0, reason);
  // Null the members before releasing: a synchronous termination
  // callback during Release must see this composition as already
  // non-current, not release it a second time.
  ITfComposition *composition = pComposition_;
  ITfContext *context = pContext_;
  pComposition_ = nullptr;
  pContext_ = nullptr;
  if (composition)
    composition->Release();
  if (context)
    context->Release();
  engine_.ProcessCancel();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
}

bool SubornoTSF::DropCompositionIfContextMismatch(ITfContext *pContext) {
  if (!pComposition_ || SameComObject(pContext_, pContext))
    return false;
  DropStaleCompositionState("composition-context-mismatch");
  return true;
}

void SubornoTSF::ClearStateAfterFailedCommit(TfEditCookie ec, ITfContext *pContext) {
  // The commit write failed, so the final text never landed. End the
  // composition as-is (the visible composing text stays in the
  // document) and clear the engine before reporting the failure:
  // keeping the raw keys would make every later space retry the same
  // failing write and merge the next word into the stale composition.
  if (pComposition_ && !SameComObject(pContext_, pContext)) {
    DropStaleCompositionState("commit-context-mismatch");
    return;
  }
  EndComposition(ec, pContext);
  engine_.ProcessCancel();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
}

HRESULT SubornoTSF::EnsureComposition(TfEditCookie ec, ITfContext *pContext) {
  if (!pContext)
    return E_INVALIDARG;
  // An existing composition is only reusable in its own context;
  // in any other context it is stale state to drop, not a
  // composition to keep writing into with the wrong edit cookie.
  DropCompositionIfContextMismatch(pContext);
  if (pComposition_)
    return S_OK;
  if (!engine_.RawKeys().empty()) {
    // Raw keys without a composition can only be leftovers of a
    // failed or externally terminated composition; a fresh
    // composition must not merge them into the next word.
    DropStaleCompositionState("engine-without-composition-dropped");
  }

  ITfInsertAtSelection *pInsert = nullptr;
  ITfRange *pRangeInsert = nullptr;
  ITfContextComposition *pCtxComp = nullptr;

  HRESULT hr =
      pContext->QueryInterface(IID_ITfInsertAtSelection, reinterpret_cast<void **>(&pInsert));
  if (FAILED(hr) || !pInsert) {
    if (pInsert)
      pInsert->Release();
    return FAILED(hr) ? hr : E_NOINTERFACE;
  }

  hr = pInsert->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, &pRangeInsert);
  pInsert->Release();
  if (FAILED(hr) || !pRangeInsert) {
    if (pRangeInsert)
      pRangeInsert->Release();
    return FAILED(hr) ? hr : E_UNEXPECTED;
  }

  hr = pContext->QueryInterface(IID_ITfContextComposition, reinterpret_cast<void **>(&pCtxComp));
  if (FAILED(hr) || !pCtxComp) {
    if (pCtxComp)
      pCtxComp->Release();
    pRangeInsert->Release();
    return FAILED(hr) ? hr : E_NOINTERFACE;
  }

  hr = pCtxComp->StartComposition(ec, pRangeInsert, static_cast<ITfCompositionSink *>(this),
                                  &pComposition_);
  pCtxComp->Release();
  pRangeInsert->Release();

  if (FAILED(hr) || !pComposition_) {
    if (pComposition_) {
      pComposition_->Release();
      pComposition_ = nullptr;
    }
    return FAILED(hr) ? hr : E_UNEXPECTED;
  }

  if (pContext_)
    pContext_->Release();
  pContext_ = pContext;
  pContext_->AddRef();
  return S_OK;
}

HRESULT SubornoTSF::SetCompositionText(TfEditCookie ec, ITfContext *pContext,
                                       const std::wstring &text) {
  if (!pContext)
    return E_INVALIDARG;
  if (!pComposition_)
    return E_FAIL;
  if (!SameComObject(pContext_, pContext)) {
    // Defense in depth: callers drop a mismatched composition
    // first, but the old context's range must never be written
    // with this context's edit cookie even if one forgets.
    TraceKeyStage("composition-context-mismatch", pContext, 0, "set-text-refused");
    return E_FAIL;
  }
  if (text.size() > static_cast<size_t>(std::numeric_limits<LONG>::max())) {
    return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
  }

  ITfRange *pRange = nullptr;
  HRESULT hr = pComposition_->GetRange(&pRange);
  if (FAILED(hr) || !pRange) {
    if (pRange)
      pRange->Release();
    return FAILED(hr) ? hr : E_UNEXPECTED;
  }

  hr = pRange->SetText(ec, 0, text.c_str(), static_cast<LONG>(text.size()));
  if (FAILED(hr)) {
    pRange->Release();
    return hr;
  }

  // Display attributes and caret placement are best-effort presentation updates.
  // A failure here must not report the already-successful text replacement as failed.
  if (displayAttrInputAtom_ != TF_INVALID_GUIDATOM) {
    ITfProperty *pProp = nullptr;
    if (SUCCEEDED(pContext->GetProperty(GUID_PROP_ATTRIBUTE, &pProp)) && pProp) {
      VARIANT var{};
      var.vt = VT_I4;
      var.lVal = static_cast<LONG>(displayAttrInputAtom_);
      pProp->SetValue(ec, pRange, &var);
      pProp->Release();
    }
  }

  ITfRange *pSelRange = nullptr;
  if (SUCCEEDED(pRange->Clone(&pSelRange)) && pSelRange) {
    if (SUCCEEDED(pSelRange->Collapse(ec, TF_ANCHOR_END))) {
      TF_SELECTION selection{};
      selection.range = pSelRange;
      selection.style.ase = TF_AE_NONE;
      selection.style.fInterimChar = FALSE;
      pContext->SetSelection(ec, 1, &selection);
    }
    pSelRange->Release();
  }

  pRange->Release();
  return S_OK;
}

void SubornoTSF::EndComposition(TfEditCookie ec, ITfContext *pContext) {
  if (!pComposition_)
    return;
  if (pContext && !SameComObject(pContext_, pContext)) {
    // This edit cookie cannot end another context's composition.
    DropStaleCompositionState("end-composition-context-mismatch");
    return;
  }
  ITfRange *pRange = nullptr;
  if (pContext && SUCCEEDED(pComposition_->GetRange(&pRange)) && pRange) {
    ITfProperty *pProp = nullptr;
    if (SUCCEEDED(pContext->GetProperty(GUID_PROP_ATTRIBUTE, &pProp)) && pProp) {
      pProp->Clear(ec, pRange);
      pProp->Release();
    }
    pRange->Release();
  }
  pComposition_->EndComposition(ec);
  pComposition_->Release();
  pComposition_ = nullptr;
  if (pContext_) {
    pContext_->Release();
    pContext_ = nullptr;
  }
}

void SubornoTSF::RequestSimpleCommit() {
  if (!IsComposing() || !pContext_)
    return;
  ITfContext *ctx = pContext_;
  RunEditSession(ctx, tfClientId_, TF_ES_SYNC | TF_ES_READWRITE, this,
                 [this, ctx](TfEditCookie ec) { return DoEditSessionCommit(ec, ctx, false); });
}

void SubornoTSF::ShowNextWordPredictions(TfEditCookie ec, ITfContext *pContext,
                                         const std::string &committedWordUtf8) {
  if (!engine_.GetSettings().showCandidateWindow || !engine_.GetSettings().nextWordPrediction) {
    showingNextWordPredictions_ = false;
    return;
  }
  const auto preds = engine_.PredictNextWords(committedWordUtf8);
  if (preds.empty()) {
    showingNextWordPredictions_ = false;
    return;
  }
  std::vector<std::wstring> wPreds;
  wPreds.reserve(preds.size());
  for (const auto &p : preds) {
    wPreds.push_back(Utf8ToWide(p));
  }
  showingNextWordPredictions_ = true;
  CandidateWindow::GetInstance().SetCandidates(wPreds);
  CandidateWindow::GetInstance().MoveToComposition(ec, pContext, nullptr);
}

HRESULT SubornoTSF::DoEditSessionChar(TfEditCookie ec, ITfContext *pContext, char ch) {
  const bool hadComposition = pComposition_ != nullptr;
  HRESULT hr = EnsureComposition(ec, pContext);
  TraceKeyStage(hadComposition ? "stage8 composition-existing" : "stage8 composition-start",
                pContext, static_cast<WPARAM>(static_cast<unsigned char>(ch)),
                SUCCEEDED(hr) ? "ok" : "FAILED");
  if (FAILED(hr))
    return hr;

  const std::string previousRawKeys = engine_.RawKeys();
  const auto upd = engine_.ProcessChar(ch);
  char engineDetail[128]{};
  std::snprintf(engineDetail, sizeof(engineDetail),
                "composing=%d candidates=%zu outputUtf8Bytes=%zu", upd.composing ? 1 : 0,
                upd.candidatesUtf8.size(), upd.composedUtf8.size());
  TraceKeyStage("stage7 engine-processed", pContext,
                static_cast<WPARAM>(static_cast<unsigned char>(ch)), engineDetail);
  const std::wstring wide = Utf8ToWide(upd.composedUtf8);
  hr = SetCompositionText(ec, pContext, wide);
  if (FAILED(hr)) {
    engine_.ProcessCancel();
    for (const char previousKey : previousRawKeys) {
      engine_.ProcessChar(previousKey);
    }
    if (previousRawKeys.empty() && pComposition_) {
      EndComposition(ec, pContext);
    }
    return hr;
  }

  if (engine_.GetSettings().showCandidateWindow && !upd.candidatesUtf8.empty() &&
      upd.candidatesUtf8.size() > 1) {
    std::vector<std::wstring> wCands;
    wCands.reserve(upd.candidatesUtf8.size());
    for (const auto &c : upd.candidatesUtf8) {
      wCands.push_back(Utf8ToWide(c));
    }
    CandidateWindow::GetInstance().SetCandidates(wCands);
    CandidateWindow::GetInstance().MoveToComposition(ec, pContext, pComposition_);
  } else {
    CandidateWindow::GetInstance().ClearCandidates();
  }
  return S_OK;
}

HRESULT SubornoTSF::DoEditSessionDirectUtf8(TfEditCookie ec, ITfContext *pContext,
                                            const std::string &utf8) {
  if (utf8.empty())
    return S_OK;
  if (!pContext)
    return E_INVALIDARG;

  const std::wstring wide = Utf8ToWide(utf8);
  if (wide.size() > static_cast<size_t>(std::numeric_limits<LONG>::max())) {
    return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
  }

  ITfInsertAtSelection *pInsert = nullptr;
  HRESULT hr =
      pContext->QueryInterface(IID_ITfInsertAtSelection, reinterpret_cast<void **>(&pInsert));
  if (FAILED(hr) || !pInsert) {
    if (pInsert)
      pInsert->Release();
    return FAILED(hr) ? hr : E_NOINTERFACE;
  }

  ITfRange *pInsertedRange = nullptr;
  hr = pInsert->InsertTextAtSelection(ec, 0, wide.c_str(), static_cast<LONG>(wide.size()),
                                      &pInsertedRange);
  pInsert->Release();
  if (FAILED(hr)) {
    if (pInsertedRange)
      pInsertedRange->Release();
    return hr;
  }
  if (!pInsertedRange)
    return E_UNEXPECTED;

  hr = pInsertedRange->Collapse(ec, TF_ANCHOR_END);
  if (SUCCEEDED(hr)) {
    TF_SELECTION selection{};
    selection.range = pInsertedRange;
    selection.style.ase = TF_AE_NONE;
    hr = pContext->SetSelection(ec, 1, &selection);
  }
  pInsertedRange->Release();
  return hr;
}

HRESULT SubornoTSF::DoEditSessionBackspace(TfEditCookie ec, ITfContext *pContext) {
  if (DropCompositionIfContextMismatch(pContext)) {
    // The composition lived in another context; there is nothing
    // to backspace in this one and the stale engine state is gone.
    return S_OK;
  }
  if (!IsComposing())
    return S_OK;
  const std::string previousRawKeys = engine_.RawKeys();
  const auto upd = engine_.ProcessBackspace();
  if (!upd.composing) {
    return DoEditSessionCancel(ec, pContext);
  }
  const std::wstring wide = Utf8ToWide(upd.composedUtf8);
  const HRESULT hr = SetCompositionText(ec, pContext, wide);
  if (FAILED(hr)) {
    engine_.ProcessCancel();
    for (const char previousKey : previousRawKeys) {
      engine_.ProcessChar(previousKey);
    }
    return hr;
  }
  if (engine_.GetSettings().showCandidateWindow && upd.candidatesUtf8.size() > 1) {
    std::vector<std::wstring> wCands;
    for (const auto &c : upd.candidatesUtf8)
      wCands.push_back(Utf8ToWide(c));
    CandidateWindow::GetInstance().SetCandidates(wCands);
    CandidateWindow::GetInstance().MoveToComposition(ec, pContext, pComposition_);
  } else {
    CandidateWindow::GetInstance().ClearCandidates();
  }
  return S_OK;
}

HRESULT SubornoTSF::DoEditSessionCancel(TfEditCookie ec, ITfContext *pContext) {
  if (DropCompositionIfContextMismatch(pContext))
    return S_OK;
  if (pComposition_) {
    ITfRange *pRange = nullptr;
    HRESULT hr = pComposition_->GetRange(&pRange);
    if (FAILED(hr) || !pRange) {
      if (pRange)
        pRange->Release();
      const HRESULT failure = FAILED(hr) ? hr : E_UNEXPECTED;
      ClearStateAfterFailedCommit(ec, pContext);
      return failure;
    }
    hr = pRange->SetText(ec, 0, L"", 0);
    pRange->Release();
    if (FAILED(hr)) {
      // The composing text could not be erased; end it as-is and
      // clear the engine rather than leaving both stale.
      ClearStateAfterFailedCommit(ec, pContext);
      return hr;
    }
    EndComposition(ec, pContext);
  }

  engine_.ProcessCancel();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
  return S_OK;
}

HRESULT SubornoTSF::DoEditSessionCommit(TfEditCookie ec, ITfContext *pContext,
                                        bool showNextWordPredictions, bool appendSpace) {
  // A composition from another context is dropped, not committed
  // into this one; the append-space below still lands here.
  DropCompositionIfContextMismatch(pContext);
  const std::string pendingRawKeys = engine_.RawKeys();
  std::string committedUtf8;
  if (!pendingRawKeys.empty()) {
    const auto candidates = engine_.BuildCandidates();
    committedUtf8 = candidates.empty() ? engine_.ConvertActiveComposition() : candidates.front();

    const HRESULT hr = pComposition_ ? SetCompositionText(ec, pContext, Utf8ToWide(committedUtf8))
                                     : DoEditSessionDirectUtf8(ec, pContext, committedUtf8);
    if (FAILED(hr)) {
      ClearStateAfterFailedCommit(ec, pContext);
      return hr;
    }
  }

  const auto upd = engine_.ProcessCommit();
  TraceKeyStage("stage8 commit", pContext, 0,
                committedUtf8.empty() ? "empty" : "bengali-unicode-inserted");
  FlushTsfDiagnostics();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
  EndComposition(ec, pContext);

  if (appendSpace) {
    const HRESULT hr = DoEditSessionDirectUtf8(ec, pContext, " ");
    if (FAILED(hr))
      return hr;
  }

  if (showNextWordPredictions && !upd.committedUtf8.empty()) {
    ShowNextWordPredictions(ec, pContext, upd.committedUtf8);
  }
  return S_OK;
}

HRESULT SubornoTSF::DoEditSessionCandidateSelect(TfEditCookie ec, ITfContext *pContext, size_t idx,
                                                 bool showNextWordPredictions, bool appendSpace) {
  DropCompositionIfContextMismatch(pContext);
  const std::string rawKeys = engine_.RawKeys();
  // Layout the keys were typed in; a settings reload mid-composition
  // may already have moved GetSettings() to another layout.
  const auto compositionLayout = engine_.CompositionLayout();
  std::string chosenUtf8;
  if (!rawKeys.empty()) {
    const auto candidates = engine_.BuildCandidates();
    if (idx >= candidates.size()) {
      // Stale/raced index: no such candidate was displayed. Insert
      // nothing, learn nothing, leave the composition untouched --
      // never silently commit the primary conversion instead.
      return S_OK;
    }
    chosenUtf8 = candidates[idx];
    const HRESULT hr = pComposition_ ? SetCompositionText(ec, pContext, Utf8ToWide(chosenUtf8))
                                     : DoEditSessionDirectUtf8(ec, pContext, chosenUtf8);
    if (FAILED(hr)) {
      ClearStateAfterFailedCommit(ec, pContext);
      return hr;
    }
  }

  const auto upd = engine_.SelectCandidate(idx);
  // Stage 8 evidence on EVERY commit path: space with a visible candidate
  // window commits here, not in DoEditSessionCommit (CI leg 9: exact text
  // passed, 'stage8 commit' missing inside the Notepad pid).
  TraceKeyStage("stage8 commit", pContext, 0,
                chosenUtf8.empty() ? "candidate-select-empty"
                                   : "candidate-select-bengali-unicode-inserted");
  FlushTsfDiagnostics();
  if (!rawKeys.empty() && !upd.committedUtf8.empty() && idx > 0) {
    // Persist under the layout the choice was made in, scoped exactly
    // as the engine recorded it in SelectCandidate: raw keys alone
    // would promote this choice in every layout after a restart.
    SettingsStore::SaveLearntChoice(
        suborno::engine::LearntChoiceStorageKey(compositionLayout, rawKeys), upd.committedUtf8);
  }
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
  EndComposition(ec, pContext);

  if (appendSpace) {
    const HRESULT hr = DoEditSessionDirectUtf8(ec, pContext, " ");
    if (FAILED(hr))
      return hr;
  }

  if (showNextWordPredictions && !upd.committedUtf8.empty()) {
    ShowNextWordPredictions(ec, pContext, upd.committedUtf8);
  }
  return S_OK;
}

bool SubornoTSF::InitThreadMgrEventSink() {
  ITfSource *pSource = nullptr;
  if (FAILED(pThreadMgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void **>(&pSource))) ||
      !pSource) {
    return false;
  }
  const HRESULT hr =
      pSource->AdviseSink(IID_ITfThreadMgrEventSink, static_cast<ITfThreadMgrEventSink *>(this),
                          &threadMgrEventSinkCookie_);
  pSource->Release();
  return SUCCEEDED(hr);
}

void SubornoTSF::UninitThreadMgrEventSink() {
  if (threadMgrEventSinkCookie_ == TF_INVALID_COOKIE || !pThreadMgr_)
    return;
  ITfSource *pSource = nullptr;
  if (SUCCEEDED(pThreadMgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void **>(&pSource))) &&
      pSource) {
    pSource->UnadviseSink(threadMgrEventSinkCookie_);
    pSource->Release();
  }
  threadMgrEventSinkCookie_ = TF_INVALID_COOKIE;
}

bool SubornoTSF::InitKeyEventSink() {
  ITfKeystrokeMgr *pMgr = nullptr;
  if (FAILED(pThreadMgr_->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void **>(&pMgr))) ||
      !pMgr) {
    return false;
  }
  // fForeground=TRUE (Microsoft SampleIME does the same): a foreground sink
  // receives all keyboard events; a non-foreground sink only preserved keys
  // and events over its own owned text, which would silently break typing.
  const HRESULT hr =
      pMgr->AdviseKeyEventSink(tfClientId_, static_cast<ITfKeyEventSink *>(this), TRUE);
  TraceKeyStage("AdviseKeyEventSink fForeground=1", nullptr, static_cast<WPARAM>(tfClientId_),
                SUCCEEDED(hr) ? "ok" : "FAILED");
  pMgr->Release();
  return SUCCEEDED(hr);
}

void SubornoTSF::UninitKeyEventSink() {
  if (!pThreadMgr_)
    return;
  ITfKeystrokeMgr *pMgr = nullptr;
  if (SUCCEEDED(
          pThreadMgr_->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void **>(&pMgr))) &&
      pMgr) {
    pMgr->UnadviseKeyEventSink(tfClientId_);
    pMgr->Release();
  }
}

bool SubornoTSF::InitPreservedKeys() {
  // Ctrl+Alt+B is no longer a TSF preserved key: a preserved key only
  // reaches the thread where this profile is already active, so the
  // toggle was dead in apps still on the US layout (real-PC proof). The
  // desktop host owns Ctrl+Alt+B through RegisterHotKey instead, which
  // works everywhere; preserving it here too would double-toggle.
  preservedKeyRegistered_ = false;
  return true;
}

void SubornoTSF::UninitPreservedKeys() {
  if (!pThreadMgr_)
    return;
  if (preservedKeyRegistered_) {
    ITfKeystrokeMgr *pMgr = nullptr;
    if (SUCCEEDED(
            pThreadMgr_->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void **>(&pMgr))) &&
        pMgr) {
      TF_PRESERVEDKEY pk{};
      pk.uVKey = 'B';
      pk.uModifiers = TF_MOD_CONTROL | TF_MOD_ALT;
      pMgr->UnpreserveKey(GuidToggleImePreserveKey, &pk);
      pMgr->Release();
    }
    preservedKeyRegistered_ = false;
  }
}

bool SubornoTSF::InitTextEditSink(ITfDocumentMgr *pDocMgr) {
  if (pTextEditSinkContext_) {
    if (textEditSinkCookie_ != TF_INVALID_COOKIE) {
      ITfSource *pSource = nullptr;
      if (SUCCEEDED(pTextEditSinkContext_->QueryInterface(IID_ITfSource,
                                                          reinterpret_cast<void **>(&pSource))) &&
          pSource) {
        pSource->UnadviseSink(textEditSinkCookie_);
        pSource->Release();
      }
    }
    pTextEditSinkContext_->Release();
    pTextEditSinkContext_ = nullptr;
    textEditSinkCookie_ = TF_INVALID_COOKIE;
  }

  if (!pDocMgr)
    return true;
  HRESULT hr = pDocMgr->GetTop(&pTextEditSinkContext_);
  if (FAILED(hr) || !pTextEditSinkContext_) {
    if (pTextEditSinkContext_)
      pTextEditSinkContext_->Release();
    pTextEditSinkContext_ = nullptr;
    return false;
  }

  ITfSource *pSource = nullptr;
  hr = pTextEditSinkContext_->QueryInterface(IID_ITfSource, reinterpret_cast<void **>(&pSource));
  if (FAILED(hr) || !pSource) {
    if (pSource)
      pSource->Release();
    pTextEditSinkContext_->Release();
    pTextEditSinkContext_ = nullptr;
    return false;
  }

  hr = pSource->AdviseSink(IID_ITfTextEditSink, static_cast<ITfTextEditSink *>(this),
                           &textEditSinkCookie_);
  pSource->Release();
  if (FAILED(hr)) {
    pTextEditSinkContext_->Release();
    pTextEditSinkContext_ = nullptr;
    textEditSinkCookie_ = TF_INVALID_COOKIE;
    return false;
  }
  return true;
}

bool SubornoTSF::InitActiveLanguageProfileNotifySink() {
  ITfSource *pSource = nullptr;
  if (FAILED(pThreadMgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void **>(&pSource))) ||
      !pSource) {
    return false;
  }
  const HRESULT hr = pSource->AdviseSink(IID_ITfActiveLanguageProfileNotifySink,
                                         static_cast<ITfActiveLanguageProfileNotifySink *>(this),
                                         &activeLangProfileSinkCookie_);
  pSource->Release();
  return SUCCEEDED(hr);
}

void SubornoTSF::UninitActiveLanguageProfileNotifySink() {
  if (activeLangProfileSinkCookie_ == TF_INVALID_COOKIE || !pThreadMgr_)
    return;
  ITfSource *pSource = nullptr;
  if (SUCCEEDED(pThreadMgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void **>(&pSource))) &&
      pSource) {
    pSource->UnadviseSink(activeLangProfileSinkCookie_);
    pSource->Release();
  }
  activeLangProfileSinkCookie_ = TF_INVALID_COOKIE;
}

bool SubornoTSF::InitProfileActivationSink() {
  ITfSource *pSource = nullptr;
  if (FAILED(pThreadMgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void **>(&pSource))) ||
      !pSource) {
    return false;
  }
  const HRESULT hr = pSource->AdviseSink(
      IID_ITfInputProcessorProfileActivationSink,
      static_cast<ITfInputProcessorProfileActivationSink *>(this), &profileActivationSinkCookie_);
  pSource->Release();
  return SUCCEEDED(hr);
}

void SubornoTSF::UninitProfileActivationSink() {
  if (profileActivationSinkCookie_ == TF_INVALID_COOKIE || !pThreadMgr_)
    return;
  ITfSource *pSource = nullptr;
  if (SUCCEEDED(pThreadMgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void **>(&pSource))) &&
      pSource) {
    pSource->UnadviseSink(profileActivationSinkCookie_);
    pSource->Release();
  }
  profileActivationSinkCookie_ = TF_INVALID_COOKIE;
}

bool SubornoTSF::InitThreadFocusSink() {
  ITfSource *pSource = nullptr;
  if (FAILED(pThreadMgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void **>(&pSource))) ||
      !pSource) {
    return false;
  }
  const HRESULT hr = pSource->AdviseSink(
      IID_ITfThreadFocusSink, static_cast<ITfThreadFocusSink *>(this), &threadFocusSinkCookie_);
  pSource->Release();
  return SUCCEEDED(hr);
}

void SubornoTSF::UninitThreadFocusSink() {
  if (threadFocusSinkCookie_ == TF_INVALID_COOKIE || !pThreadMgr_)
    return;
  ITfSource *pSource = nullptr;
  if (SUCCEEDED(pThreadMgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void **>(&pSource))) &&
      pSource) {
    pSource->UnadviseSink(threadFocusSinkCookie_);
    pSource->Release();
  }
  threadFocusSinkCookie_ = TF_INVALID_COOKIE;
}

bool SubornoTSF::InitFunctionProvider() {
  ITfSourceSingle *pSourceSingle = nullptr;
  if (FAILED(pThreadMgr_->QueryInterface(IID_ITfSourceSingle,
                                         reinterpret_cast<void **>(&pSourceSingle))) ||
      !pSourceSingle) {
    return true;
  }
  pSourceSingle->AdviseSingleSink(tfClientId_, IID_ITfFunctionProvider,
                                  static_cast<ITfFunctionProvider *>(this));
  pSourceSingle->Release();
  return true;
}

void SubornoTSF::UninitFunctionProvider() {
  if (!pThreadMgr_)
    return;
  ITfSourceSingle *pSourceSingle = nullptr;
  if (SUCCEEDED(pThreadMgr_->QueryInterface(IID_ITfSourceSingle,
                                            reinterpret_cast<void **>(&pSourceSingle))) &&
      pSourceSingle) {
    pSourceSingle->UnadviseSingleSink(tfClientId_, IID_ITfFunctionProvider);
    pSourceSingle->Release();
  }
}

bool SubornoTSF::InitLanguageBar() {
  if (pLangBarButton_ != nullptr) {
    // Re-activation without an intervening Deactivate: the existing
    // button is already registered; overwriting the pointer would leak
    // our reference and strand the old button with this owner.
    return true;
  }
  ITfLangBarItemMgr *pMgr = nullptr;
  if (FAILED(
          pThreadMgr_->QueryInterface(IID_ITfLangBarItemMgr, reinterpret_cast<void **>(&pMgr))) ||
      !pMgr) {
    return false;
  }
  pLangBarButton_ = new (std::nothrow) LangBarItemButton(this, GuidLangBarIMEMode, L"Suborno IME");
  if (!pLangBarButton_) {
    pMgr->Release();
    return false;
  }
  const HRESULT hr = pMgr->AddItem(static_cast<ITfLangBarItem *>(pLangBarButton_));
  pMgr->Release();
  if (FAILED(hr)) {
    pLangBarButton_->Release();
    pLangBarButton_ = nullptr;
    return false;
  }
  return true;
}

void SubornoTSF::UninitLanguageBar() {
  if (!pLangBarButton_)
    return;
  // Detach first: RemoveItem (and any click the shell delivers to a
  // button it still holds afterwards) must never reach this owner once
  // teardown has begun.
  pLangBarButton_->DetachOwner();
  if (pThreadMgr_) {
    ITfLangBarItemMgr *pMgr = nullptr;
    if (SUCCEEDED(
            pThreadMgr_->QueryInterface(IID_ITfLangBarItemMgr, reinterpret_cast<void **>(&pMgr))) &&
        pMgr) {
      pMgr->RemoveItem(static_cast<ITfLangBarItem *>(pLangBarButton_));
      pMgr->Release();
    }
  }
  // Released even when there is no thread manager to unregister from:
  // the old early return leaked the button and left its owner pointer
  // dangling at this (possibly soon destroyed) instance.
  pLangBarButton_->Release();
  pLangBarButton_ = nullptr;
}

bool SubornoTSF::InitDisplayAttributeGuidAtom() {
  ITfCategoryMgr *pCatMgr = nullptr;
  if (FAILED(CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                              IID_ITfCategoryMgr, reinterpret_cast<void **>(&pCatMgr))) ||
      !pCatMgr) {
    return false;
  }
  const HRESULT hr = pCatMgr->RegisterGUID(GuidDisplayAttributeInput, &displayAttrInputAtom_);
  pCatMgr->Release();
  return SUCCEEDED(hr);
}

} // namespace suborno::tsf
