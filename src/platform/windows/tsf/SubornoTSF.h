// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include "../../../core/phonetic/ImeEngine.h"
#include "Private.h"

#include <string>

namespace suborno::tsf {

class LangBarItemButton;

class SubornoTSF final : public ITfTextInputProcessorEx,
                         public ITfThreadMgrEventSink,
                         public ITfTextEditSink,
                         public ITfKeyEventSink,
                         public ITfCompositionSink,
                         public ITfDisplayAttributeProvider,
                         public ITfActiveLanguageProfileNotifySink,
                         public ITfInputProcessorProfileActivationSink,
                         public ITfThreadFocusSink,
                         public ITfFunctionProvider,
                         public ITfFnGetPreferredTouchKeyboardLayout {
public:
  SubornoTSF();
  ~SubornoTSF();

  static HRESULT CreateInstance(_In_ IUnknown *pUnkOuter, REFIID riid, _Outptr_ void **ppvObj);

  // IUnknown
  STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void **ppvObj) override;
  STDMETHODIMP_(ULONG) AddRef() override;
  STDMETHODIMP_(ULONG) Release() override;

  // ITfTextInputProcessor
  STDMETHODIMP Activate(ITfThreadMgr *pThreadMgr, TfClientId tfClientId) override {
    return ActivateEx(pThreadMgr, tfClientId, 0);
  }

  // ITfTextInputProcessorEx
  STDMETHODIMP ActivateEx(ITfThreadMgr *pThreadMgr, TfClientId tfClientId, DWORD dwFlags) override;
  STDMETHODIMP Deactivate() override;

  // ITfThreadMgrEventSink
  STDMETHODIMP OnInitDocumentMgr(_In_ ITfDocumentMgr *pDocMgr) override;
  STDMETHODIMP OnUninitDocumentMgr(_In_ ITfDocumentMgr *pDocMgr) override;
  STDMETHODIMP OnSetFocus(_In_ ITfDocumentMgr *pDocMgrFocus,
                          _In_ ITfDocumentMgr *pDocMgrPrevFocus) override;
  STDMETHODIMP OnPushContext(_In_ ITfContext *pContext) override;
  STDMETHODIMP OnPopContext(_In_ ITfContext *pContext) override;

  // ITfTextEditSink
  STDMETHODIMP OnEndEdit(_In_ ITfContext *pContext, TfEditCookie ecReadOnly,
                         _In_ ITfEditRecord *pEditRecord) override;

  // ITfKeyEventSink
  STDMETHODIMP OnSetFocus(BOOL fForeground) override;
  STDMETHODIMP OnTestKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam,
                             BOOL *pIsEaten) override;
  STDMETHODIMP OnKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam,
                         BOOL *pIsEaten) override;
  STDMETHODIMP OnTestKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam,
                           BOOL *pIsEaten) override;
  STDMETHODIMP OnKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten) override;
  STDMETHODIMP OnPreservedKey(ITfContext *pContext, REFGUID rguid, BOOL *pIsEaten) override;

  // ITfCompositionSink
  STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite,
                                       _In_ ITfComposition *pComposition) override;

  // ITfDisplayAttributeProvider
  STDMETHODIMP EnumDisplayAttributeInfo(_Out_ IEnumTfDisplayAttributeInfo **ppEnum) override;
  STDMETHODIMP GetDisplayAttributeInfo(_In_ REFGUID guidInfo,
                                       _Out_ ITfDisplayAttributeInfo **ppInfo) override;

  // ITfActiveLanguageProfileNotifySink
  STDMETHODIMP OnActivated(_In_ REFCLSID clsid, _In_ REFGUID guidProfile,
                           _In_ BOOL isActivated) override;

  // ITfInputProcessorProfileActivationSink: profile activated/deactivated
  // in this thread, including a keyboard-layout (English) profile taking
  // over after Win+Space / Alt+Shift. This is the documented signal the
  // Win+Space key-state check could not provide once Space was released.
  STDMETHODIMP OnActivated(_In_ DWORD dwProfileType, _In_ LANGID langid, _In_ REFCLSID clsid,
                           _In_ REFGUID catid, _In_ REFGUID guidProfile, _In_ HKL hkl,
                           _In_ DWORD dwFlags) override;

  // ITfThreadFocusSink
  STDMETHODIMP OnSetThreadFocus() override;
  STDMETHODIMP OnKillThreadFocus() override;

  // ITfFunctionProvider
  STDMETHODIMP GetType(_Out_ GUID *pguid) override;
  STDMETHODIMP GetDescription(_Out_ BSTR *pbstrDesc) override;
  STDMETHODIMP GetFunction(_In_ REFGUID rguid, _In_ REFIID riid,
                           _Outptr_ IUnknown **ppunk) override;

  // ITfFunction / ITfFnGetPreferredTouchKeyboardLayout
  STDMETHODIMP GetDisplayName(_Out_ BSTR *pbstrDisplayName) override;
  STDMETHODIMP GetLayout(_Out_ TKBLayoutType *ptkblayoutType,
                         _Out_ WORD *pwPreferredLayoutId) override;

  // UI & EditSession callbacks
  void ToggleImeFromUi();
  void SwitchLayoutFromUi(suborno::engine::LayoutId layout);
  void ReloadSettings();

  HRESULT DoEditSessionChar(TfEditCookie ec, ITfContext *pContext, char ch);
  HRESULT DoEditSessionDirectUtf8(TfEditCookie ec, ITfContext *pContext, const std::string &utf8);
  HRESULT DoEditSessionBackspace(TfEditCookie ec, ITfContext *pContext);
  HRESULT DoEditSessionCancel(TfEditCookie ec, ITfContext *pContext);
  HRESULT DoEditSessionCommit(TfEditCookie ec, ITfContext *pContext, bool showNextWordPredictions,
                              bool appendSpace = false);
  HRESULT DoEditSessionCandidateSelect(TfEditCookie ec, ITfContext *pContext, size_t idx,
                                       bool showNextWordPredictions, bool appendSpace = false);

