# Per-App Typing Root Cause — বিস্তারিত নোট

তারিখ: ২০২৬-১২-২২ (Asia/Dhaka) · PR #57 (`fix/per-app-foreground-activation`)

## লক্ষণ (ব্যবহারকারীর আসল PC, video প্রমাণ)

- Explorer rename-এ বাংলা হয়, candidate আসে।
- Notepad `.txt`, WordPad, Chrome-এ Roman থাকে।
- Taskbar-এ ENG indicator দেখায়।
- Top Bar-এ Avro বাছাই করা আছে।

## কারণ ১: Per-app input method mode

- ব্যবহারকারীর PC-তে "প্রতি app-এর জন্য আলাদা input method" চালু।
- CI runner-এ এটা বন্ধ ছিল, তাই CI pass হলেও PC-তে fail — CI ফাঁক।
- Explorer thread-এ Suborno আগে থেকেই active ছিল, তাই rename কাজ করত।
- নতুন Notepad/WordPad/Chrome thread US keyboard দিয়ে শুরু হতো।
- Microsoft Learn: `SPI_SETTHREADLOCALINPUTSETTINGS` TRUE হলে Local (per-thread) scope — https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-systemparametersinfow

## কারণ ২: `hkl` NULL

- Microsoft Learn অনুযায়ী text service-এর `TF_INPUTPROCESSORPROFILE::hkl` সবসময় NULL — https://learn.microsoft.com/en-us/windows/win32/api/msctf/ns-msctf-tf_inputprocessorprofile
- Code `hkl` পড়ে NULL পেয়ে activation request (`WM_INPUTLANGCHANGEREQUEST`) না পাঠিয়েই ফিরে যেত।
- তাই অন্য app thread-এ Suborno কখনো activate হতো না।

## কারণ ৩: `hklSubstitute` ভুল পথ

- পরে `hklSubstitute` post করা হয়েছিল; সেটা plain US layout, Suborno TIP নয়।
- CI per-app test-এ Roman `bangla` এসে আসল bug reproduce হয় (expected `বাংলা`)।

## Indicator কেন দেখাত

- একাধিক input method থাকলে Windows ENG indicator দেখায়।
- Hidden setting (`ShowStatus=3`) ঠিকমতো re-assert হচ্ছিল না।

## Fix (PR #57)

- `InstallLayoutOrTip` + `ILOT_DEFPROFILE (0x00000002)` দিয়ে Suborno default TIP — https://learn.microsoft.com/en-us/windows/win32/tsf/installlayoutortip
- Format `0x0409:{CLSID}{ProfileGUID}`; IME guidance: https://learn.microsoft.com/en-us/windows/apps/develop/input/input-method-editor-requirements — format ঠিক হলেই identity প্রমাণিত নয়: registered LANGID `0x0409`, CLSID ও ProfileGUID code-এর constant থেকেই বসে এবং CI registration assert দিয়ে যাচাই হয়।
- `input.dll` System32 full path থেকে load; already-default হলে rewrite নয় (`EnumEnabledLayoutOrTip` যাচাই)।
- App startup-এ default TIP যাচাই (installer অন্য account-এ চললেও ঠিক হয়)।
- Suborno default করার আগে আগের default item (`HKCU\Software\Suborno\PreviousDefaultInputMethod`) ও সম্পূর্ণ enabled input configuration (`PreviousInputConfiguration`, REG_MULTI_SZ) একবার capture; capture সম্ভব না হলে বা `LOT_DEFAULT` ambiguous হলে rewrite abort। Rewrite-এর পর প্রতিটি আগের item আছে কিনা যাচাই, হারালে re-install করে আবার Suborno default নিশ্চিত করা হয়। Uninstall-এ captured সব item re-install করে captured default restore; capture না থাকলে/সেই item আর enable করা না গেলে US layout `0x0409:0x00000409` শুধু documented exceptional recovery, প্রকৃত restore নয় (`--restore-default-input`)।
- Indicator hidden প্রতিবার re-assert (`ShowStatus=3` + legacy language bar), তবে এতে taskbar ENG অদৃশ্য থাকার official নিশ্চয়তা নেই — নিচে সীমাবদ্ধতা দেখো।

## Hybrid architecture (প্রয়োগ করা)

