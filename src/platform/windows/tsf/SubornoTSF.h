// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../../../core/phonetic/ImeEngine.h"
#include "Private.h"

#include <string>

namespace suborno::tsf {

class LangBarItemButton;

// The in-process COM object Windows creates for each Suborno text-service
// activation. One instance carries the whole session: it receives key and
// document events from TSF, drives the platform-neutral engine, owns the
// live composition, and exposes the language-bar, display-attribute and
// touch-keyboard surfaces. Interface and member names are the contract the
// implementation and the COM server are built against.
class SubornoTSF final : public ITfTextInputProcessorEx,
                         public ITfThreadMgrEventSink,
                         public ITfTextEditSink,
                         public ITfKeyEventSink,
                         public ITfCompositionSink,
                         public ITfDisplayAttributeProvider,
                         public ITfActiveLanguageProfileNotifySink,
                         public ITfThreadFocusSink,
                         public ITfFunctionProvider,
                         public ITfFnGetPreferredTouchKeyboardLayout {
public:
  SubornoTSF();
  ~SubornoTSF();

  // COM class-factory entry point used by the server; aggregation is
  // rejected by the implementation.
  static HRESULT CreateInstance(_In_ IUnknown *pUnkOuter, REFIID riid, _Outptr_ void **ppvObj);

  // IUnknown: identity, interface discovery and the reference count that
  // also keeps the DLL loaded.
  STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void **ppvObj) override;
  STDMETHODIMP_(ULONG) AddRef() override;
  STDMETHODIMP_(ULONG) Release() override;

  // Activation. The flagless form is exactly the extended form with no
  // flags, so both spellings share one code path.
  STDMETHODIMP Activate(ITfThreadMgr *pThreadMgr, TfClientId tfClientId) override {
    return ActivateEx(pThreadMgr, tfClientId, 0);
  }
  STDMETHODIMP ActivateEx(ITfThreadMgr *pThreadMgr, TfClientId tfClientId, DWORD dwFlags) override;
  STDMETHODIMP Deactivate() override;

  // Key routing: the test variants decide whether a key belongs to the
  // IME, the plain variants then act on it. Preserved keys arrive through
  // their own callback.
  STDMETHODIMP OnSetFocus(BOOL fForeground) override;
  STDMETHODIMP OnTestKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam,
                             BOOL *pIsEaten) override;
  STDMETHODIMP OnKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam,
                         BOOL *pIsEaten) override;
  STDMETHODIMP OnTestKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam,
                           BOOL *pIsEaten) override;
  STDMETHODIMP OnKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten) override;
  STDMETHODIMP OnPreservedKey(ITfContext *pContext, REFGUID rguid, BOOL *pIsEaten) override;

  // Document-manager lifecycle and context stack notifications.
  STDMETHODIMP OnInitDocumentMgr(_In_ ITfDocumentMgr *pDocMgr) override;
  STDMETHODIMP OnUninitDocumentMgr(_In_ ITfDocumentMgr *pDocMgr) override;
  STDMETHODIMP OnSetFocus(_In_ ITfDocumentMgr *pDocMgrFocus,
                          _In_ ITfDocumentMgr *pDocMgrPrevFocus) override;
  STDMETHODIMP OnPushContext(_In_ ITfContext *pContext) override;
  STDMETHODIMP OnPopContext(_In_ ITfContext *pContext) override;

  // Post-edit notification for the context the session is watching.
  STDMETHODIMP OnEndEdit(_In_ ITfContext *pContext, TfEditCookie ecReadOnly,
                         _In_ ITfEditRecord *pEditRecord) override;

  // The host ended the composition from outside the IME.
  STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite,
                                       _In_ ITfComposition *pComposition) override;

  // Display attributes for composing and converted text.
  STDMETHODIMP EnumDisplayAttributeInfo(_Out_ IEnumTfDisplayAttributeInfo **ppEnum) override;
  STDMETHODIMP GetDisplayAttributeInfo(_In_ REFGUID guidInfo,
                                       _Out_ ITfDisplayAttributeInfo **ppInfo) override;

  // Language-profile activation changes for this text service.
  STDMETHODIMP OnActivated(_In_ REFCLSID clsid, _In_ REFGUID guidProfile,
                           _In_ BOOL isActivated) override;

  // Thread focus gain/loss.
  STDMETHODIMP OnSetThreadFocus() override;
  STDMETHODIMP OnKillThreadFocus() override;

  // Requests originating in Suborno's own UI rather than in TSF.
  void ToggleImeFromUi();
  void SwitchLayoutFromUi(suborno::engine::LayoutId layout);
  void ReloadSettings(bool isInitialActivation = false);

  // Work performed inside a granted edit session: feed one ASCII
  // character, insert finished UTF-8 text directly, erase backwards,
  // abandon or commit the composition, or accept a numbered candidate.
  // Committing may chain into next-word predictions and may append the
  // separating space the key press implied.
  HRESULT DoEditSessionChar(TfEditCookie ec, ITfContext *pContext, char ch);
  HRESULT DoEditSessionDirectUtf8(TfEditCookie ec, ITfContext *pContext, const std::string &utf8);
  HRESULT DoEditSessionBackspace(TfEditCookie ec, ITfContext *pContext);
  HRESULT DoEditSessionCancel(TfEditCookie ec, ITfContext *pContext);
  HRESULT DoEditSessionCommit(TfEditCookie ec, ITfContext *pContext, bool showNextWordPredictions,
                              bool appendSpace = false);
  HRESULT DoEditSessionCandidateSelect(TfEditCookie ec, ITfContext *pContext, size_t idx,
                                       bool showNextWordPredictions, bool appendSpace = false);

  // Function provider: identity, description and the touch-keyboard
  // layout function this object itself implements.
  STDMETHODIMP GetType(_Out_ GUID *pguid) override;
  STDMETHODIMP GetDescription(_Out_ BSTR *pbstrDesc) override;
  STDMETHODIMP GetFunction(_In_ REFGUID rguid, _In_ REFIID riid,
                           _Outptr_ IUnknown **ppunk) override;
  STDMETHODIMP GetDisplayName(_Out_ BSTR *pbstrDisplayName) override;
  STDMETHODIMP GetLayout(_Out_ TKBLayoutType *ptkblayoutType,
                         _Out_ WORD *pwPreferredLayoutId) override;