private:
  // Bodies of the COM entry points that can reach throwing code (engine,
  // settings store, string conversion). The public COM methods are thin
  // wrappers that run these behind com::InvokeComBoundary, so a C++
  // exception can never escape into the host application. Entry points
  // that cannot throw (QueryInterface, AddRef/Release, trivial getters
  // and sinks) have no Impl twin.
  static HRESULT CreateInstanceImpl(IUnknown *pUnkOuter, REFIID riid, void **ppvObj);
  HRESULT ActivateExImpl(ITfThreadMgr *pThreadMgr, TfClientId tfClientId, DWORD dwFlags);
  HRESULT DeactivateImpl();
  HRESULT OnSetFocusImpl(ITfDocumentMgr *pDocMgrFocus, ITfDocumentMgr *pDocMgrPrevFocus);
  HRESULT OnSetFocusImpl(BOOL fForeground);
  HRESULT OnTestKeyDownImpl(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten);
  HRESULT OnKeyDownImpl(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten);
  HRESULT OnPreservedKeyImpl(ITfContext *pContext, REFGUID rguid, BOOL *pIsEaten);
  HRESULT OnCompositionTerminatedImpl(TfEditCookie ecWrite, ITfComposition *pComposition);
  HRESULT OnActivatedImpl(REFCLSID clsid, REFGUID guidProfile, BOOL isActivated);
  HRESULT OnActivatedImpl(DWORD dwProfileType, LANGID langid, REFCLSID clsid, REFGUID catid,
                          REFGUID guidProfile, HKL hkl, DWORD dwFlags);
  HRESULT OnSetThreadFocusImpl();
  HRESULT OnKillThreadFocusImpl();

  enum class KeyAction {
    None,
    InputChar,
    NumpadDigit,
    Backspace,
    Cancel,
    Commit,
    CommitAndForward,
    CandidateNext,
    CandidatePrev,
    CandidateSelect,
    ToggleIme,
  };

  KeyAction ClassifyKeyDown(ITfContext *pContext, WPARAM wParam, char &outAscii, size_t &outCandIdx,
                            const char **outReason = nullptr) const;
  // P0 diagnostic evidence (opt-in SUBORNO_TSF_DIAGNOSTICS): actual
  // compartment values and per-stage key-path logs from inside this
  // instance's own process/thread. -1 = compartment absent/unreadable.
  struct CompartmentSnapshot {
    long openClose = -1;
    long conversion = -1;
    long disabled = -1;
    long emptyContext = -1;
  };
  CompartmentSnapshot ReadCompartments(ITfContext *pContext) const;
  void TraceKeyStage(const char *stage, ITfContext *pContext, WPARAM wParam,
                     const char *detail) const;
  void TraceActiveProfileIdentity(const char *stage) const;
  bool IsKeyboardDisabled(ITfContext *pContext) const;
  bool IsComposing() const noexcept {
    return pComposition_ != nullptr;
  }
  wchar_t TranslateVirtualKey(UINT vk) const;
  bool IsToggleShortcut(WPARAM wParam) const;
  void ShowNextWordPredictions(TfEditCookie ec, ITfContext *pContext,
                               const std::string &committedWordUtf8);

  void InitEngineResources();
  // Registry-change watcher: a helper thread waits on
  // RegNotifyChangeKeyValue(HKCU\Software\Suborno) and only PostMessages
  // this instance's message-only window; ReloadSettings then runs on the
  // owning TSF thread. The watcher never touches COM or engine state.
  void StartSettingsWatcher();
  void StopSettingsWatcher();
  static LRESULT CALLBACK SettingsWatcherWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  static DWORD WINAPI SettingsWatcherThreadProc(LPVOID param);
  void ReloadAutoCorrectDictionaryIfChanged();
  void SyncGlobalSettings();
  HRESULT SyncKeyboardOpenCloseCompartment();

  HRESULT EnsureComposition(TfEditCookie ec, ITfContext *pContext);
  HRESULT SetCompositionText(TfEditCookie ec, ITfContext *pContext, const std::wstring &text);
  void EndComposition(TfEditCookie ec, ITfContext *pContext);
  void RequestSimpleCommit();
  // A composition belongs to the ITfContext that started it; its range
  // must never be written with another context's edit cookie. When a
  // key arrives in a different context (focus moved or the focus-loss
  // commit was refused), the stale composition/engine state is dropped
  // first. Likewise a failed commit write clears the engine instead
  // of leaving raw keys that every later key retries or merges into.
  bool DropCompositionIfContextMismatch(ITfContext *pContext);
  void DropStaleCompositionState(const char *reason);
  void ClearStateAfterFailedCommit(TfEditCookie ec, ITfContext *pContext);

  bool InitThreadMgrEventSink();
  void UninitThreadMgrEventSink();
  bool InitKeyEventSink();
  void UninitKeyEventSink();
  bool InitPreservedKeys();
  void UninitPreservedKeys();
  bool InitTextEditSink(ITfDocumentMgr *pDocMgr);
  bool InitActiveLanguageProfileNotifySink();
  void UninitActiveLanguageProfileNotifySink();
  bool InitProfileActivationSink();
  void UninitProfileActivationSink();
  bool InitThreadFocusSink();
  void UninitThreadFocusSink();
  bool InitFunctionProvider();
  void UninitFunctionProvider();
  bool InitLanguageBar();
  void UninitLanguageBar();
  bool InitDisplayAttributeGuidAtom();

  ITfThreadMgr *pThreadMgr_ = nullptr;
  TfClientId tfClientId_ = TF_CLIENTID_NULL;
  DWORD activateFlags_ = 0;

  ITfComposition *pComposition_ = nullptr;
  ITfContext *pContext_ = nullptr;
  ITfContext *pTextEditSinkContext_ = nullptr;
  LangBarItemButton *pLangBarButton_ = nullptr;

  DWORD threadMgrEventSinkCookie_ = TF_INVALID_COOKIE;
  DWORD textEditSinkCookie_ = TF_INVALID_COOKIE;
  DWORD activeLangProfileSinkCookie_ = TF_INVALID_COOKIE;
  DWORD profileActivationSinkCookie_ = TF_INVALID_COOKIE;
  ULONGLONG winSpaceGestureTick_ = 0;
  // Mouse-switcher probe only (slice AI): when this thread last gained
  // / lost TSF thread focus, so a switch decision can be correlated
  // with "the user was just typing here" versus background fan-out.
  // No behaviour reads these yet; see TraceSwitchContextIdentity.
  ULONGLONG lastThreadFocusTick_ = 0;
  ULONGLONG lastThreadKillFocusTick_ = 0;
  DWORD threadFocusSinkCookie_ = TF_INVALID_COOKIE;
  TfGuidAtom displayAttrInputAtom_ = TF_INVALID_GUIDATOM;
  bool preservedKeyRegistered_ = false;
  bool showingNextWordPredictions_ = false;

  HWND settingsWatcherWindow_ = nullptr;
  bool settingsWatcherClassAcquired_ = false;
  HANDLE settingsWatcherThread_ = nullptr;
  HANDLE settingsWatcherStopEvent_ = nullptr;
  UINT settingsChangedMessage_ = 0;

  suborno::engine::ImeEngine engine_;
  std::wstring autoCorrectDictionaryPath_;
  ULONGLONG autoCorrectDictionaryWriteTime_ = 0;
  ULONGLONG autoCorrectDictionarySize_ = 0;
  bool autoCorrectDictionaryFingerprintValid_ = false;
  DWORD autoCorrectDictionaryRevision_ = 0;
  bool autoCorrectDictionaryRevisionValid_ = false;
  DWORD settingsRevision_ = 0;
  bool settingsRevisionValid_ = false;
  // Learnt-store revisions (SettingsStore::kLearnt*RevisionValue):
  // when another process clears/saves learnt choices, ReloadSettings
  // must drop this instance's in-memory copy too -- deleting the file
  // alone left already-open apps promoting cleared words.
  DWORD learntChoicesRevision_ = 0;
  bool learntChoicesRevisionValid_ = false;
  DWORD learntWordsClearRevision_ = 0;
  bool learntWordsClearRevisionValid_ = false;
  void ReloadLearntStateIfChanged();
  ULONGLONG autoCorrectDictionaryCheckTick_ = 0;
  LONG refCount_ = 1;
};

} // namespace suborno::tsf