1. **Default:** `InstallLayoutOrTip` + `ILOT_DEFPROFILE` দিয়ে Suborno default item — পরে খোলা per-app thread Suborno দিয়ে শুরু হবে; তার আগে আগের default capture।
2. **Session activation:** `ITfInputProcessorProfileMgr::ActivateProfile` with `TF_IPPMF_FORSESSION | TF_IPPMF_ENABLEPROFILE`। `TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE` শুধু current input LANGID profile LANGID (`0x0409`)-এর সঙ্গে না মিললে যোগ হয় (দুই LANGID logসহ) — Microsoft অনুযায়ী সেক্ষেত্রে এটি deferred activation, তখনই active হওয়ার প্রমাণ নয়; `GetActiveProfile` যাচাইই সিদ্ধান্ত।
3. **Verify:** সংশ্লিষ্ট thread context-এ `GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD)` read-back: `S_OK` (S_FALSE কখনো PASS নয়), profile type, LANGID `0x0409`, CLSID, single ProfileGUID ও `TF_IPP_FLAG_ACTIVE`। অন্য process থেকে query করে Notepad-এর thread প্রমাণ হয় না — target app-এর exact typing readback-ই সেই প্রমাণ। Mismatch হলে একবার retry, তবু না মিললে failure report; শুধু `ActivateProfile` HRESULT success-কে প্রমাণ ধরা হয় না। Default বসানো ব্যর্থ হলেও hybrid incomplete হিসেবে failure, success দাবি নয়।

## প্রমাণের পথ

- CI-তে per-app mode চালু করে fresh Notepad `.txt` / WordPad / Chrome-এ পূর্ণ বাক্য "আমার সোনার বাংলা আমি তোমায় ভালোবাসি" টাইপ, exact readback।
- প্রতি screen screenshot + FFmpeg MP4 video evidence artifact।
- নিয়ম: প্রমাণ ছাড়া দাবি নয়; CI সবুজ মানেই product acceptance নয় — আসল PC typing test-ই শেষ প্রমাণ।

## গভীর বিশ্লেষণ (Deep Dive)

### Windows input model — কেন per-thread scope গুরুত্বপূর্ণ

- Windows-এ প্রতিটি thread-এর নিজস্ব input locale / TIP activation থাকে।
- Global mode-এ একবার profile activate করলে সব thread সেটা পায়; per-app (Local) mode-এ প্রতিটি নতুন thread default input method দিয়ে শুরু হয়।
- Top Bar থেকে layout বাছাই শুধু foreground thread-কে প্রভাবিত করে; পরে খোলা app নতুন thread, তাই সেখানে পুরনো US keyboard-ই থাকে।
- Explorer rename কাজ করত কারণ Suborno app startup-এর সময় Explorer foreground ছিল এবং সেই thread-এ profile activate হয়েছিল।

### TSF activation-এর সঠিক পথ

- সঠিক interface হলো `ITfInputProcessorProfileMgr::ActivateProfile` (`ITfInputProcessorProfiles`-এ আছে `ActivateLanguageProfile`)। Microsoft-এর flag: `TF_IPPMF_FORPROCESS` = process-এর সব thread, `TF_IPPMF_FORSESSION` = current desktop-এর সব thread, `TF_IPPMF_ENABLEPROFILE` = user-এর জন্য profile enable। অর্থাৎ এটি calling-thread-only API নয়। তবু বাস্তব per-app ব্যর্থতায় দেখা গেছে session activation একা পরে-খোলা app thread-কে Suborno দিয়ে শুরু করায়নি; তাই default item-ও বসাতে হয়। Process/session scope ও security/desktop boundary-র বাস্তব আচরণ execution test দিয়েই প্রমাণ করতে হবে।
- `WM_INPUTLANGCHANGEREQUEST` শুধু HKL (keyboard layout) বদলায়; text service (TIP)-এর কোনো HKL নেই (`hkl` NULL), তাই এই message দিয়ে TIP activate হয় না।
- `hklSubstitute` হলো TIP-এর বদলে ব্যবহৃত plain layout (এখানে US) — ওটা post করলে US keyboard select হয়, Suborno নয়।
- সঠিক পথ: TIP-কে user-enabled তালিকায় যোগ করে default করা (`InstallLayoutOrTip` + `ILOT_DEFPROFILE`), যাতে নতুন thread Suborno দিয়েই শুরু হয়। Microsoft IME guidance এটাই বলে।
- Bangla/English internal mode থাকায় default TIP হলেও English mode-এ Roman-ই থাকবে — ব্যবহারকারীর English typing ভাঙবে না।

