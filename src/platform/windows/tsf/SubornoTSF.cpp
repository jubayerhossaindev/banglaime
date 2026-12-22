// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Clean-room implementation of the Suborno TSF text service. The behaviour
// contract (activation order, key classification, composition handling,
// candidate/prediction flow, settings persistence and rollback, preserved
// Ctrl+Alt+B toggle, 0x0409 profile assumption, no global hooks) is
// reproduced from the observable specification; the code structure is new.

#include "SubornoTSF.h"

#include "../../../core/unicode/Unicode.h"
#include "CandidateWindow.h"
#include "Define.h"
#include "DisplayAttribute.h"
#include "Globals.h"
#include "LanguageBar.h"
#include "SettingsStore.h"

#include <array>
#include <cstdio>
#include <fstream>
#include <functional>
#include <limits>
#include <new>
#include <sstream>
#include <utility>
#include <vector>

namespace suborno::tsf {
namespace {

// ---------------------------------------------------------------------------
// Small RAII helpers. Every COM pointer obtained inside this file is owned
// by one of these so that each early return releases exactly what it took.
// ---------------------------------------------------------------------------

template <typename T> class Owned {
public:
  Owned() = default;
  explicit Owned(T *ptr) noexcept : ptr_(ptr) {}
  Owned(const Owned &) = delete;
  Owned &operator=(const Owned &) = delete;
  ~Owned() {
    Reset();
  }

  [[nodiscard]] T *Get() const noexcept {
    return ptr_;
  }
  T *operator->() const noexcept {
    return ptr_;
  }
  explicit operator bool() const noexcept {
    return ptr_ != nullptr;
  }
  // Address for an out-parameter; any previously held pointer is released.
  T **Put() noexcept {
    Reset();
    return &ptr_;
  }
  void Reset(T *replacement = nullptr) noexcept {
    if (ptr_ != nullptr) {
      ptr_->Release();
    }
    ptr_ = replacement;
  }
  // Hand the owned reference to the caller without releasing it.
  T *Detach() noexcept {
    return std::exchange(ptr_, nullptr);
  }

private:
  T *ptr_ = nullptr;
};

// QueryInterface that distinguishes "call failed" from "call succeeded but
// produced nothing", because callers map those to different HRESULTs.
template <typename T> HRESULT QueryFor(IUnknown *source, REFIID iid, Owned<T> &out) {
  const HRESULT hr = source->QueryInterface(iid, reinterpret_cast<void **>(out.Put()));
  if (FAILED(hr)) {
    return hr;
  }
  return out ? S_OK : E_NOINTERFACE;
}

struct VariantGuard {
  VARIANT value{};
  VariantGuard() {
    VariantInit(&value);
  }
  ~VariantGuard() {
    VariantClear(&value);
  }
  VariantGuard(const VariantGuard &) = delete;
  VariantGuard &operator=(const VariantGuard &) = delete;
};

// A boolean TSF compartment bound to one object (thread manager or context).
class BoolCompartment {
public:
  BoolCompartment(IUnknown *owner, TfClientId clientId, REFGUID guid)
      : owner_(owner), clientId_(clientId), guid_(guid) {
    if (owner_ != nullptr) {
      owner_->AddRef();
    }
  }
  ~BoolCompartment() {
    if (owner_ != nullptr) {
      owner_->Release();
    }
  }
  BoolCompartment(const BoolCompartment &) = delete;
  BoolCompartment &operator=(const BoolCompartment &) = delete;

  HRESULT Read(BOOL &result) const {
    result = FALSE;
    Owned<ITfCompartment> compartment;
    const HRESULT acquired = Acquire(compartment);
    if (FAILED(acquired)) {
      return acquired;
    }
    VariantGuard variant;
    const HRESULT hr = compartment->GetValue(&variant.value);
    if (hr == S_OK && variant.value.vt == VT_I4) {
      result = variant.value.lVal != 0 ? TRUE : FALSE;
    }
    return hr;
  }

  HRESULT Write(BOOL newValue) const {
    Owned<ITfCompartment> compartment;
    const HRESULT acquired = Acquire(compartment);
    if (FAILED(acquired)) {
      return acquired;
    }
    VARIANT variant{};
    variant.vt = VT_I4;
    variant.lVal = newValue != FALSE ? 1 : 0;
    return compartment->SetValue(clientId_, &variant);
  }

private:
  HRESULT Acquire(Owned<ITfCompartment> &compartment) const {
    compartment.Reset();
    if (owner_ == nullptr) {
      return E_FAIL;
    }
    Owned<ITfCompartmentMgr> manager;
    HRESULT hr =
        owner_->QueryInterface(IID_ITfCompartmentMgr, reinterpret_cast<void **>(manager.Put()));
    if (FAILED(hr)) {
      return hr;
    }
    if (!manager) {
      return E_UNEXPECTED;
    }
    hr = manager->GetCompartment(guid_, compartment.Put());
    if (SUCCEEDED(hr) && !compartment) {
      return E_UNEXPECTED;
    }
    return hr;
  }

  IUnknown *owner_;
  TfClientId clientId_;
  GUID guid_;
};

// Opt-in diagnostics: when SUBORNO_TSF_DIAGNOSTICS names a file, lifecycle
// and key-routing events are appended to it. The destination is resolved a
// single time, so the ordinary keyboard path costs one empty-string test.
void DiagnosticTrace(const char *phase, HRESULT result = S_OK, WPARAM key = 0) {
  static const std::wstring destination = [] {
    wchar_t buffer[MAX_PATH]{};
    const DWORD length =
        GetEnvironmentVariableW(L"SUBORNO_TSF_DIAGNOSTICS", buffer, ARRAYSIZE(buffer));
    if (length == 0 || length >= ARRAYSIZE(buffer)) {
      return std::wstring{};
    }
    return std::wstring(buffer, length);
  }();
  if (destination.empty()) {
    return;
  }

  char line[256]{};
  const int written =
      std::snprintf(line, sizeof(line), "%s hr=0x%08lX key=0x%08llX\n", phase,
                    static_cast<unsigned long>(result), static_cast<unsigned long long>(key));
  if (written <= 0 || static_cast<size_t>(written) >= sizeof(line)) {
    return;
  }

  const HANDLE file = CreateFileW(destination.c_str(), FILE_APPEND_DATA,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return;
  }
  DWORD bytesWritten = 0;
  WriteFile(file, line, static_cast<DWORD>(written), &bytesWritten, nullptr);
  CloseHandle(file);
}

std::wstring ToWide(std::string_view utf8) {
  const std::u16string utf16 = suborno::engine::unicode::Utf8ToUtf16(utf8);
  return {reinterpret_cast<const wchar_t *>(utf16.data()), utf16.size()};
}

std::string ToUtf8(std::wstring_view wide) {
  const std::u16string_view utf16(reinterpret_cast<const char16_t *>(wide.data()), wide.size());
  return suborno::engine::unicode::Utf16ToUtf8(utf16);
}

std::string PathToUtf8(const std::wstring &path) {
  return ToUtf8(path);
}

std::vector<std::wstring> ToWideList(const std::vector<std::string> &utf8Items) {
  std::vector<std::wstring> wideItems;
  wideItems.reserve(utf8Items.size());
  for (const std::string &item : utf8Items) {
    wideItems.push_back(ToWide(item));
  }
  return wideItems;
}

// Edit session whose whole job is to invoke a stored callback with the edit
// cookie TSF hands it. It keeps the context and the DLL alive meanwhile.
class CallbackSession final : public ITfEditSession {
public:
  using Work = std::function<HRESULT(TfEditCookie)>;

  CallbackSession(ITfContext *context, Work work) : context_(context), work_(std::move(work)) {
    if (context_ != nullptr) {
      context_->AddRef();
    }
    DllAddRef();
  }
  ~CallbackSession() {
    if (context_ != nullptr) {
      context_->Release();
    }
    DllRelease();
  }

  STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void **ppvObj) override {
    if (ppvObj == nullptr) {
      return E_INVALIDARG;
    }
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
    const LONG remaining = InterlockedDecrement(&refCount_);
    if (remaining == 0) {
      delete this;
    }
    return static_cast<ULONG>(remaining);
  }
  STDMETHODIMP DoEditSession(TfEditCookie ec) override {
    return work_ ? work_(ec) : E_FAIL;
  }

private:
  ITfContext *context_;
  Work work_;
  LONG refCount_ = 1;
};

// Request an edit session; a successful request reports the session's own
// result, a failed request reports the request failure itself.
HRESULT DispatchEdit(ITfContext *context, TfClientId clientId, DWORD flags,
                     CallbackSession::Work work) {
  if (context == nullptr) {
    return E_INVALIDARG;
  }
  auto *session = new (std::nothrow) CallbackSession(context, std::move(work));
  if (session == nullptr) {
    return E_OUTOFMEMORY;
  }
  HRESULT sessionResult = S_OK;
  const HRESULT requestResult =
      context->RequestEditSession(clientId, session, flags, &sessionResult);
  session->Release();
  return SUCCEEDED(requestResult) ? sessionResult : requestResult;
}

constexpr DWORD kAsyncEdit = TF_ES_ASYNCDONTCARE | TF_ES_READWRITE;
constexpr DWORD kSyncEdit = TF_ES_SYNC | TF_ES_READWRITE;

struct Modifiers {
  bool ctrl;
  bool alt;
  bool shift;
  bool win;

