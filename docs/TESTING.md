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
   current input-language identity. A Bengali `0x0845` profile is not an
   English profile; `TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE` defers activation
   until its input language becomes current.
2. `TF_IPPMF_FORSESSION` applies the selected profile to threads in the
   current desktop session. Run the activator and target apps in the same
   interactive session and integrity context, with `ctfmon.exe` running in
   that session.
3. After `ActivateProfile(TF_IPPMF_FORSESSION | TF_IPPMF_ENABLEPROFILE)`,
   keep the STA activator alive and pump its message queue while Windows
   propagates the active profile. Do not treat the HRESULT alone as proof.
4. Verify from a fresh observer process using
   `ITfInputProcessorProfileMgr::GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD)`.
   Check the exact Suborno CLSID, LANGID `0x0845`, profile GUID,
   `TF_IPP_FLAG_ACTIVE`, and `TF_IPP_FLAG_ENABLED`. The observer must run in
   the same desktop session as the activator and target app.
5. Launch the target app after the profile is active where possible. Do not
   send another `WM_INPUTLANGCHANGEREQUEST` after activation: that can switch
   the target thread back to the native Bangla keyboard and undo the US
   substitute.
6. For direct editor HWNDs such as Notepad and WordPad, verify that the editor
   GUI thread adopts the registered built-in US substitute HKL. For browser,
   Electron, and terminal hosts, a top-level window PID may not own the actual
   renderer/text-store thread; use same-session diagnostics and mandatory
   physical-keyboard typing plus exact Unicode readback.
7. The Language Bar item must be added during text-service activation and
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

- `ctfmon.exe`, the STA activator and target app are in the same interactive
  desktop session.
- The activator uses `FORSESSION | ENABLEPROFILE`, pumps messages, and
  remains alive during target-app launch and typing.
- A fresh same-session observer verifies exact CLSID, LANGID `0x0845`,
  profile GUID, ACTIVE and ENABLED flags through
  `GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD)`.
- Notepad/WordPad editor threads adopt the registered built-in US substitute
  HKL without a post-activation input-language reset.
- Actual physical-keyboard input, not synthetic engine output.
- Exact Unicode readback from the editor/document/terminal after composition
  commits.
- Correct active-layout behavior after physical Top Bar or Language Bar
  selection.
- For upgrade/uninstall tests: locked-DLL refusal with no side effects, retry
  after releasing the holder, immediate file/COM cleanup, reinstall and a
  second successful uninstall.

Process-local `ActivateEx` traces are diagnostic, not a universal acceptance
gate. A browser/Electron window PID may not own the renderer/text-store thread.
The same E2E case must still pass real physical-keyboard input and exact
Unicode readback.

## Current PR #10 evidence

PR [#10 — BornoTSF 1:1 profile and Language Bar port](https://github.com/jubayerhossaindev/banglaime/pull/10)
is intentionally kept as a Draft until its exact head passes the full Windows
workflow.

Earlier PR-head failures exposed test-harness defects:

- A separate helper could return success and emit `ActivateEx` /
  `OnActivated` only in its own PID while WordPad still typed literal ASCII.
  On Run #550, WordPad's `SES_USECTF` was enabled and its thread adopted the
  US substitute HKL, but the target editor did not receive Suborno input.
- A Win+Space experiment toggled keyboard HKLs; it did not prove that the
  Suborno text-service profile became active. This workaround has been
  removed.
- The current source uses the session-level TSF contract: activate from an
  STA helper in the same interactive session, keep its message pump alive,
  verify exact profile state from a fresh
  `GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD)` observer, and launch the target
  app afterward. The target thread is not forcibly reset after activation.
- WordPad's Rich Edit class, `EM_GETEDITSTYLE`, and `SES_USECTF` state are
  logged without changing host-app styles. Its editor-thread HKL and exact
  saved Unicode contents are both checked.

These source changes remain **awaiting exact-head runtime proof**; they are
not PASS claims.


## Release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine suite | CMake build, CTest, direct `g++ -std=c++23 -Werror` suite | Pending exact PR head |
| Windows x64 strict build | MSVC C++23 /W4 /WX for engine, TSF, host and smoke tool | Pending exact PR head |
| Windows CTest and COM exports | Native tests and required DLL exports | Pending exact PR head |
| TSF profile registration | Five exact GUIDs under `0x0845`, no `0x0409` aliases | Pending exact PR head |
| Fresh active-profile observer | Exact CLSID/LANGID/GUID plus ACTIVE/ENABLED via `GetActiveProfile` | Pending exact PR head |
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