### ঝুঁকি ও সতর্কতা

- `InstallLayoutOrTip` user-এর পুরো input-method configuration rewrite করে; প্রতি foreground change-এ ডাকলে অন্য process-এর সদ্য করা বদল হারাতে পারে (race)। তাই আগে `EnumEnabledLayoutOrTip` দিয়ে যাচাই — already default+enabled হলে কিছুই rewrite নয়। সতর্কতা: IME language-এর ক্ষেত্রে একটিমাত্র IME enabled থাকলেও এই API একাধিক IME ফেরত দিতে পারে, তাই count/presence দেখে individual IME enablement অনুমান করা হয় না; default শনাক্ত হয় `LAYOUTORTIPPROFILE.dwFlags`-এর `LOT_DEFAULT` দিয়ে (Mozc-ও তাই করে), enablement আলাদা `IsEnabledLanguageProfile` দিয়ে, active state `GetActiveProfile` দিয়ে। একাধিক non-Suborno `LOT_DEFAULT` দেখলে ambiguous ধরে rewrite abort করা হয়। সম্পূর্ণ configuration capture ছাড়া `InstallLayoutOrTip`-এ শুধু Suborno পাঠানো হয় না; rewrite-এর পর আগের প্রতিটি item যাচাই/re-install হয়।
- `SetDefaultLayoutOrTip` Microsoft Learn-এ documented API — নির্দিষ্ট layout/text service-কে current user-এর default input item করে। `SetDefaultLayoutOrTipUserReg`-ও documented, flag `SDLOT_NOAPPLYTOCURRENTSESSION (0x00000001)` ও `SDLOT_APPLYTOCURRENTTHREAD (0x00000002)`। তবু প্রধান পথ `InstallLayoutOrTip` + `ILOT_DEFPROFILE`-ই রাখা হয়েছে, কারণ IME guidance user-enabled তালিকায় যোগ করতে এটাই বলে; দুই API-র behavior/side effect/target-user scope execution test-এ তুলনা বাকি।
- `ILOT_CLEANINSTALL` কখনো নয় — সব layout/TIP disable করে দেয়।
- Per-user setting: installer elevated অন্য account-এ চললে আসল user-এর তালিকায় যোগ হবে না; তাই app startup-এও যাচাই/বসানো হয়।
- Uninstall restore: Suborno default হওয়ার আগে আগের default item একবার capture হয়; uninstall-এ সেটাই default ফেরত যায় এবং অন্য enabled layout/TIP অক্ষত থাকে। Capture না থাকলে, enumeration ambiguous হলে, বা আগের item আর enable করা না গেলে US layout fallback — সেটা প্রকৃত restore নয়, স্পষ্ট সীমাবদ্ধতা। Installer/uninstaller elevated অন্য account-এ চললে HKCU capture/restore সেই account-এর হবে; app startup capture আসল user-এর জন্য।
- `InstallLayoutOrTip` FALSE মানে unspecified error — log রাখা হয়।

### Indicator গভীরভাবে

- একাধিক input method enabled থাকলে Windows taskbar-এ ENG indicator দেখায়।
- Legacy desktop language bar চালু + `ShowStatus=3` (Hidden) + `ITfLangBarMgr::ShowFloating(TF_SFT_HIDDEN)` re-assert করা হয়। কিন্তু `TF_SFT_HIDDEN` floating language bar লুকায়, Windows 10/11 taskbar Input Indicator-এর সমতুল্য নয়; `SPI_SETSYSTEMLANGUAGEBAR` legacy language bar চালু/বন্ধ করে এবং Windows 8 থেকে legacy bar ও Input Switcher আলাদা, এই API-র Input Switcher-এ প্রভাব নেই বলে Microsoft জানায়। `ShowStatus=3` re-assert মানেই ENG অবশ্যই অদৃশ্য থাকবে এমন official নিশ্চয়তা নেই; নির্দিষ্ট Windows build-এ observed result থাকলে তা আলাদা evidence হিসেবে রাখতে হবে, general claim নয়।
- `SPI_GET/SETSYSTEMLANGUAGEBAR` legacy bar চালু/বন্ধ করে।
- Registry assert `ShowStatus=3`, legacy language-bar state, আর আসল taskbar Input Indicator — তিনটি পৃথক বিষয়, পৃথকভাবে যাচাই করতে হবে। CI-তে registry assert + taskbar crop screenshot দুটোই evidence; কোনোটাই একা প্রমাণ নয়, আসল PC screenshot-ই শেষ যাচাই।