  static Modifiers Snapshot() {
    const auto down = [](int vk) { return (GetKeyState(vk) & 0x8000) != 0; };
    return {down(VK_CONTROL), down(VK_MENU), down(VK_SHIFT), down(VK_LWIN) || down(VK_RWIN)};
  }
};

bool FitsInLong(size_t size) noexcept {
  return size <= static_cast<size_t>(std::numeric_limits<LONG>::max());
}

HRESULT OverflowError() noexcept {
  return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
}

// After the document rejected a composition update, rewind the engine to the
// raw keys it held before the attempted change.
void RewindEngine(suborno::engine::ImeEngine &engine, const std::string &previousRawKeys) {
  engine.ProcessCancel();
  for (const char key : previousRawKeys) {
    engine.ProcessChar(key);
  }
}

enum class PersistResult { Saved, RolledBack, Reloaded };

// Mutate the engine settings and persist them. When persistence fails, try
// to put the previous settings back in the store; the engine ends up holding
// either the restored previous settings or whatever the store now contains.
template <typename Mutate>
PersistResult MutateAndPersist(suborno::engine::ImeEngine &engine, Mutate &&mutate) {
  const auto before = engine.GetSettings();
  mutate();
  if (SettingsStore::Save(engine.GetSettings())) {
    return PersistResult::Saved;
  }
  const bool restored = SettingsStore::Save(before);
  engine.SetSettings(restored ? before : SettingsStore::Load());
  return restored ? PersistResult::RolledBack : PersistResult::Reloaded;
}

template <typename Sink>
bool AdviseOnThreadMgr(ITfThreadMgr *threadMgr, REFIID sinkIid, Sink *sink, DWORD &cookie) {
  Owned<ITfSource> source;
  if (FAILED(QueryFor(threadMgr, IID_ITfSource, source))) {
    return false;
  }
  return SUCCEEDED(source->AdviseSink(sinkIid, sink, &cookie));
}

void UnadviseOnThreadMgr(ITfThreadMgr *threadMgr, DWORD &cookie) {
  if (cookie == TF_INVALID_COOKIE || threadMgr == nullptr) {
    return;
  }
  Owned<ITfSource> source;
  if (SUCCEEDED(QueryFor(threadMgr, IID_ITfSource, source))) {
    source->UnadviseSink(cookie);
  }
  cookie = TF_INVALID_COOKIE;
}

} // namespace

// ---------------------------------------------------------------------------
// Construction and IUnknown
// ---------------------------------------------------------------------------

HRESULT SubornoTSF::CreateInstance(_In_ IUnknown *pUnkOuter, REFIID riid, _Outptr_ void **ppvObj) {
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  *ppvObj = nullptr;
  if (pUnkOuter != nullptr) {
    return CLASS_E_NOAGGREGATION;
  }
  auto *instance = new (std::nothrow) SubornoTSF();
  if (instance == nullptr) {
    return E_OUTOFMEMORY;
  }
  const HRESULT hr = instance->QueryInterface(riid, ppvObj);
  instance->Release();
  return hr;
}

SubornoTSF::SubornoTSF() {
  DllAddRef();
}

SubornoTSF::~SubornoTSF() {
  DllRelease();
}

STDMETHODIMP SubornoTSF::QueryInterface(REFIID riid, _Outptr_ void **ppvObj) {
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  *ppvObj = nullptr;

  // IUnknown is answered with the primary text-processor interface so that
  // identity comparisons stay consistent across every interface we expose.
  const std::array<std::pair<const IID *, void *>, 13> exposed{{
      {&IID_IUnknown, static_cast<ITfTextInputProcessor *>(this)},
      {&IID_ITfTextInputProcessor, static_cast<ITfTextInputProcessor *>(this)},
      {&IID_ITfTextInputProcessorEx, static_cast<ITfTextInputProcessorEx *>(this)},
      {&IID_ITfThreadMgrEventSink, static_cast<ITfThreadMgrEventSink *>(this)},
      {&IID_ITfTextEditSink, static_cast<ITfTextEditSink *>(this)},
      {&IID_ITfKeyEventSink, static_cast<ITfKeyEventSink *>(this)},
      {&IID_ITfCompositionSink, static_cast<ITfCompositionSink *>(this)},
      {&IID_ITfDisplayAttributeProvider, static_cast<ITfDisplayAttributeProvider *>(this)},
      {&IID_ITfActiveLanguageProfileNotifySink,
       static_cast<ITfActiveLanguageProfileNotifySink *>(this)},
      {&IID_ITfThreadFocusSink, static_cast<ITfThreadFocusSink *>(this)},
      {&IID_ITfFunctionProvider, static_cast<ITfFunctionProvider *>(this)},
      {&IID_ITfFnGetPreferredTouchKeyboardLayout,
       static_cast<ITfFnGetPreferredTouchKeyboardLayout *>(this)},
      {&IID_ITfFunction, static_cast<ITfFunction *>(this)},
  }};
  for (const auto &[iid, ptr] : exposed) {
    if (IsEqualIID(riid, *iid)) {
      *ppvObj = ptr;
      AddRef();
      return S_OK;
    }
  }
  return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) SubornoTSF::AddRef() {
  return static_cast<ULONG>(InterlockedIncrement(&refCount_));
}

STDMETHODIMP_(ULONG) SubornoTSF::Release() {
  const LONG remaining = InterlockedDecrement(&refCount_);
  assert(remaining >= 0);
  if (remaining == 0) {
    delete this;
  }
  return static_cast<ULONG>(remaining);
}

// ---------------------------------------------------------------------------
// Engine resources, dictionary freshness and settings
// ---------------------------------------------------------------------------

void SubornoTSF::InitEngineResources() {
  ReloadAutoCorrectDictionaryIfChanged();
  // Suggestion lexicon (binary SUBDAT1 pack, memory-mapped) plus the
  // next-word table. Absent or unreadable data simply leaves the
  // suggestion layer off; typing behaviour is unchanged. No JSON is
  // read at runtime; the source TSV is packed at build time.
  const std::wstring packPath = ResolveAssetPath(g_dllInstance, L"suggestion\\lexicon.pack");
  const std::wstring nextWordPath = ResolveAssetPath(g_dllInstance, L"suggestion\\nextword.tsv");
  const auto readAll = [](const std::wstring &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
  };
  const std::string nextWord = nextWordPath.empty() ? std::string() : readAll(nextWordPath);
  bool suggestionLoaded = false;
  if (!packPath.empty()) {
    HANDLE file = CreateFileW(packPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
      LARGE_INTEGER fileSize{};
      HANDLE mapping = nullptr;
      const void *view = nullptr;
      if (GetFileSizeEx(file, &fileSize) && fileSize.QuadPart > 0) {
        mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (mapping != nullptr) {
          view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
        }
      }
      if (view != nullptr) {
        // The owner keeps the mapping (and file) alive for as long as
        // the engine queries the pack; unmapping happens on release.
        auto owner = std::shared_ptr<const void>(view, [mapping, file](const void *ptr) {
          UnmapViewOfFile(ptr);
          CloseHandle(mapping);
          CloseHandle(file);
        });
        const std::span<const std::byte> bytes(static_cast<const std::byte *>(view),
                                               static_cast<std::size_t>(fileSize.QuadPart));
        suggestionLoaded = engine_.LoadSuggestionPack(bytes, owner, nextWord);
      } else {
        if (mapping != nullptr) {
          CloseHandle(mapping);
        }
        CloseHandle(file);
      }
    }
  }
  if (!suggestionLoaded) {
    DiagnosticTrace("Suggestion pack unavailable; suggestion layer off", E_FAIL);
  }
  const std::wstring khiproSpec = ResolveAssetPath(g_dllInstance, L"layouts\\bn-khipro.mim");
  if (!khiproSpec.empty()) {
    engine_.LoadKhiproSpec(PathToUtf8(khiproSpec));
  }
  engine_.SetLearntChoices(SettingsStore::LoadLearntChoices());
}

