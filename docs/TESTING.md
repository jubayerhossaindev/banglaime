# Testing & Verification

Suborno IME has three independent verification layers: portable C++23 engine
regressions, Windows x64 native build/TSF/installer tests, and interactive
desktop acceptance. A successful compile is not evidence that a real editor
received and committed Bengali text.

## TSF profile contract

- All five profiles register under Bangla (Bangladesh), LANGID `0x0845`.
- Their profile GUIDs map one-to-one to Borno Phonetic, Avro Phonetic, Khipro,
  National (Jatiyo), and Probhat.
- Each Bengali TSF profile uses the built-in English (US) keyboard HKL
  `00000409` as its substitute. This is not an English TSF profile alias.
- The seven support categories match the pinned BornoTSF reference set.
- The installer does not install a Bengali language pack or modify the user's
  preferred-language list. Windows must already expose Bangla (Bangladesh)
  input locale for the user to select the `0x0845` profile.
- No hidden `0x0409` compatibility aliases are registered.
- Noto Sans Bengali is a font asset, not a Windows language pack.

## Official Windows TSF behavior

The implementation and test harness must follow these Windows contracts:

1. `ITfInputProcessorProfileMgr::ActivateProfile` must receive the matching
   current input-language identity. A mismatched profile can be rejected;
   `TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE` defers activation rather than
   converting a Bengali profile into an English profile.
2. Use `ITfInputProcessorProfiles::GetActiveLanguageProfile` when asking
   which profile is active for a specific text-service CLSID. Do not use a
   generic keyboard-profile query as a substitute for a service-specific
   identity check.
3. A test that changes the target application's input language must post
   `WM_INPUTLANGCHANGEREQUEST` to the actual target window and verify the
   target GUI thread's resulting HKL. Changing a helper process's HKL does not
   prove the editor's input context changed.
4. The Language Bar item must be added during text-service activation and
   removed during deactivation. Its status, icon and text updates must notify
   the registered item sink.

References:
- [ITfInputProcessorProfileMgr::ActivateProfile](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfinputprocessorprofilemgr-activateprofile)
- [ITfInputProcessorProfiles::GetActiveLanguageProfile](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfinputprocessorprofiles-getactivelanguageprofile)
- [ITfInputProcessorProfileMgr::GetActiveProfile](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfinputprocessorprofilemgr-getactiveprofile)
- [WM_INPUTLANGCHANGEREQUEST](https://learn.microsoft.com/en-us/windows/win32/winmsg/wm-inputlangchangerequest)
- [Text Services Framework Language Bar](https://learn.microsoft.com/en-us/windows/win32/tsf/language-bar)
- [ITfLangBarItemMgr](https://learn.microsoft.com/en-us/windows/win32/api/ctfutb/nn-ctfutb-itflangbaritemmgr)

## Required E2E evidence

The Windows E2E harness must gather all of the following for each applicable
profile/application pair:

- Correct input language identity (`0x0845`) on the target editor thread.
- Exact active Suborno profile GUID verified by the session selector before it
  exits, plus the target thread's resulting keyboard layout where applicable.
- Actual physical-keyboard input, not synthetic engine output.
- Exact Unicode readback from the editor/document/terminal after composition
  commits.
- Correct active-layout behavior after physical Top Bar or Language Bar
  selection.
- For upgrade/uninstall tests: locked-DLL refusal with no side effects, retry
  after releasing the holder, immediate file/COM cleanup, reinstall and a
  second successful uninstall.

Process-local `ActivateEx` traces are diagnostic evidence, not a universal
acceptance gate. The window PID may not own the actual editor/text-store process
(for example, browser and Electron renderers use multiple processes), and TSF
enablement in Rich Edit is controlled by the hosting application. A selector
helper's success alone is never enough: the same E2E case must still pass real
physical-keyboard input and exact Unicode readback.

## Current PR #10 evidence

PR [#10 — BornoTSF 1:1 profile and Language Bar port](https://github.com/jubayerhossaindev/banglaime/pull/10)
is intentionally kept as a Draft until its exact head passes the full Windows
workflow.

Earlier PR-head failures exposed test-harness defects:

- A fresh helper process's generic keyboard-profile query could observe its own
  keyboard-layout context; helper-side state must not be mistaken for real app
  input. The current helper uses service-specific active-profile verification,
  exits promptly, and does not remain alive as a competing TSF client/key-event
  sink.
- Requiring `ActivateEx` and `OnActivated` trace lines under the window PID
  stopped desktop E2E before it sent a single key. That is not a reliable
  cross-app contract: a browser/Electron window can belong to a different
  process from its renderer, and Rich Edit's `SES_USECTF` mode is off by
  default unless its host enables it. The trace is retained as diagnostic
  evidence only; the acceptance gate is actual input plus exact Unicode
  readback. WordPad's Rich Edit class, `EM_GETEDITSTYLE`, and `SES_USECTF`
  state are logged without changing the host application's style.
- WordPad's input-language request was sent to its top-level frame after the
  Rich Edit child had focus. The test now posts the request to the focused
  Rich Edit window, restores focus after the short-lived selector exits, and
  checks that thread's resulting HKL.

Additional PR changes add the full profile GUID to TSF diagnostic records,
service-specific profile selection verification, a diagnostic artifact for
the physical Top Bar test, and required-result checks aligned with the actual
Top Bar output. These changes are **source changes awaiting exact-head runtime
proof**; they are not PASS claims.

## Release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine suite | CMake build, CTest, direct `g++ -std=c++23 -Werror` suite | Pending exact PR head |
| Windows x64 strict build | MSVC C++23 /W4 /WX for engine, TSF, host and smoke tool | Pending exact PR head |
| Windows CTest and COM exports | Native tests and required DLL exports | Pending exact PR head |
| TSF profile registration | Five exact GUIDs under `0x0845`, no `0x0409` aliases | Pending exact PR head |
| Service-specific active-profile query | Exact active Suborno CLSID/GUID via `GetActiveLanguageProfile` | Pending exact PR head |
| Language Bar | Add/remove, visibility, click, submenu actions, icon/text and compartment updates | Source implemented; interactive proof pending |
| Five-layout typing | Real keyboard input and Unicode readback for all five layouts | Pending exact PR head |
| Desktop applications | WordPad, Notepad, Chrome, Edge, VS Code and Windows Terminal | Pending exact PR head |
| Physical Top Bar | Mouse click → selected layout → physical keypress → Unicode readback | Pending exact PR head |
| Upgrade/uninstall lifecycle | Locked-DLL refusal, retry, complete cleanup, immediate reinstall and second uninstall | Pending exact PR head |
| Windows 10 and Windows 11 acceptance | Separate OS-version runtime tests | Pending |
| Mixed DPI and accessibility | Multi-monitor placement, UI Automation, keyboard-only and touch-keyboard checks | Pending |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

A green build job alone does not satisfy the typing, Language Bar, or release
gates. Do not mark this project 100% BornoTSF-parity or production-ready until
the full exact-head E2E and remaining OS-version/accessibility acceptance pass.