### CI ফাঁক কেন হয়েছিল, এখন কীভাবে বন্ধ

- আগে CI runner-এ per-app mode বন্ধ ছিল; test শুধু global mode প্রমাণ করত।
- এখন CI-তে `SPI_SETTHREADLOCALINPUTSETTINGS` দিয়ে per-app mode চালু করে read-back যাচাই; চালু না হলে BLOCKED নয়, সরাসরি FAIL।
- Fresh Notepad `.txt`: layout আবার না বেছে পূর্ণ বাক্য, Ctrl+S, exact text + byte-exact UTF-8 readback।
- Fresh Chrome input + textarea: শব্দ + পূর্ণ বাক্য, exact DOM readback।
- Fresh WordPad (windows-2022): পূর্ণ বাক্য, save, exact RTF readback; WordPad না থাকলে BLOCKED, PASS নয়।
- প্রতি ধাপে desktop + taskbar screenshot এবং FFmpeg MP4 video artifact।
- Window খোঁজায় `MainWindowHandle` যথেষ্ট নয় (handle/title খালি থাকতে পারে); `EnumWindows` দিয়ে আসল visible top-level window খোঁজা হয়, stuck instance বন্ধ করে সর্বোচ্চ ৩ বার relaunch।
- File readback-এ `FileShare.ReadWrite -bor Delete` + retry, যাতে Notepad/antivirus lock-এ মিথ্যা fail না হয়; assertion একটাও দুর্বল নয়।

### সময়রেখা (২০২৬-১২-২২, Asia/Dhaka)

- দুপুর: আগের সব PR merge, main CI ১৮/১৮ সবুজ — কিন্তু আসল PC-তে typing fail (video প্রমাণ)।
- বিকেল: root cause প্রমাণ (`hkl` NULL, Microsoft docs), PR #57 তৈরি।
- CI per-app test-এ Roman `bangla` reproduce — আসল bug ধরা পড়ল।
- Fix: default TIP (`InstallLayoutOrTip` + `ILOT_DEFPROFILE`), indicator re-assert, uninstall restore।
- Human-flow CI test + screenshot/video evidence যোগ; recorder FFmpeg MP4।
- বাকি: CI পুরো সবুজ প্রমাণ, তারপর আসল PC typing test, তারপর merge/release (আলাদা অনুমতি)।

### শিক্ষা

- CI সবুজ মানেই product acceptance নয়।
- Runner-এর default setting আর আসল user PC-র setting আলাদা হতে পারে — user-এর মতো setting-এ test করতে হবে।
- প্রমাণ ছাড়া "কাজ করবে / indicator দেখাবে না" জাতীয় দাবি নয়।

### Final directive বাস্তবায়ন (One TIP + Five Layouts + Native Focus Synchronization)