void SubornoTSF::ReloadAutoCorrectDictionaryIfChanged() {
  // The layout editor bumps a per-user revision after replacing the shared
  // dictionary, so a same-size, same-timestamp replacement is still noticed.
  // The revision is consulted first because it is the cheapest signal.
  DWORD revision = 0;
  DWORD revisionBytes = sizeof(revision);
  const bool hasRevision =
      RegGetValueW(HKEY_CURRENT_USER, SUBORNO_REG_KEY, L"AutoCorrectDictionaryRevision",
                   RRF_RT_REG_DWORD, nullptr, &revision, &revisionBytes) == ERROR_SUCCESS;
  const bool revisionMoved = hasRevision && (!autoCorrectDictionaryRevisionValid_ ||
                                             revision != autoCorrectDictionaryRevision_);

  const std::wstring dictionaryPath = ResolveAssetPath(g_dllInstance, L"dictionaries\\ac.json");
  if (dictionaryPath.empty()) {
    DiagnosticTrace("No auto-correct dictionary asset is currently available");
    return;
  }

  WIN32_FILE_ATTRIBUTE_DATA attributes{};
  if (GetFileAttributesExW(dictionaryPath.c_str(), GetFileExInfoStandard, &attributes) == FALSE) {
    DiagnosticTrace("Unable to inspect auto-correct dictionary metadata",
                    HRESULT_FROM_WIN32(GetLastError()));
    return;
  }
  const auto combineHalves = [](DWORD high, DWORD low) {
    return (static_cast<ULONGLONG>(high) << 32U) | low;
  };
  const ULONGLONG writeTime = combineHalves(attributes.ftLastWriteTime.dwHighDateTime,
                                            attributes.ftLastWriteTime.dwLowDateTime);
  const ULONGLONG fileSize = combineHalves(attributes.nFileSizeHigh, attributes.nFileSizeLow);

  const bool unchanged = !revisionMoved && autoCorrectDictionaryFingerprintValid_ &&
                         dictionaryPath == autoCorrectDictionaryPath_ &&
                         writeTime == autoCorrectDictionaryWriteTime_ &&
                         fileSize == autoCorrectDictionarySize_;
  if (unchanged) {
    return;
  }

  const bool hadDictionary = autoCorrectDictionaryFingerprintValid_;
  if (!engine_.LoadAutoCorrectDictionary(PathToUtf8(dictionaryPath))) {
    // A failed load keeps the previous in-memory entries and is not cached,
    // so the next key event retries the changed file.
    DiagnosticTrace("Changed auto-correct dictionary could not be loaded", E_FAIL);
    return;
  }
  if (hadDictionary) {
    // A learnt choice recorded against an edited rule would otherwise keep
    // shadowing the new rule, so conflicting choices are dropped for good.
    for (const std::string &key : engine_.PruneLearntChoicesConflictingWithDictionary()) {
      SettingsStore::RemoveLearntChoice(key);
    }
  }

  autoCorrectDictionaryPath_ = dictionaryPath;
  autoCorrectDictionaryWriteTime_ = writeTime;
  autoCorrectDictionarySize_ = fileSize;
  autoCorrectDictionaryFingerprintValid_ = true;
  if (hasRevision) {
    autoCorrectDictionaryRevision_ = revision;
    autoCorrectDictionaryRevisionValid_ = true;
  }
  DiagnosticTrace("Reloaded changed per-user auto-correct dictionary", S_OK,
                  hasRevision ? revision : 0);
}

void SubornoTSF::ReloadSettings(bool isInitialActivation) {
  ReloadAutoCorrectDictionaryIfChanged();
  const bool wasEnabled = engine_.GetSettings().imeEnabled;

  auto settings = SettingsStore::Load();
  if (isInitialActivation) {
    if (settings.startAs == suborno::engine::StartAsMode::English) {
      settings.imeEnabled = false;
    } else if (settings.startAs == suborno::engine::StartAsMode::Bangla) {
      settings.imeEnabled = true;
    }
    if (!settings.rememberLastLayout) {
      settings.currentLayout = suborno::engine::LayoutId::BornoPhonetic;
    }
  }
  engine_.SetSettings(settings);
  CandidateWindow::GetInstance().ApplySettings(settings);
  SyncGlobalSettings();

  if (pThreadMgr_ != nullptr && wasEnabled != settings.imeEnabled) {
    const HRESULT hr = SyncKeyboardOpenCloseCompartment();
    if (FAILED(hr)) {
      DiagnosticTrace("ReloadSettings keyboard compartment sync failed", hr);
    }
  }
  if (pLangBarButton_ != nullptr) {
    pLangBarButton_->UpdateUI();
  }
}

void SubornoTSF::SyncGlobalSettings() {
  const auto &settings = engine_.GetSettings();
  g_isImeEnabled.store(settings.imeEnabled);
  g_phoneticCorrection.store(settings.phoneticAutoCorrect);
  g_typingStyle.store(static_cast<DWORD>(settings.typingStyle));
  g_currentLayout.store(static_cast<DWORD>(settings.currentLayout));
}

HRESULT SubornoTSF::SyncKeyboardOpenCloseCompartment() {
  if (pThreadMgr_ == nullptr) {
    return E_UNEXPECTED;
  }
  const bool open = engine_.GetSettings().imeEnabled;
  const BoolCompartment keyboard(pThreadMgr_, tfClientId_, GUID_COMPARTMENT_KEYBOARD_OPENCLOSE);
  const HRESULT hr = keyboard.Write(open ? TRUE : FALSE);
  DiagnosticTrace(open ? "Keyboard mode open" : "Keyboard mode closed", hr);
  return hr;
}

// ---------------------------------------------------------------------------
// Activation lifecycle
// ---------------------------------------------------------------------------

STDMETHODIMP SubornoTSF::ActivateEx(ITfThreadMgr *pThreadMgr, TfClientId tfClientId,
                                    DWORD dwFlags) {
  DiagnosticTrace("ActivateEx begin");
  if (pThreadMgr == nullptr) {
    DiagnosticTrace("ActivateEx null thread manager", E_INVALIDARG);
    return E_INVALIDARG;
  }

  pThreadMgr_ = pThreadMgr;
  pThreadMgr_->AddRef();
  tfClientId_ = tfClientId;
  activateFlags_ = dwFlags;

  InitEngineResources();
  ReloadSettings(true);
  DiagnosticTrace(g_isImeEnabled.load() ? "ActivateEx IME enabled" : "ActivateEx IME disabled");

  // Every registration step except the language bar is mandatory: failing
  // one unwinds through Deactivate so no half-registered service remains.
  struct Step {
    bool (SubornoTSF::*run)();
    const char *failedMessage;
    const char *succeededMessage;
    bool mandatory;
  };
  const std::array<Step, 8> steps{{
      {&SubornoTSF::InitThreadMgrEventSink, "InitThreadMgrEventSink failed",
       "InitThreadMgrEventSink succeeded", true},
      {&SubornoTSF::InitKeyEventSink, "InitKeyEventSink failed", "InitKeyEventSink succeeded",
       true},
      {&SubornoTSF::InitPreservedKeys, "InitPreservedKeys failed", "InitPreservedKeys succeeded",
       true},
      {&SubornoTSF::InitActiveLanguageProfileNotifySink,
       "InitActiveLanguageProfileNotifySink failed",
       "InitActiveLanguageProfileNotifySink succeeded", true},
      {&SubornoTSF::InitThreadFocusSink, "InitThreadFocusSink failed",
       "InitThreadFocusSink succeeded", true},
      {&SubornoTSF::InitDisplayAttributeGuidAtom, "InitDisplayAttributeGuidAtom failed",
       "InitDisplayAttributeGuidAtom succeeded", true},
      {&SubornoTSF::InitFunctionProvider, "InitFunctionProvider failed",
       "InitFunctionProvider succeeded", true},
      {&SubornoTSF::InitLanguageBar, "InitLanguageBar failed", "InitLanguageBar succeeded", false},
  }};
  for (const Step &step : steps) {
    if ((this->*step.run)()) {
      const bool preservedStep = step.run == &SubornoTSF::InitPreservedKeys;
      DiagnosticTrace(preservedStep && !preservedKeyRegistered_ ? "InitPreservedKeys not preserved"
                                                                : step.succeededMessage);
      continue;
    }
    DiagnosticTrace(step.failedMessage, E_FAIL);
    if (step.mandatory) {
      Deactivate();
      return E_FAIL;
    }
  }

  Owned<ITfDocumentMgr> focusedDocument;
  if (SUCCEEDED(pThreadMgr_->GetFocus(focusedDocument.Put())) && focusedDocument) {
    InitTextEditSink(focusedDocument.Get());
  }

  CandidateWindow::GetInstance().SetOnSelect([this](size_t index) {
    if (pContext_ != nullptr) {
      DispatchEdit(pContext_, tfClientId_, kAsyncEdit, [this, index](TfEditCookie ec) {
        return DoEditSessionCandidateSelect(ec, pContext_, index, false);
      });
      return;
    }
    if (!showingNextWordPredictions_ || pThreadMgr_ == nullptr) {
      return;
    }
    // A next-word prediction was picked while no composition exists, so the
    // word is inserted directly into whichever context currently has focus.
    Owned<ITfDocumentMgr> document;
    if (FAILED(pThreadMgr_->GetFocus(document.Put())) || !document) {
      return;
    }
    Owned<ITfContext> topContext;
    if (FAILED(document->GetTop(topContext.Put())) || !topContext) {
      return;
    }
    const std::string chosen = ToUtf8(CandidateWindow::GetInstance().GetCandidate(index));
    showingNextWordPredictions_ = false;
    CandidateWindow::GetInstance().ClearCandidates();
    if (!chosen.empty()) {
      ITfContext *target = topContext.Get();
      DispatchEdit(target, tfClientId_, kAsyncEdit, [this, target, chosen](TfEditCookie ec) {
        return DoEditSessionDirectUtf8(ec, target, chosen + " ");
      });
    }
  });

  DiagnosticTrace("ActivateEx completed");
  return S_OK;
}