private:
  // What a key-down means for the current composition state.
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

  // Key interpretation helpers. Classification also yields the ASCII
  // character or candidate index the action refers to, when it has one.
  KeyAction ClassifyKeyDown(ITfContext *pContext, WPARAM wParam, char &outAscii,
                            size_t &outCandIdx) const;
  bool IsKeyboardDisabled(ITfContext *pContext) const;
  bool IsComposing() const noexcept {
    return pComposition_ != nullptr;
  }
  wchar_t TranslateVirtualKey(UINT vk) const;
  bool IsToggleShortcut(WPARAM wParam) const;
  void ShowNextWordPredictions(TfEditCookie ec, ITfContext *pContext,
                               const std::string &committedWordUtf8);

  // Engine resources and settings synchronisation, including watching
  // the auto-correct dictionary for changes between activations.
  void InitEngineResources();
  void ReloadAutoCorrectDictionaryIfChanged();
  void SyncGlobalSettings();
  HRESULT SyncKeyboardOpenCloseCompartment();

  // Composition bookkeeping inside an edit session.
  HRESULT EnsureComposition(TfEditCookie ec, ITfContext *pContext);
  HRESULT SetCompositionText(TfEditCookie ec, ITfContext *pContext, const std::wstring &text);
  void EndComposition(TfEditCookie ec, ITfContext *pContext);
  void RequestSimpleCommit();

  // Sink and UI registration, paired so activation can unwind in reverse
  // order. Each Init reports whether its registration took effect.
  bool InitThreadMgrEventSink();
  void UninitThreadMgrEventSink();
  bool InitKeyEventSink();
  void UninitKeyEventSink();
  bool InitPreservedKeys();
  void UninitPreservedKeys();
  bool InitTextEditSink(ITfDocumentMgr *pDocMgr);
  bool InitActiveLanguageProfileNotifySink();
  void UninitActiveLanguageProfileNotifySink();
  bool InitThreadFocusSink();
  void UninitThreadFocusSink();
  bool InitFunctionProvider();
  void UninitFunctionProvider();
  bool InitLanguageBar();
  void UninitLanguageBar();
  bool InitDisplayAttributeGuidAtom();

  // Session identity handed over at activation.
  ITfThreadMgr *pThreadMgr_ = nullptr;
  TfClientId tfClientId_ = TF_CLIENTID_NULL;
  DWORD activateFlags_ = 0;

  // Borrowed-or-owned COM pointers for the live composition, its context,
  // the context under edit-sink watch, and the language-bar button.
  ITfComposition *pComposition_ = nullptr;
  ITfContext *pContext_ = nullptr;
  ITfContext *pTextEditSinkContext_ = nullptr;
  LangBarItemButton *pLangBarButton_ = nullptr;

  // Registration cookies and flags; the invalid sentinels mean "not
  // currently registered" and make teardown idempotent.
  DWORD threadMgrEventSinkCookie_ = TF_INVALID_COOKIE;
  DWORD textEditSinkCookie_ = TF_INVALID_COOKIE;
  DWORD activeLangProfileSinkCookie_ = TF_INVALID_COOKIE;
  DWORD threadFocusSinkCookie_ = TF_INVALID_COOKIE;
  TfGuidAtom displayAttrInputAtom_ = TF_INVALID_GUIDATOM;
  bool preservedKeyRegistered_ = false;
  bool showingNextWordPredictions_ = false;

  // The engine instance plus the fingerprint of the auto-correct
  // dictionary last loaded into it, so an unchanged file is not re-read.
  suborno::engine::ImeEngine engine_;
  std::wstring autoCorrectDictionaryPath_;
  ULONGLONG autoCorrectDictionaryWriteTime_ = 0;
  ULONGLONG autoCorrectDictionarySize_ = 0;
  bool autoCorrectDictionaryFingerprintValid_ = false;
  DWORD autoCorrectDictionaryRevision_ = 0;
  bool autoCorrectDictionaryRevisionValid_ = false;
  // The suggestion pack load (including WFST training) runs once per
  // instance, not on every ActivateEx cycle.
  bool suggestionLoadAttempted_ = false;

  // Starts at one: the creator owns the first reference.
  LONG refCount_ = 1;
};

} // namespace suborno::tsf