- দুই স্তর আলাদা: Windows ঠিক করে কোন TIP thread-এ active (এক CLSID, এক ProfileGUID, LANGID `0x0409`); Suborno ঠিক করে ভেতরের পাঁচ layout-এর কোনটি (HKCU `CurrentLayout`)। Layout বদলে profile identity বদলায় না।
- Per-user enablement: `IsEnabledLanguageProfile` যাচাই, দরকার হলে `EnableLanguageProfile` — machine registration, enablement, default তিনটি আলাদা অবস্থা।
- Default TIP: `InstallLayoutOrTip` + `ILOT_DEFPROFILE` / `SetDefaultLayoutOrTip`, কিন্তু state-aware — Suborno ইতিমধ্যে default হলে rewrite নয় (পুরো user input configuration পুনর্লেখার ঝুঁকি এড়াতে, Keyman সতর্কতা); সম্পূর্ণ আগের configuration + default capture, rewrite-পরবর্তী preservation যাচাই, uninstall-এ restore। Per-user repair actual interactive user-এর HKCU-তে চলে (app startup), elevated installer-এর HKCU target user-এর ধরা হয় না।
- LANGID `0x0409` justification: profile English (US) identity-তে registered যাতে Bengali language pack/language-list entry লাগে না; পাঁচ layout internal state। Current input language `0x0409` না হলে `DONTCARECURRENTINPUTLANGUAGE` deferred activation তৈরি করতে পারে — সেটি immediate activation হিসেবে গণ্য নয়, CI-তে একই constant assert করলেই language association প্রমাণিত নয়।
- `TF_IPPMF_FORSESSION` নিয়মিত নয়: শুধু `GetActiveProfile` diagnosis-এ Suborno active না থাকলে controlled session repair। App switch/layout switch-এ profile cycle বা FORSESSION চালানো হয় না।
- Diagnostic: `DiagnoseActiveKeyboardProfile()` — SubornoActive / OtherProfileActive / NoActiveProfile / QueryFailed, অন্য profile হলে type/LANGID/CLSID/ProfileGUID/flags log। Case A (অন্য profile) = TIP selection সমস্যা; Case B (Suborno active তবু Roman) = key-event/composition সমস্যা, default repair-এ সারবে না।
- Focus synchronization: `ITfKeyEventSink::OnSetFocus(TRUE)`, `ITfThreadMgrEventSink::OnSetFocus(ITfDocumentMgr*, ITfDocumentMgr*)`, `ITfThreadFocusSink::OnSetThreadFocus()` — প্রতিটিতে `ReloadSettings` দিয়ে সর্বশেষ internal layout/mode load; advise/unadvise lifecycle যাচাইসহ।
- Registry notification: প্রতি TSF instance-এ `RegNotifyChangeKeyValue(HKCU\Software\Suborno)` watcher thread; thread শুধু message-only window-তে `PostMessage` করে, `ReloadSettings` চলে owning TSF thread-এ — watcher COM/engine ছোঁয় না। Top Bar বদল HKCU + broadcast notify দিয়েই পৌঁছায়।
- নিষিদ্ধ পথ অপরিবর্তিত: `WM_INPUTLANGCHANGEREQUEST` দিয়ে TIP activate নয়, `hklSubstitute` identity নয়, `hkl == NULL`-এ return নয়, hook/injection নয়।
- Indicator: legacy language bar লুকানো আর modern taskbar Input Indicator আলাদা; official নিশ্চয়তা নেই, আসল PC screenshot-ই প্রমাণ।
- Acceptance: per-app TRUE readback, fresh Notepad/WordPad/Chrome/Explorer-এ exact বাংলা, English mode-এ Roman, পাঁচ layout-এ একই CLSID/ProfileGUID, restart persistence, uninstall restore — CI সবুজের পর আসল PC test-ই শেষ প্রমাণ।


## Status (আলাদা করে)

- PR #57 implementation: complete (এই নথির সংশোধনসহ)।
- CI: pending — নতুন head-এর ফলই প্রমাণ।
- Real-PC acceptance: pending — per-app mode চালু রেখে আসল PC typing + indicator screenshot ছাড়া নয়।

## FINAL TECHNICAL SAFETY AND ACCEPTANCE RULES

1. A successful InstallLayoutOrTip call does not independently prove that the correct input profile is active in every application thread.
2. Never pass a partial layout/profile list to InstallLayoutOrTip when doing so could replace the user's existing input-method configuration. Preserve and merge the complete required configuration.
3. Capture the complete pre-install input configuration, not only the previous default item, whenever the installation operation can rewrite that configuration.
4. Distinguish registered, installed, enabled, loaded, default and active TIP states. Never treat these states as interchangeable.
5. Treat TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE as deferred activation behavior when the requested LANGID does not match the current input language. It is not proof of immediate activation.
6. Run GetActiveProfile in the relevant target application's TSF thread context. Check S_OK, TF_IPP_FLAG_ACTIVE, profile type, LANGID, CLSID and ProfileGUID.
7. Use LOT_DEFAULT to identify the default item from EnumEnabledLayoutOrTip results. Do not infer individual IME enablement from enumeration count or presence alone.
8. Verify why Suborno uses LANGID 0x0409 and document the language-association decision.
9. Verify all focus callbacks using their correct TSF interfaces and advise/unadvise lifecycle.
10. A session-wide activation must never be treated as target-application-only activation. Test its effects on every existing thread and on per-app input settings.
11. Never silently replace an unknown previous user default with US layout during uninstall. Report incomplete restoration honestly.
12. Treat ShowStatus=3 and modern taskbar indicator visibility as separate, version-specific behaviors. Do not claim official guarantees without actual evidence.
13. CI must preserve and restore the runner's original per-app input setting.
14. Final acceptance requires successful real Windows PC typing with per-app input settings enabled.
15. No undocumented behavior, registry assumption, successful HRESULT or screenshot alone may be presented as proof of complete product functionality.