STDMETHODIMP SubornoTSF::Deactivate() {
  DiagnosticTrace("Deactivate called");
  RequestSimpleCommit();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
  CandidateWindow::GetInstance().Destroy();

  UninitLanguageBar();
  UninitFunctionProvider();
  InitTextEditSink(nullptr);
  UninitThreadFocusSink();
  UninitActiveLanguageProfileNotifySink();
  UninitPreservedKeys();
  UninitKeyEventSink();
  UninitThreadMgrEventSink();

  if (pComposition_ != nullptr) {
    pComposition_->Release();
    pComposition_ = nullptr;
  }
  if (pContext_ != nullptr) {
    pContext_->Release();
    pContext_ = nullptr;
  }
  if (pThreadMgr_ != nullptr) {
    pThreadMgr_->Release();
    pThreadMgr_ = nullptr;
  }
  tfClientId_ = TF_CLIENTID_NULL;
  return S_OK;
}

// Document-manager and text-edit notifications need no action beyond keeping
// the text-edit sink attached to the focused document.
STDMETHODIMP SubornoTSF::OnInitDocumentMgr(_In_ ITfDocumentMgr * /*pDocMgr*/) {
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnUninitDocumentMgr(_In_ ITfDocumentMgr * /*pDocMgr*/) {
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnSetFocus(_In_ ITfDocumentMgr *pDocMgrFocus,
                                    _In_ ITfDocumentMgr * /*pDocMgrPrevFocus*/) {
  DiagnosticTrace(pDocMgrFocus != nullptr ? "OnSetFocus document manager"
                                          : "OnSetFocus null document manager");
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
  DiagnosticTrace(fForeground ? "OnSetFocus key sink foreground"
                              : "OnSetFocus key sink background");
  if (!fForeground) {
    RequestSimpleCommit();
    showingNextWordPredictions_ = false;
    CandidateWindow::GetInstance().Hide();
  }
  return S_OK;
}

// ---------------------------------------------------------------------------
// Key classification
// ---------------------------------------------------------------------------

bool SubornoTSF::IsKeyboardDisabled(ITfContext *pContext) const {
  if (pThreadMgr_ == nullptr || pContext == nullptr) {
    return true;
  }
  // Both compartments live on the focused context; reading them from the
  // thread manager would report unrelated state.
  BOOL disabled = FALSE;
  const BoolCompartment disabledCompartment(pContext, tfClientId_,
                                            GUID_COMPARTMENT_KEYBOARD_DISABLED);
  if (SUCCEEDED(disabledCompartment.Read(disabled)) && disabled) {
    return true;
  }
  BOOL emptyContext = FALSE;
  const BoolCompartment emptyCompartment(pContext, tfClientId_, GUID_COMPARTMENT_EMPTYCONTEXT);
  return SUCCEEDED(emptyCompartment.Read(emptyContext)) && emptyContext;
}

wchar_t SubornoTSF::TranslateVirtualKey(UINT vk) const {
  // Physical keys are read through the US layout (00000409) regardless of
  // the active Windows profile, matching the registered 0x0409 profiles.
  static const HKL usLayout = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
  const HKL layout = usLayout != nullptr ? usLayout : GetKeyboardLayout(0);
  if (layout == nullptr) {
    return 0;
  }
  BYTE keyboardState[256]{};
  if (GetKeyboardState(keyboardState) == FALSE) {
    return 0;
  }
  if (engine_.GetSettings().ignoreCapsLock) {
    keyboardState[VK_CAPITAL] = static_cast<BYTE>(keyboardState[VK_CAPITAL] & 0xFEU);
  }
  wchar_t translated = L'\0';
  const int produced =
      ToUnicodeEx(vk, MapVirtualKeyW(vk, 0), keyboardState, &translated, 1, 0, layout);
  return produced == 1 ? translated : wchar_t{0};
}

bool SubornoTSF::IsToggleShortcut(WPARAM wParam) const {
  const Modifiers mod = Modifiers::Snapshot();
  const bool banglaKey = wParam == 'B' || wParam == 'b';

  // Ctrl+Alt+B stays available as a fallback whenever TSF did not accept it
  // as a preserved key; the preserved-key callback handles it otherwise.
  if (!preservedKeyRegistered_ && banglaKey && mod.ctrl && mod.alt && !mod.shift) {
    return true;
  }

  using suborno::engine::LayoutShortcut;
  const LayoutShortcut configured = engine_.GetSettings().layoutShortcut;
  const std::array<std::pair<LayoutShortcut, WPARAM>, 6> functionKeys{{
      {LayoutShortcut::F1, VK_F1},
      {LayoutShortcut::F2, VK_F2},
      {LayoutShortcut::F3, VK_F3},
      {LayoutShortcut::F4, VK_F4},
      {LayoutShortcut::F10, VK_F10},
      {LayoutShortcut::F12, VK_F12},
  }};
  for (const auto &[shortcut, vk] : functionKeys) {
    if (configured == shortcut) {
      return wParam == vk && !mod.ctrl && !mod.alt && !mod.shift;
    }
  }
  switch (configured) {
  case LayoutShortcut::CtrlSpace:
    return wParam == VK_SPACE && mod.ctrl && !mod.alt && !mod.shift;
  case LayoutShortcut::AltShift:
    return wParam == VK_SHIFT && mod.alt && !mod.ctrl;
  case LayoutShortcut::WinSpace:
    return wParam == VK_SPACE && mod.win && !mod.ctrl && !mod.alt;
  case LayoutShortcut::CtrlAltB:
    return banglaKey && mod.ctrl && mod.alt && !mod.shift;
  default:
    return false;
  }
}

SubornoTSF::KeyAction SubornoTSF::ClassifyKeyDown(ITfContext *pContext, WPARAM wParam,
                                                  char &outAscii, size_t &outCandIdx) const {
  outAscii = '\0';
  outCandIdx = 0;
  if (IsKeyboardDisabled(pContext)) {
    return KeyAction::None;
  }
  if (IsToggleShortcut(wParam)) {
    return KeyAction::ToggleIme;
  }

  const Modifiers mod = Modifiers::Snapshot();
  if (mod.ctrl) {
    const bool cancelComposition = g_isImeEnabled.load() && wParam == VK_BACK && IsComposing();
    return cancelComposition ? KeyAction::Cancel : KeyAction::None;
  }
  if (mod.alt || !g_isImeEnabled.load()) {
    return KeyAction::None;
  }

  const auto &settings = engine_.GetSettings();
  const bool horizontal = settings.orientation == suborno::engine::CandidateOrientation::Horizontal;

  if (CandidateWindow::GetInstance().IsVisible()) {
    const bool previousKey = wParam == VK_UP || wParam == VK_LEFT;
    if (previousKey && (showingNextWordPredictions_ || horizontal || wParam == VK_UP)) {
      return KeyAction::CandidatePrev;
    }
    if (wParam == VK_DOWN || wParam == VK_TAB || (wParam == VK_RIGHT && horizontal)) {
      return KeyAction::CandidateNext;
    }
    if (settings.selectCandidateWithNumbers && !mod.shift && wParam >= '1' && wParam <= '9') {
      const size_t index = static_cast<size_t>(wParam - '1');
      if (index < CandidateWindow::GetInstance().GetCandidateCount()) {
        outCandIdx = index;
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
    switch (wParam) {
    case VK_BACK:
      return KeyAction::Backspace;
    case VK_ESCAPE:
      return KeyAction::Cancel;
    case VK_RETURN:
    case VK_SPACE:
    case VK_LEFT:
    case VK_RIGHT:
    case VK_HOME:
    case VK_END:
      return KeyAction::CommitAndForward;
    default:
      break;
    }
  }

  if (settings.mapNumpadToBanglaNumbers && wParam >= VK_NUMPAD0 && wParam <= VK_NUMPAD9) {
    outAscii = static_cast<char>('0' + (wParam - VK_NUMPAD0));
    return KeyAction::NumpadDigit;
  }

  const wchar_t translated = TranslateVirtualKey(static_cast<UINT>(wParam));
  if (translated >= 0x21 && translated <= 0x7E) {
    outAscii = static_cast<char>(translated);
    return KeyAction::InputChar;
  }
  return KeyAction::None;
}

STDMETHODIMP SubornoTSF::OnTestKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM /*lParam*/,
                                       BOOL *pIsEaten) {
  if (pIsEaten == nullptr) {
    return E_INVALIDARG;
  }
  // This instance may live in another client process and never see the
  // editor's refresh notification, so shared state is re-read here, ahead of
  // the real key-down callback.
  ReloadAutoCorrectDictionaryIfChanged();
  ReloadSettings(false);

  char ascii = '\0';
  size_t candidateIndex = 0;
  const bool eaten = ClassifyKeyDown(pContext, wParam, ascii, candidateIndex) != KeyAction::None;
  *pIsEaten = eaten ? TRUE : FALSE;
  DiagnosticTrace(eaten ? "OnTestKeyDown eaten" : "OnTestKeyDown passed", eaten ? S_OK : S_FALSE,
                  wParam);
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM /*lParam*/,
                                   BOOL *pIsEaten) {
  if (pIsEaten == nullptr) {
    return E_INVALIDARG;
  }
  char ascii = '\0';
  size_t candidateIndex = 0;
  const KeyAction action = ClassifyKeyDown(pContext, wParam, ascii, candidateIndex);
  *pIsEaten = action != KeyAction::None ? TRUE : FALSE;

  const auto dispatchAsync = [this, pContext](CallbackSession::Work work) {
    DispatchEdit(pContext, tfClientId_, kAsyncEdit, std::move(work));
  };

  switch (action) {
  case KeyAction::ToggleIme:
    ToggleImeFromUi();
    break;

  case KeyAction::InputChar:
    showingNextWordPredictions_ = false;
    dispatchAsync([this, pContext, ascii](TfEditCookie ec) {
      return DoEditSessionChar(ec, pContext, ascii);
    });
    break;

  case KeyAction::NumpadDigit: {
    const char *banglaDigit = suborno::engine::MapAsciiDigitToBanglaUtf8(ascii);
    if (banglaDigit != nullptr) {
      showingNextWordPredictions_ = false;
      const std::string digitUtf8(banglaDigit);
      dispatchAsync([this, pContext, digitUtf8](TfEditCookie ec) {
        if (IsComposing()) {
          DoEditSessionCommit(ec, pContext, false);
        }
        return DoEditSessionDirectUtf8(ec, pContext, digitUtf8);
      });
    }
    break;
  }

  case KeyAction::Backspace:
    dispatchAsync(
        [this, pContext](TfEditCookie ec) { return DoEditSessionBackspace(ec, pContext); });
    break;

  case KeyAction::Cancel:
    showingNextWordPredictions_ = false;
    dispatchAsync([this, pContext](TfEditCookie ec) { return DoEditSessionCancel(ec, pContext); });
    break;

  case KeyAction::Commit:
    dispatchAsync(
        [this, pContext](TfEditCookie ec) { return DoEditSessionCommit(ec, pContext, false); });
    break;

  case KeyAction::CommitAndForward: {
    // The commit runs synchronously inside this callback. Space is eaten
    // and inserted by the service itself, because once the test callback
    // reported the key as eaten the application receives no character for
    // it; Return and caret keys are forwarded after committing so the
    // application performs its own newline or caret movement.
    const bool appendSpace = wParam == VK_SPACE;
    const int selected = CandidateWindow::GetInstance().IsVisible()
                             ? CandidateWindow::GetInstance().GetSelectedIndex()
                             : 0;
    const HRESULT committed = DispatchEdit(
        pContext, tfClientId_, kSyncEdit, [this, pContext, selected, appendSpace](TfEditCookie ec) {
          if (CandidateWindow::GetInstance().IsVisible() && !showingNextWordPredictions_) {
            return DoEditSessionCandidateSelect(ec, pContext, static_cast<size_t>(selected),
                                                appendSpace, appendSpace);
          }
          return DoEditSessionCommit(ec, pContext, appendSpace, appendSpace);
        });
    if (FAILED(committed)) {
      DiagnosticTrace("OnKeyDown commit-before-forward failed", committed, wParam);
      *pIsEaten = TRUE;
    } else {
      *pIsEaten = appendSpace ? TRUE : FALSE;
    }
    break;
  }

  case KeyAction::CandidateSelect:
    dispatchAsync([this, pContext, candidateIndex](TfEditCookie ec) {
      if (!showingNextWordPredictions_) {
        return DoEditSessionCandidateSelect(ec, pContext, candidateIndex, false);
      }
      const std::string chosen =
          ToUtf8(CandidateWindow::GetInstance().GetCandidate(candidateIndex));
      showingNextWordPredictions_ = false;
      CandidateWindow::GetInstance().ClearCandidates();
      return chosen.empty() ? S_OK : DoEditSessionDirectUtf8(ec, pContext, chosen + " ");
    });
    break;

  case KeyAction::CandidateNext:
    CandidateWindow::GetInstance().SelectNext();
    break;

  case KeyAction::CandidatePrev:
    CandidateWindow::GetInstance().SelectPrev();
    break;

  case KeyAction::None:
    break;
  }
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnTestKeyUp(ITfContext * /*pContext*/, WPARAM /*wParam*/,
                                     LPARAM /*lParam*/, BOOL *pIsEaten) {
  if (pIsEaten == nullptr) {
    return E_INVALIDARG;
  }
  *pIsEaten = FALSE;
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnKeyUp(ITfContext * /*pContext*/, WPARAM /*wParam*/, LPARAM /*lParam*/,
                                 BOOL *pIsEaten) {
  if (pIsEaten == nullptr) {
    return E_INVALIDARG;
  }
  *pIsEaten = FALSE;
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnPreservedKey(ITfContext * /*pContext*/, REFGUID rguid, BOOL *pIsEaten) {
  if (pIsEaten == nullptr) {
    return E_INVALIDARG;
  }
  const bool isToggle = IsEqualGUID(rguid, GuidToggleImePreserveKey);
  if (isToggle) {
    ToggleImeFromUi();
  }
  *pIsEaten = isToggle ? TRUE : FALSE;
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnCompositionTerminated(TfEditCookie /*ecWrite*/,
                                                 _In_ ITfComposition * /*pComposition*/) {
  engine_.ProcessCancel();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
  if (pComposition_ != nullptr) {
    pComposition_->Release();
    pComposition_ = nullptr;
  }
  if (pContext_ != nullptr) {
    pContext_->Release();
    pContext_ = nullptr;
  }
  return S_OK;
}

// ---------------------------------------------------------------------------
// Display attributes, profile activation and function provider
// ---------------------------------------------------------------------------

STDMETHODIMP SubornoTSF::EnumDisplayAttributeInfo(_Out_ IEnumTfDisplayAttributeInfo **ppEnum) {
  if (ppEnum == nullptr) {
    return E_INVALIDARG;
  }
  *ppEnum = new (std::nothrow)::suborno::tsf::EnumDisplayAttributeInfo();
  return *ppEnum != nullptr ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP SubornoTSF::GetDisplayAttributeInfo(_In_ REFGUID guidInfo,
                                                 _Out_ ITfDisplayAttributeInfo **ppInfo) {
  if (ppInfo == nullptr) {
    return E_INVALIDARG;
  }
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
  return *ppInfo != nullptr ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP SubornoTSF::OnActivated(_In_ REFCLSID clsid, _In_ REFGUID guidProfile,
                                     _In_ BOOL isActivated) {
  DiagnosticTrace(isActivated ? "OnActivated profile enabled" : "OnActivated profile disabled",
                  S_OK, guidProfile.Data1);
  if (!IsEqualCLSID(clsid, SubornoTSFCLSID)) {
    return S_OK;
  }

  using suborno::engine::LayoutId;
  const std::array<std::pair<const GUID *, LayoutId>, 5> profileLayouts{{
      {&GuidProfileSuborno, LayoutId::BornoPhonetic},
      {&GuidProfileAvroPhonetic, LayoutId::AvroPhonetic},
      {&GuidProfileKhipro, LayoutId::Khipro},
      {&GuidProfileNational, LayoutId::National},
      {&GuidProfileProbhat, LayoutId::Probhat},
  }};
  LayoutId layout = static_cast<LayoutId>(0);
  for (const auto &[profileGuid, profileLayout] : profileLayouts) {
    if (IsEqualGUID(guidProfile, *profileGuid)) {
      layout = profileLayout;
      break;
    }
  }
  if (static_cast<uint32_t>(layout) == 0) {
    return S_OK;
  }

  if (!isActivated) {
    if (pLangBarButton_ != nullptr) {
      pLangBarButton_->SetStatus(TF_LBI_STATUS_HIDDEN, TRUE);
    }
    return S_OK;
  }

  // Finish whatever the outgoing profile was composing before the layout
  // changes underneath it, then refresh shared state for the new profile.
  RequestSimpleCommit();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
  DiagnosticTrace("OnActivated refreshing auto-correct dictionary", S_OK, guidProfile.Data1);
  ReloadAutoCorrectDictionaryIfChanged();

  auto settings = SettingsStore::Load();
  settings.currentLayout = layout;
  engine_.SetSettings(settings);
  CandidateWindow::GetInstance().ApplySettings(settings);
  SyncGlobalSettings();

  const HRESULT keyboardHr = SyncKeyboardOpenCloseCompartment();
  if (FAILED(keyboardHr)) {
    DiagnosticTrace("OnActivated keyboard open/close synchronization failed", keyboardHr,
                    guidProfile.Data1);
  }
  if (SettingsStore::Save(settings)) {
    SettingsStore::NotifySettingsChanged();
  } else {
    // Windows has already switched profiles, so the runtime layout stays
    // aligned with it even though persisting the choice failed.
    DiagnosticTrace("OnActivated could not persist the active layout to HKCU", E_FAIL,
                    guidProfile.Data1);
  }

  if (pLangBarButton_ != nullptr) {
    pLangBarButton_->SetStatus(TF_LBI_STATUS_HIDDEN, FALSE);
    pLangBarButton_->UpdateUI();
  }
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnSetThreadFocus() {
  DiagnosticTrace("OnSetThreadFocus");
  return S_OK;
}

STDMETHODIMP SubornoTSF::OnKillThreadFocus() {
  DiagnosticTrace("OnKillThreadFocus");
  RequestSimpleCommit();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().Hide();
  return S_OK;
}

STDMETHODIMP SubornoTSF::GetType(_Out_ GUID *pguid) {
  if (pguid == nullptr) {
    return E_INVALIDARG;
  }
  *pguid = GUID_NULL;
  return S_OK;
}

namespace {
HRESULT AllocBstr(const wchar_t *text, BSTR *out) {
  if (out == nullptr) {
    return E_INVALIDARG;
  }
  *out = SysAllocString(text);
  return *out != nullptr ? S_OK : E_OUTOFMEMORY;
}
} // namespace

STDMETHODIMP SubornoTSF::GetDescription(_Out_ BSTR *pbstrDesc) {
  return AllocBstr(L"Suborno IME Touch Keyboard Provider", pbstrDesc);
}

STDMETHODIMP SubornoTSF::GetFunction(_In_ REFGUID rguid, _In_ REFIID riid,
                                     _Outptr_ IUnknown **ppunk) {
  if (ppunk == nullptr) {
    return E_INVALIDARG;
  }
  *ppunk = nullptr;
  const bool wanted = IsEqualGUID(rguid, GUID_NULL) &&
                      (IsEqualIID(riid, IID_ITfFnGetPreferredTouchKeyboardLayout) ||
                       IsEqualIID(riid, IID_ITfFunction));
  if (!wanted) {
    return E_NOINTERFACE;
  }
  return QueryInterface(riid, reinterpret_cast<void **>(ppunk));
}

STDMETHODIMP SubornoTSF::GetDisplayName(_Out_ BSTR *pbstrDisplayName) {
  return AllocBstr(L"Suborno Touch Keyboard", pbstrDisplayName);
}

STDMETHODIMP SubornoTSF::GetLayout(_Out_ TKBLayoutType *ptkblayoutType,
                                   _Out_ WORD *pwPreferredLayoutId) {
  if (ptkblayoutType == nullptr || pwPreferredLayoutId == nullptr) {
    return E_INVALIDARG;
  }
  *ptkblayoutType = TKBLT_OPTIMIZED;
  *pwPreferredLayoutId = TKBL_CLASSIC_TRADITIONAL_CHINESE_PHONETIC;
  return S_OK;
}

// ---------------------------------------------------------------------------
// UI-initiated mode and layout changes
// ---------------------------------------------------------------------------

void SubornoTSF::ToggleImeFromUi() {
  RequestSimpleCommit();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();

  const PersistResult result = MutateAndPersist(engine_, [this] { engine_.ToggleImeEnabled(); });
  SyncGlobalSettings();
  SettingsStore::NotifySettingsChanged();

  const HRESULT keyboardHr = SyncKeyboardOpenCloseCompartment();
  if (result == PersistResult::Saved) {
    if (FAILED(keyboardHr)) {
      DiagnosticTrace("ToggleImeFromUi keyboard compartment sync failed", keyboardHr);
    }
  } else {
    DiagnosticTrace(
        result == PersistResult::RolledBack
            ? "ToggleImeFromUi persistence failed; previous registry preferences restored"
            : "ToggleImeFromUi persistence and registry rollback failed; reloaded saved settings",
        FAILED(keyboardHr) ? keyboardHr : E_FAIL);
  }
  if (pLangBarButton_ != nullptr) {
    pLangBarButton_->UpdateUI();
  }
}

void SubornoTSF::SwitchLayoutFromUi(suborno::engine::LayoutId layout) {
  RequestSimpleCommit();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();

  const PersistResult result =
      MutateAndPersist(engine_, [this, layout] { engine_.SwitchToLayout(layout); });
  SyncGlobalSettings();
  SettingsStore::NotifySettingsChanged();

  if (result == PersistResult::RolledBack) {
    DiagnosticTrace("SwitchLayoutFromUi persist failed; previous settings restored", E_FAIL);
  } else if (result == PersistResult::Reloaded) {
    DiagnosticTrace("SwitchLayoutFromUi persist and rollback failed; settings reloaded", E_FAIL);
  }
  if (pLangBarButton_ != nullptr) {
    pLangBarButton_->UpdateUI();
  }
}

// ---------------------------------------------------------------------------
// Composition primitives
// ---------------------------------------------------------------------------

HRESULT SubornoTSF::EnsureComposition(TfEditCookie ec, ITfContext *pContext) {
  if (pContext == nullptr) {
    return E_INVALIDARG;
  }
  if (pComposition_ != nullptr) {
    return S_OK;
  }

  Owned<ITfInsertAtSelection> insert;
  HRESULT hr = QueryFor(pContext, IID_ITfInsertAtSelection, insert);
  if (FAILED(hr)) {
    return hr;
  }
  Owned<ITfRange> insertionRange;
  hr = insert->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, insertionRange.Put());
  insert.Reset();
  if (FAILED(hr)) {
    return hr;
  }
  if (!insertionRange) {
    return E_UNEXPECTED;
  }

  Owned<ITfContextComposition> contextComposition;
  hr = QueryFor(pContext, IID_ITfContextComposition, contextComposition);
  if (FAILED(hr)) {
    return hr;
  }
  hr = contextComposition->StartComposition(
      ec, insertionRange.Get(), static_cast<ITfCompositionSink *>(this), &pComposition_);
  if (FAILED(hr) || pComposition_ == nullptr) {
    if (pComposition_ != nullptr) {
      pComposition_->Release();
      pComposition_ = nullptr;
    }
    return FAILED(hr) ? hr : E_UNEXPECTED;
  }

  if (pContext_ != nullptr) {
    pContext_->Release();
  }
  pContext_ = pContext;
  pContext_->AddRef();
  return S_OK;
}

HRESULT SubornoTSF::SetCompositionText(TfEditCookie ec, ITfContext *pContext,
                                       const std::wstring &text) {
  if (pContext == nullptr) {
    return E_INVALIDARG;
  }
  if (pComposition_ == nullptr) {
    return E_FAIL;
  }
  if (!FitsInLong(text.size())) {
    return OverflowError();
  }

  Owned<ITfRange> range;
  HRESULT hr = pComposition_->GetRange(range.Put());
  if (FAILED(hr)) {
    return hr;
  }
  if (!range) {
    return E_UNEXPECTED;
  }
  hr = range->SetText(ec, 0, text.c_str(), static_cast<LONG>(text.size()));
  if (FAILED(hr)) {
    return hr;
  }

  // From here on everything is presentation: the text is already replaced,
  // so display-attribute and caret failures must not fail the update.
  if (displayAttrInputAtom_ != TF_INVALID_GUIDATOM) {
    Owned<ITfProperty> attributeProperty;
    if (SUCCEEDED(pContext->GetProperty(GUID_PROP_ATTRIBUTE, attributeProperty.Put())) &&
        attributeProperty) {
      VARIANT atom{};
      atom.vt = VT_I4;
      atom.lVal = static_cast<LONG>(displayAttrInputAtom_);
      attributeProperty->SetValue(ec, range.Get(), &atom);
    }
  }

  Owned<ITfRange> caretRange;
  if (SUCCEEDED(range->Clone(caretRange.Put())) && caretRange &&
      SUCCEEDED(caretRange->Collapse(ec, TF_ANCHOR_END))) {
    TF_SELECTION selection{};
    selection.range = caretRange.Get();
    selection.style.ase = TF_AE_NONE;
    selection.style.fInterimChar = FALSE;
    pContext->SetSelection(ec, 1, &selection);
  }
  return S_OK;
}

void SubornoTSF::EndComposition(TfEditCookie ec, ITfContext *pContext) {
  if (pComposition_ == nullptr) {
    return;
  }
  Owned<ITfRange> range;
  if (pContext != nullptr && SUCCEEDED(pComposition_->GetRange(range.Put())) && range) {
    Owned<ITfProperty> attributeProperty;
    if (SUCCEEDED(pContext->GetProperty(GUID_PROP_ATTRIBUTE, attributeProperty.Put())) &&
        attributeProperty) {
      attributeProperty->Clear(ec, range.Get());
    }
  }
  pComposition_->EndComposition(ec);
  pComposition_->Release();
  pComposition_ = nullptr;
  if (pContext_ != nullptr) {
    pContext_->Release();
    pContext_ = nullptr;
  }
}

void SubornoTSF::RequestSimpleCommit() {
  if (!IsComposing() || pContext_ == nullptr) {
    return;
  }
  DispatchEdit(pContext_, tfClientId_, kSyncEdit,
               [this](TfEditCookie ec) { return DoEditSessionCommit(ec, pContext_, false); });
}

void SubornoTSF::ShowNextWordPredictions(TfEditCookie ec, ITfContext *pContext,
                                         const std::string &committedWordUtf8) {
  const auto &settings = engine_.GetSettings();
  if (!settings.showCandidateWindow || !settings.nextWordPrediction) {
    showingNextWordPredictions_ = false;
    return;
  }
  const std::vector<std::string> predictions = engine_.PredictNextWords(committedWordUtf8);
  if (predictions.empty()) {
    showingNextWordPredictions_ = false;
    return;
  }
  showingNextWordPredictions_ = true;
  CandidateWindow::GetInstance().SetCandidates(ToWideList(predictions));
  CandidateWindow::GetInstance().MoveToComposition(ec, pContext, nullptr);
}

namespace {
// Show the candidate list only when there is an actual choice to make;
// a single candidate is just the composition itself.
void RefreshCandidates(TfEditCookie ec, ITfContext *pContext, ITfComposition *composition,
                       bool windowEnabled, const std::vector<std::string> &candidatesUtf8) {
  if (windowEnabled && candidatesUtf8.size() > 1) {
    CandidateWindow::GetInstance().SetCandidates(ToWideList(candidatesUtf8));
    CandidateWindow::GetInstance().MoveToComposition(ec, pContext, composition);
  } else {
    CandidateWindow::GetInstance().ClearCandidates();
  }
}
} // namespace

HRESULT SubornoTSF::DoEditSessionChar(TfEditCookie ec, ITfContext *pContext, char ch) {
  HRESULT hr = EnsureComposition(ec, pContext);
  if (FAILED(hr)) {
    return hr;
  }
  const std::string previousRawKeys = engine_.RawKeys();
  const auto update = engine_.ProcessChar(ch);
  hr = SetCompositionText(ec, pContext, ToWide(update.composedUtf8));
  if (FAILED(hr)) {
    RewindEngine(engine_, previousRawKeys);
    if (previousRawKeys.empty() && pComposition_ != nullptr) {
      EndComposition(ec, pContext);
    }
    return hr;
  }
  RefreshCandidates(ec, pContext, pComposition_, engine_.GetSettings().showCandidateWindow,
                    update.candidatesUtf8);
  return S_OK;
}

HRESULT SubornoTSF::DoEditSessionDirectUtf8(TfEditCookie ec, ITfContext *pContext,
                                            const std::string &utf8) {
  if (utf8.empty()) {
    return S_OK;
  }
  if (pContext == nullptr) {
    return E_INVALIDARG;
  }
  const std::wstring wide = ToWide(utf8);
  if (!FitsInLong(wide.size())) {
    return OverflowError();
  }

  Owned<ITfInsertAtSelection> insert;
  HRESULT hr = QueryFor(pContext, IID_ITfInsertAtSelection, insert);
  if (FAILED(hr)) {
    return hr;
  }
  Owned<ITfRange> insertedRange;
  hr = insert->InsertTextAtSelection(ec, 0, wide.c_str(), static_cast<LONG>(wide.size()),
                                     insertedRange.Put());
  insert.Reset();
  if (FAILED(hr)) {
    return hr;
  }
  if (!insertedRange) {
    return E_UNEXPECTED;
  }

  hr = insertedRange->Collapse(ec, TF_ANCHOR_END);
  if (SUCCEEDED(hr)) {
    TF_SELECTION selection{};
    selection.range = insertedRange.Get();
    selection.style.ase = TF_AE_NONE;
    hr = pContext->SetSelection(ec, 1, &selection);
  }
  return hr;
}

HRESULT SubornoTSF::DoEditSessionBackspace(TfEditCookie ec, ITfContext *pContext) {
  if (!IsComposing()) {
    return S_OK;
  }
  const std::string previousRawKeys = engine_.RawKeys();
  const auto update = engine_.ProcessBackspace();
  if (!update.composing) {
    return DoEditSessionCancel(ec, pContext);
  }
  const HRESULT hr = SetCompositionText(ec, pContext, ToWide(update.composedUtf8));
  if (FAILED(hr)) {
    RewindEngine(engine_, previousRawKeys);
    return hr;
  }
  RefreshCandidates(ec, pContext, pComposition_, engine_.GetSettings().showCandidateWindow,
                    update.candidatesUtf8);
  return S_OK;
}

HRESULT SubornoTSF::DoEditSessionCancel(TfEditCookie ec, ITfContext *pContext) {
  if (pComposition_ != nullptr) {
    Owned<ITfRange> range;
    HRESULT hr = pComposition_->GetRange(range.Put());
    if (FAILED(hr)) {
      return hr;
    }
    if (!range) {
      return E_UNEXPECTED;
    }
    hr = range->SetText(ec, 0, L"", 0);
    range.Reset();
    if (FAILED(hr)) {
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
  const std::string pendingRawKeys = engine_.RawKeys();
  if (!pendingRawKeys.empty()) {
    const std::vector<std::string> candidates = engine_.BuildCandidates();
    const std::string committed =
        candidates.empty() ? engine_.ConvertString(pendingRawKeys, true) : candidates.front();
    const HRESULT hr = pComposition_ != nullptr
                           ? SetCompositionText(ec, pContext, ToWide(committed))
                           : DoEditSessionDirectUtf8(ec, pContext, committed);
    if (FAILED(hr)) {
      return hr;
    }
  }

  const auto update = engine_.ProcessCommit();
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
  EndComposition(ec, pContext);

  if (appendSpace) {
    const HRESULT hr = DoEditSessionDirectUtf8(ec, pContext, " ");
    if (FAILED(hr)) {
      return hr;
    }
  }
  if (showNextWordPredictions && !update.committedUtf8.empty()) {
    ShowNextWordPredictions(ec, pContext, update.committedUtf8);
  }
  return S_OK;
}

HRESULT SubornoTSF::DoEditSessionCandidateSelect(TfEditCookie ec, ITfContext *pContext, size_t idx,
                                                 bool showNextWordPredictions, bool appendSpace) {
  const std::string rawKeys = engine_.RawKeys();
  if (!rawKeys.empty()) {
    const std::vector<std::string> candidates = engine_.BuildCandidates();
    const std::string chosen =
        idx < candidates.size() ? candidates[idx] : engine_.ConvertString(rawKeys, true);
    const HRESULT hr = pComposition_ != nullptr ? SetCompositionText(ec, pContext, ToWide(chosen))
                                                : DoEditSessionDirectUtf8(ec, pContext, chosen);
    if (FAILED(hr)) {
      return hr;
    }
  }

  const auto update = engine_.SelectCandidate(idx);
  if (!rawKeys.empty() && !update.committedUtf8.empty() && idx > 0) {
    SettingsStore::SaveLearntChoice(rawKeys, update.committedUtf8);
  }
  showingNextWordPredictions_ = false;
  CandidateWindow::GetInstance().ClearCandidates();
  EndComposition(ec, pContext);

  if (appendSpace) {
    const HRESULT hr = DoEditSessionDirectUtf8(ec, pContext, " ");
    if (FAILED(hr)) {
      return hr;
    }
  }
  if (showNextWordPredictions && !update.committedUtf8.empty()) {
    ShowNextWordPredictions(ec, pContext, update.committedUtf8);
  }
  return S_OK;
}

// ---------------------------------------------------------------------------
// Sink registration
// ---------------------------------------------------------------------------

bool SubornoTSF::InitThreadMgrEventSink() {
  return AdviseOnThreadMgr(pThreadMgr_, IID_ITfThreadMgrEventSink,
                           static_cast<ITfThreadMgrEventSink *>(this), threadMgrEventSinkCookie_);
}

void SubornoTSF::UninitThreadMgrEventSink() {
  UnadviseOnThreadMgr(pThreadMgr_, threadMgrEventSinkCookie_);
}

bool SubornoTSF::InitKeyEventSink() {
  Owned<ITfKeystrokeMgr> keystrokeMgr;
  if (FAILED(QueryFor(pThreadMgr_, IID_ITfKeystrokeMgr, keystrokeMgr))) {
    return false;
  }
  return SUCCEEDED(
      keystrokeMgr->AdviseKeyEventSink(tfClientId_, static_cast<ITfKeyEventSink *>(this), TRUE));
}

void SubornoTSF::UninitKeyEventSink() {
  if (pThreadMgr_ == nullptr) {
    return;
  }
  Owned<ITfKeystrokeMgr> keystrokeMgr;
  if (SUCCEEDED(QueryFor(pThreadMgr_, IID_ITfKeystrokeMgr, keystrokeMgr))) {
    keystrokeMgr->UnadviseKeyEventSink(tfClientId_);
  }
}

namespace {
TF_PRESERVEDKEY TogglePreservedKey() {
  TF_PRESERVEDKEY key{};
  key.uVKey = 'B';
  key.uModifiers = TF_MOD_CONTROL | TF_MOD_ALT;
  return key;
}
} // namespace

bool SubornoTSF::InitPreservedKeys() {
  Owned<ITfKeystrokeMgr> keystrokeMgr;
  if (FAILED(QueryFor(pThreadMgr_, IID_ITfKeystrokeMgr, keystrokeMgr))) {
    return false;
  }
  const TF_PRESERVEDKEY key = TogglePreservedKey();
  const wchar_t description[] = L"Toggle Suborno Bangla/English (Ctrl+Alt+B)";
  const HRESULT hr =
      keystrokeMgr->PreserveKey(tfClientId_, GuidToggleImePreserveKey, &key, description,
                                static_cast<ULONG>(wcslen(description)));
  // Refusal is not fatal: key classification keeps Ctrl+Alt+B working.
  preservedKeyRegistered_ = SUCCEEDED(hr);
  return true;
}

void SubornoTSF::UninitPreservedKeys() {
  if (pThreadMgr_ == nullptr || !preservedKeyRegistered_) {
    return;
  }
  Owned<ITfKeystrokeMgr> keystrokeMgr;
  if (SUCCEEDED(QueryFor(pThreadMgr_, IID_ITfKeystrokeMgr, keystrokeMgr))) {
    const TF_PRESERVEDKEY key = TogglePreservedKey();
    keystrokeMgr->UnpreserveKey(GuidToggleImePreserveKey, &key);
  }
  preservedKeyRegistered_ = false;
}

bool SubornoTSF::InitTextEditSink(ITfDocumentMgr *pDocMgr) {
  // Detach from the previously focused document first, whatever comes next.
  if (pTextEditSinkContext_ != nullptr) {
    if (textEditSinkCookie_ != TF_INVALID_COOKIE) {
      Owned<ITfSource> source;
      if (SUCCEEDED(QueryFor(pTextEditSinkContext_, IID_ITfSource, source))) {
        source->UnadviseSink(textEditSinkCookie_);
      }
    }
    pTextEditSinkContext_->Release();
    pTextEditSinkContext_ = nullptr;
    textEditSinkCookie_ = TF_INVALID_COOKIE;
  }

  if (pDocMgr == nullptr) {
    return true;
  }
  HRESULT hr = pDocMgr->GetTop(&pTextEditSinkContext_);
  if (FAILED(hr) || pTextEditSinkContext_ == nullptr) {
    if (pTextEditSinkContext_ != nullptr) {
      pTextEditSinkContext_->Release();
      pTextEditSinkContext_ = nullptr;
    }
    return false;
  }

  Owned<ITfSource> source;
  hr = QueryFor(pTextEditSinkContext_, IID_ITfSource, source);
  if (FAILED(hr)) {
    pTextEditSinkContext_->Release();
    pTextEditSinkContext_ = nullptr;
    return false;
  }
  hr = source->AdviseSink(IID_ITfTextEditSink, static_cast<ITfTextEditSink *>(this),
                          &textEditSinkCookie_);
  if (FAILED(hr)) {
    pTextEditSinkContext_->Release();
    pTextEditSinkContext_ = nullptr;
    textEditSinkCookie_ = TF_INVALID_COOKIE;
    return false;
  }
  return true;
}

bool SubornoTSF::InitActiveLanguageProfileNotifySink() {
  return AdviseOnThreadMgr(pThreadMgr_, IID_ITfActiveLanguageProfileNotifySink,
                           static_cast<ITfActiveLanguageProfileNotifySink *>(this),
                           activeLangProfileSinkCookie_);
}

void SubornoTSF::UninitActiveLanguageProfileNotifySink() {
  UnadviseOnThreadMgr(pThreadMgr_, activeLangProfileSinkCookie_);
}

bool SubornoTSF::InitThreadFocusSink() {
  return AdviseOnThreadMgr(pThreadMgr_, IID_ITfThreadFocusSink,
                           static_cast<ITfThreadFocusSink *>(this), threadFocusSinkCookie_);
}

void SubornoTSF::UninitThreadFocusSink() {
  UnadviseOnThreadMgr(pThreadMgr_, threadFocusSinkCookie_);
}

bool SubornoTSF::InitFunctionProvider() {
  // Optional capability: a thread manager without a single-sink source
  // simply means no touch-keyboard function provider is offered.
  Owned<ITfSourceSingle> sourceSingle;
  if (FAILED(QueryFor(pThreadMgr_, IID_ITfSourceSingle, sourceSingle))) {
    return true;
  }
  sourceSingle->AdviseSingleSink(tfClientId_, IID_ITfFunctionProvider,
                                 static_cast<ITfFunctionProvider *>(this));
  return true;
}

void SubornoTSF::UninitFunctionProvider() {
  if (pThreadMgr_ == nullptr) {
    return;
  }
  Owned<ITfSourceSingle> sourceSingle;
  if (SUCCEEDED(QueryFor(pThreadMgr_, IID_ITfSourceSingle, sourceSingle))) {
    sourceSingle->UnadviseSingleSink(tfClientId_, IID_ITfFunctionProvider);
  }
}

bool SubornoTSF::InitLanguageBar() {
  Owned<ITfLangBarItemMgr> itemMgr;
  if (FAILED(QueryFor(pThreadMgr_, IID_ITfLangBarItemMgr, itemMgr))) {
    return false;
  }
  pLangBarButton_ = new (std::nothrow) LangBarItemButton(this, GuidLangBarIMEMode, L"Suborno IME");
  if (pLangBarButton_ == nullptr) {
    return false;
  }
  const HRESULT hr = itemMgr->AddItem(static_cast<ITfLangBarItem *>(pLangBarButton_));
  if (FAILED(hr)) {
    pLangBarButton_->Release();
    pLangBarButton_ = nullptr;
    return false;
  }
  return true;
}

void SubornoTSF::UninitLanguageBar() {
  if (pLangBarButton_ == nullptr || pThreadMgr_ == nullptr) {
    return;
  }
  Owned<ITfLangBarItemMgr> itemMgr;
  if (SUCCEEDED(QueryFor(pThreadMgr_, IID_ITfLangBarItemMgr, itemMgr))) {
    itemMgr->RemoveItem(static_cast<ITfLangBarItem *>(pLangBarButton_));
  }
  pLangBarButton_->Release();
  pLangBarButton_ = nullptr;
}

bool SubornoTSF::InitDisplayAttributeGuidAtom() {
  Owned<ITfCategoryMgr> categoryMgr;
  const HRESULT created =
      CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr,
                       reinterpret_cast<void **>(categoryMgr.Put()));
  if (FAILED(created) || !categoryMgr) {
    return false;
  }
  return SUCCEEDED(categoryMgr->RegisterGUID(GuidDisplayAttributeInput, &displayAttrInputAtom_));
}

} // namespace suborno::tsf
