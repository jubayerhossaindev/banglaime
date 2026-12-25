# Per-App Typing Root Cause — বিস্তারিত নোট

> **Resolution (2026-12-23, real-PC proof):** the profile LANGID was the gate. Under 0x0409, CUAS Notepad never dispatched keys to the sink (manual TestKeyDown pfEaten=0, no callback, even after EnableSystemKeystrokeFeed); changing only the langid to 0x0845 typed Bangla in Notepad with callback=true. The 0x0409 contract below is superseded; the profile now registers under Bangla (Bangladesh) 0x0845, stale 0x0409 registrations are cleaned on upgrade/uninstall, and explicit Top Bar layout selection session-activates the profile. Historical analysis below is kept as evidence.

তারিখ: ২০২৬-১২-২২ (Asia/Dhaka) · PR #57 (`fix/per-app-foreground-activation`)

## লক্ষণ (ব্যবহারকারীর আসল PC, video প্রমাণ)

- Explorer rename-এ বাংলা হয়, candidate আসে।
- Notepad `.txt`, WordPad, Chrome-এ Roman থাকে।
- Taskbar-এ ENG indicator দেখায়।
- Top Bar-এ Avro বাছাই করা আছে।

## কারণ ১: Per-thread (Local) input method mode — UI-তে per-app

- ব্যবহারকারীর PC-তে "প্রতি app-এর জন্য আলাদা input method" (technical: Local/per-thread scope) চালু। নতুন thread-এর default runtime assertion দিয়ে প্রমাণ করতে হবে।
- CI runner-এ এটা বন্ধ ছিল, তাই CI pass হলেও PC-তে fail — CI ফাঁক।
- Hypothesis (target-thread evidence ছাড়া প্রমাণিত নয়): Explorer thread-এ Suborno আগে থেকেই active ছিল, তাই rename কাজ করত; নতুন Notepad/WordPad/Chrome thread US keyboard দিয়ে শুরু হতো। Video-তে বাংলা/Roman output দেখা যায়, কিন্তু শুধু video থেকে active TSF profile-এর identity নিশ্চিত হয় না — নিচের evidence table দরকার।
- Microsoft Learn: `SPI_SETTHREADLOCALINPUTSETTINGS` TRUE হলে Local (per-thread) scope — <https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-systemparametersinfow>

## কারণ ২: TIP-কে ভুলভাবে HKL হিসেবে পরিচালনা করা

- Microsoft Learn অনুযায়ী text service-এর `TF_INPUTPROCESSORPROFILE::hkl` NULL — <https://learn.microsoft.com/en-us/windows/win32/api/msctf/ns-msctf-tf_inputprocessorprofile> । এই NULL নিজে কোনো error নয়, প্রত্যাশিত।
- ভুল ছিল: code `hkl` পড়ে NULL পেয়ে সঠিক TSF activation path-এ না গিয়ে function থেকে return করত (activation request `WM_INPUTLANGCHANGEREQUEST` পাঠানো হতো না, আর সেই message দিয়ে TIP activate-ও হয় না)।
- তাই অন্য app thread-এ Suborno কখনো activate হতো না।

## কারণ ৩: `hklSubstitute` ভুল পথ

- পরে `hklSubstitute` post করা হয়েছিল; সেটা আলাদা substitute keyboard-layout handle, Suborno TIP-এর CLSID/ProfileGUID নয়। এই ক্ষেত্রে runtime-এ সেটা US layout ছিল বলে CI-তে Roman এসেছে — তবে সব TIP-এর substitute US হয় না, প্রকৃত runtime value/resolved KLID যাচাই ছাড়া ধরে নেওয়া যাবে না।
- CI per-app test-এ Roman `bangla` এসে আসল bug reproduce হয় (expected `বাংলা`)।

## Indicator কেন দেখাত

- Taskbar Input Indicator-এর প্রদর্শন Windows-এর current input configuration ও Shell settings-এর ওপর নির্ভরশীল; একাধিক enabled input method থাকলেই সব Windows version-এ ENG দেখা যাবে এমন নিশ্চয়তা নেই। `SPI_SETSYSTEMLANGUAGEBAR` modern Input Switcher নিয়ন্ত্রণ করে না।
- Hidden setting (`ShowStatus=3`) re-assert হচ্ছিল না — তবে সেটি legacy language bar-এর বিষয়, modern indicator-এর গ্যারান্টি নয়।

## Superseding contract (2026-12-24): one select, every app

CI evidence superseded the older no-foreground-session-activation
policy below: default item + pre-launch `TF_IPPMF_FORSESSION` did not
make a fresh Notepad thread inherit Suborno, while hidden session
activation while the target app was already foreground loaded the DLL
in that app thread and exact Bangla readback passed. Product contract
now: user selects a Bangla layout once in the Top Bar; while Bangla
mode is on, the Suborno.exe foreground watcher
(`EVENT_SYSTEM_FOREGROUND`, `WINEVENT_OUTOFCONTEXT |
WINEVENT_SKIPOWNPROCESS`, no keyboard hook/injection) performs hidden
session activation for each newly foreground app. English/mode-off
performs no activation. Older sections below that forbid foreground
session activation are historical and superseded by this contract.

## Fix (PR #57)

- Installation ও default selection আলাদা (Mozc-inspired sequence; Mozc নিজে single-profile string দুই API-তেই দিয়ে তারপর `FORPROCESS | FORSESSION` activation করে, Suborno-র complete captured classic LANGID/KLID/TIP list নিজস্ব adaptation, আলাদা preservation/regression testing লাগে): `InstallLayoutOrTip(classicList, 0)` দিয়ে complete captured classic LANGID/KLID/TIP configuration install, তারপর `SetDefaultLayoutOrTip(exactSubornoProfile, 0)` দিয়ে default নির্বাচন। একাধিক profile-সহ list-এ `ILOT_DEFPROFILE` দিলে কোন item default হবে Microsoft document করে না, তাই ordering assumption ব্যবহার হয় না — <https://learn.microsoft.com/en-us/windows/win32/tsf/installlayoutortip>
- Format `0x0409:{CLSID}{ProfileGUID}`; IME guidance: <https://learn.microsoft.com/en-us/windows/apps/develop/input/input-method-editor-requirements> — format ঠিক হলেই identity প্রমাণিত নয়: registered LANGID `0x0409`, CLSID ও ProfileGUID code-এর constant থেকেই বসে এবং CI registration assert দিয়ে যাচাই হয়।
- `input.dll` System32 full path থেকে load; already-default হলে rewrite নয় (`EnumEnabledLayoutOrTip` যাচাই)।
- App startup-এ default TIP যাচাই (installer অন্য account-এ চললেও ঠিক হয়)।
- Suborno default করার আগে আগের default item (`HKCU\Software\Suborno\PreviousDefaultInputMethod`) ও classic LANGID/KLID/TIP enumerated configuration (`PreviousInputConfiguration`, REG_MULTI_SZ — শুধু backup serialization format; `InstallLayoutOrTip`-এর documented input semicolon-separated item list, backup থেকে সেই format তৈরি করে পাঠানো হয়) একবার capture; capture সম্ভব না হলে বা `LOT_DEFAULT` ambiguous হলে rewrite abort। Enumeration-এর প্রতিটি TIP আলাদা `IsEnabledLanguageProfile` (CLSID/LANGID/ProfileGUID) দিয়ে যাচাই হয়, keyboard layout আলাদাভাবে; enumerated কিন্তু enabled নয় এমন IME অন্ধভাবে reinstall হয় না। Rewrite হয় complete intended list (verified আগের item + Suborno) এক call-এ, partial list নয়; পরে `LOT_DEFAULT` exact identity readback + প্রতিটি আগের item preservation যাচাই, হারালে complete list আবার rebuild (একটা item আলাদা পাঠানো নয়)। Snapshot অবস্থা আলাদা করে: (ক) classic LANGID/KLID/TIP snapshot — capture হয়; (খ) Windows 8+ BCP-47 language-list snapshot — আলাদা representation, এখনো capture/verified নয়; (গ) transient profile preservation — পরীক্ষা বাকি; (ঘ) uninstall restoration — classic অংশ restore হয়, BCP-47 অংশ pending। তাই snapshot এখন **partially verified**, `Complete Snapshot` verified দাবি করা হয় না। Uninstall-এ captured সব item re-install করে captured default restore; capture না থাকলে/সেই item আর enable করা না গেলে US layout `0x0409:0x00000409` শুধু documented exceptional recovery, প্রকৃত restore নয় (`--restore-default-input`)।
- Indicator hidden প্রতিবার re-assert (`ShowStatus=3` + legacy language bar), তবে এতে taskbar ENG অদৃশ্য থাকার official নিশ্চয়তা নেই — নিচে সীমাবদ্ধতা দেখো।

## Hybrid architecture (প্রয়োগ করা)

1. **Default (persistent solution):** `InstallLayoutOrTip(classicList, 0)` + `SetDefaultLayoutOrTip(exactSubornoProfile, 0)` দিয়ে Suborno default item — পরে খোলা per-thread (Local/per-app UI) thread Suborno দিয়ে শুরু হবে; তার আগে আগের default capture। এটাই নতুন thread-এর স্থায়ী সমাধান।
2. **Session activation (আলাদা explicit global command, routine নয়):** `TF_IPPMF_FORSESSION` current desktop-এর সব thread-এ প্রভাব ফেলে, foreground-app-only নয়। Ordinary layout selection, mode switching, startup বা foreground change-এ এটি কখনো চলবে না। শুধু স্পষ্ট `--activate-suborno-whole-desktop` command-এ চলবে, যা অন্য app-এর active input method বদলে দিতে পারে বলে চিহ্নিত। `OtherProfileActive` নিজে failure নয়। CI-তে Default-only ও Session-repair test আলাদা। `TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE` deferred activation মাত্র, immediate প্রমাণ নয়; `GetActiveProfile` যাচাইই সিদ্ধান্ত।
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
- সঠিক পথ: TIP-কে user-enabled তালিকায় যোগ করে (`InstallLayoutOrTip(classicList, 0)`) আলাদাভাবে default করা (`SetDefaultLayoutOrTip(exact, 0)`), যাতে নতুন thread Suborno দিয়েই শুরু হয়।
- Bangla/English internal mode থাকায় default TIP হলেও English mode-এ Roman-ই থাকবে — ব্যবহারকারীর English typing ভাঙবে না।

### ঝুঁকি ও সতর্কতা

- `InstallLayoutOrTip` user-এর পুরো input-method configuration rewrite করে; প্রতি foreground change-এ ডাকলে অন্য process-এর সদ্য করা বদল হারাতে পারে (race)। তাই আগে `EnumEnabledLayoutOrTip` দিয়ে যাচাই — already default+enabled হলে কিছুই rewrite নয়। সতর্কতা: IME language-এর ক্ষেত্রে একটিমাত্র IME enabled থাকলেও এই API একাধিক IME ফেরত দিতে পারে, তাই count/presence দেখে individual IME enablement অনুমান করা হয় না; default শনাক্ত হয় `LAYOUTORTIPPROFILE.dwFlags`-এর `LOT_DEFAULT` দিয়ে (Mozc-ও তাই করে), enablement আলাদা `IsEnabledLanguageProfile` দিয়ে, active state `GetActiveProfile` দিয়ে। একাধিক non-Suborno `LOT_DEFAULT` দেখলে ambiguous ধরে rewrite abort করা হয়। সম্পূর্ণ configuration capture ছাড়া `InstallLayoutOrTip`-এ শুধু Suborno পাঠানো হয় না; rewrite-এর পর আগের প্রতিটি item যাচাই/re-install হয়।
- `SetDefaultLayoutOrTip` Microsoft Learn-এ documented API — নির্দিষ্ট layout/text service-কে current user-এর default input item করে। `SetDefaultLayoutOrTipUserReg`-ও documented, flag `SDLOT_NOAPPLYTOCURRENTSESSION (0x00000001)` ও `SDLOT_APPLYTOCURRENTTHREAD (0x00000002)`। এখন Mozc-inspired installation/default-selection sequence অনুসরণ হয় (হুবহু copy নয়): install (`InstallLayoutOrTip(classicList, 0)`) ও default selection (`SetDefaultLayoutOrTip(exact, 0)`) আলাদা দায়িত্ব; multi-item list-এ `ILOT_DEFPROFILE`-এর undocumented ordering-এর ওপর নির্ভর করা হয় না। তবু `InstallLayoutOrTip` পুরো configuration rewrite করতে পারে (Keyman), তাই sequence নিলেই preservation নিশ্চিত নয় — complete captured classic LANGID/KLID/TIP list + readback লাগে।
- `ILOT_CLEANINSTALL` কখনো নয় — সব layout/TIP disable করে দেয়।
- Per-user setting: installer elevated অন্য account-এ চললে আসল user-এর তালিকায় যোগ হবে না; তাই app startup-এও যাচাই/বসানো হয়।
- Uninstall restore: Suborno default হওয়ার আগে আগের default item একবার capture হয়; uninstall-এ সেটাই default ফেরত যায় এবং অন্য enabled layout/TIP অক্ষত থাকে। Capture না থাকলে, enumeration ambiguous হলে, বা আগের item আর enable করা না গেলে US layout fallback — সেটা প্রকৃত restore নয়, স্পষ্ট সীমাবদ্ধতা। Installer/uninstaller elevated অন্য account-এ চললে HKCU capture/restore সেই account-এর হবে; app startup capture আসল user-এর জন্য।
- `InstallLayoutOrTip` FALSE মানে unspecified error — log রাখা হয়।

### Indicator গভীরভাবে

- Taskbar Input Indicator current input configuration ও Shell settings-নির্ভর; একাধিক enabled input method মানেই সব version-এ ENG দেখা যাবে এমন নিশ্চয়তা নেই।
- Legacy desktop language bar চালু + `ShowStatus=3` (Hidden) + `ITfLangBarMgr::ShowFloating(TF_SFT_HIDDEN)` re-assert করা হয়। কিন্তু `TF_SFT_HIDDEN` floating language bar লুকায়, Windows 10/11 taskbar Input Indicator-এর সমতুল্য নয়; `SPI_SETSYSTEMLANGUAGEBAR` legacy language bar চালু/বন্ধ করে এবং Windows 8 থেকে legacy bar ও Input Switcher আলাদা, এই API-র Input Switcher-এ প্রভাব নেই বলে Microsoft জানায়। `ShowStatus=3` re-assert মানেই ENG অবশ্যই অদৃশ্য থাকবে এমন official নিশ্চয়তা নেই; নির্দিষ্ট Windows build-এ observed result থাকলে তা আলাদা evidence হিসেবে রাখতে হবে, general claim নয়।
- `SPI_GET/SETSYSTEMLANGUAGEBAR` legacy bar চালু/বন্ধ করে।
- Registry assert `ShowStatus=3`, legacy language-bar state, আর আসল taskbar Input Indicator — তিনটি পৃথক বিষয়, পৃথকভাবে যাচাই করতে হবে। CI-তে registry assert + taskbar crop screenshot দুটোই evidence; কোনোটাই একা প্রমাণ নয়, আসল PC screenshot-ই শেষ যাচাই।

### Windows 11-এ indicator নেই, Windows 10-এ আছে — কেন (২০২৬-১২-২২ পর্যবেক্ষণ)

- পর্যবেক্ষণ: Windows 11-এ taskbar ENG indicator দেখা যায়নি, Windows 10-এ দেখা গেছে। এটি Windows version-এর নিশ্চিত নিয়ম নয়; Suborno code দুই জায়গায় আলাদা নয় — পার্থক্য Windows Shell (Explorer taskbar)-এর implementation, user setting, আর enabled input method তালিকায়।
- দুটি আলাদা surface: (ক) modern taskbar Input Indicator / Input Switcher, (খ) legacy desktop Language Bar। Microsoft-এর নথি অনুযায়ী `SPI_SETSYSTEMLANGUAGEBAR` শুধু legacy language bar চালু/বন্ধ করে, Input Switcher-এ এর কোনো প্রভাব নেই — <https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-systemparametersinfow>
- সম্ভাব্য ব্যাখ্যা (evidence ছাড়া চূড়ান্ত নয়): Windows 11-এ legacy desktop language bar চালু + `ShowStatus=3` (Hidden) থাকলে modern Input Indicator চাপা পড়ে, তাই ENG দেখা যায় না। Windows 10-এ Input Indicator আলাদা system-icon setting; পুরনো Shell legacy Hidden সত্ত্বেও ENG দেখাতে পারে, বিশেষ করে US keyboard + Suborno — দুটি input method enabled থাকলে। Microsoft Support অনুযায়ী দুই বা তার বেশি keyboard layout enabled হলে language bar সাধারণত আসে; hidden থাকলে বা একটিমাত্র layout থাকলে দেখা যায় না — <https://support.microsoft.com/en-us/topic/1c2242c0-fe15-4bc3-99bc-535de6f4f258>
- Configuration পার্থক্যও কারণ হতে পারে: Windows 11 machine-এ Input Indicator toggle বন্ধ, desktop language bar চালু, অথবা কার্যত একটিমাত্র switchable item; Windows 10 PC-তে US + Suborno দুটোই enabled এবং indicator চালু। শুধু "Windows 10/11" নাম দিয়ে সিদ্ধান্ত নয় — build নম্বর, `ShowStatus`, legacy bar on/off, Input Indicator toggle, enabled input method তালিকা — এই snapshot ছাড়া কারণ প্রমাণিত নয়।
- CI সতর্কতা: GitHub `windows-latest` = Windows Server 2025, `windows-2022` = Windows Server 2022 — কোনোটাই consumer Windows 11/10 নয়। Artifact video-তে indicator না থাকা consumer Windows 11-এর প্রমাণ নয়, আর Windows 10-এ ENG থাকলে সেই FAIL Windows 11/CI PASS দিয়ে ঢাকা যাবে না।
- Acceptance: Windows 10 ও Windows 11 — দুটোতেই আলাদা করে আসল taskbar screenshot + উপরের setting snapshot লাগবে। একটিতে indicator থাকলে indicator requirement সেই version-এ FAIL হিসেবেই থাকবে।

### CI ফাঁক কেন হয়েছিল, এখন কীভাবে বন্ধ

- আগে CI runner-এ per-app mode বন্ধ ছিল; test শুধু global mode প্রমাণ করত।
- এখন CI-তে `SPI_SETTHREADLOCALINPUTSETTINGS = 0x104F` দিয়ে per-app mode চালু করে `SPI_GETTHREADLOCALINPUTSETTINGS = 0x104E` GET-readback যাচাই; চালু না হলে BLOCKED নয়, সরাসরি FAIL। Runner-এর আগের setting সংরক্ষণ করে test শেষে (failure হলেও) restore + readback।
- Fresh Notepad `.txt`: layout আবার না বেছে পূর্ণ বাক্য, Ctrl+S, exact text + byte-exact UTF-8 readback।
- Fresh Chrome input + textarea: শব্দ + পূর্ণ বাক্য, exact DOM readback।
- Fresh WordPad (windows-2022): পূর্ণ বাক্য, save, exact RTF readback; WordPad না থাকলে BLOCKED, PASS নয়।
- প্রতি ধাপে desktop + taskbar screenshot এবং FFmpeg MP4 video artifact।
- Window খোঁজায় `MainWindowHandle` যথেষ্ট নয় (handle/title খালি থাকতে পারে); `EnumWindows` দিয়ে আসল visible top-level window খোঁজা হয়, stuck instance বন্ধ করে সর্বোচ্চ ৩ বার relaunch।
- File readback-এ `FileShare.ReadWrite -bor Delete` + retry, যাতে Notepad/antivirus lock-এ মিথ্যা fail না হয়; assertion একটাও দুর্বল নয়।

### সময়রেখা (২০২৬-১২-২২, Asia/Dhaka)

- দুপুর: আগের সব PR merge, main CI ১৮/১৮ সবুজ — কিন্তু আসল PC-তে typing fail (video প্রমাণ)।
- বিকেল: root-cause hypothesis (`hkl` NULL expected — Microsoft docs; early-return defect-এর source-level evidence ও target-thread runtime proof আলাদা করে pending), PR #57 তৈরি।
- CI per-app test-এ Roman `bangla` reproduce — আসল bug ধরা পড়ল।
- Fix: default TIP (`InstallLayoutOrTip(classicList, 0)` + `SetDefaultLayoutOrTip(exact, 0)`), indicator re-assert, uninstall restore।
- Human-flow CI test + screenshot/video evidence যোগ; recorder FFmpeg MP4।
- বাকি: CI পুরো সবুজ প্রমাণ, তারপর আসল PC typing test, তারপর merge/release (আলাদা অনুমতি)।

### শিক্ষা

- CI সবুজ মানেই product acceptance নয়।
- Runner-এর default setting আর আসল user PC-র setting আলাদা হতে পারে — user-এর মতো setting-এ test করতে হবে।
- প্রমাণ ছাড়া "কাজ করবে / indicator দেখাবে না" জাতীয় দাবি নয়।

### Final directive বাস্তবায়ন (One TIP + Five Layouts + Native Focus Synchronization)

- দুই স্তর আলাদা: Windows ঠিক করে কোন TIP thread-এ active (এক CLSID, এক ProfileGUID, LANGID `0x0409`); Suborno ঠিক করে ভেতরের পাঁচ layout-এর কোনটি (HKCU `CurrentLayout`)। Layout বদলে profile identity বদলায় না।
- Per-user enablement: `IsEnabledLanguageProfile` যাচাই, দরকার হলে `EnableLanguageProfile` — machine registration, enablement, default তিনটি আলাদা অবস্থা।
- Default TIP: `InstallLayoutOrTip(classicList, 0)` + `SetDefaultLayoutOrTip(exact, 0)` আলাদা ধাপে, state-aware — Suborno ইতিমধ্যে default হলে rewrite নয় (পুরো user input configuration পুনর্লেখার ঝুঁকি এড়াতে, Keyman সতর্কতা); সম্পূর্ণ captured classic LANGID/KLID/TIP configuration + default capture, rewrite-পরবর্তী preservation যাচাই, uninstall-এ restore। Per-user repair actual interactive user-এর HKCU-তে চলে (app startup), elevated installer-এর HKCU target user-এর ধরা হয় না।
- LANGID `0x0409` justification: এটি deliberate product compatibility decision, Microsoft-এর বাধ্যতামূলক recommendation নয়। উদ্দেশ্য Bengali language pack/language-list entry এড়ানো, কিন্তু সেটি Microsoft-verified fact হিসেবে দাবি করা যাবে না। `0x0409` (English US) বনাম `0x0845` (Bangla Bangladesh) / `0x0445` (Bangla India) তুলনা বাকি: language-list integration, spelling association (input profile-এর language component spelling/hyphenation/touch prediction-এ ব্যবহৃত হয়), default TIP persistence, fresh-app activation, candidate/composition, Windows 10/11 compatibility। বাংলা input কাজ করা আর Windows-এর কাছে profile সঠিক ভাষার হিসেবে পরিচিত হওয়া আলাদা বিষয়; এখনই LANGID বদলানো হচ্ছে না, পাঁচ layout internal state। Current input language `0x0409` না হলে `DONTCARECURRENTINPUTLANGUAGE` deferred activation তৈরি করতে পারে — সেটি immediate activation হিসেবে গণ্য নয়, CI-তে একই constant assert করলেই language association প্রমাণিত নয়।
- `TF_IPPMF_FORSESSION` ordinary layout/mode/startup/foreground পথে কখনো নয়; শুধু explicit `--activate-suborno-whole-desktop` global command-এ। `OtherProfileActive` দেখলেই automatic repair নয়।
- Diagnostic: `DiagnoseActiveKeyboardProfile()` — SubornoActive / OtherProfileActive / NoActiveProfile / QueryFailed, অন্য profile হলে type/LANGID/CLSID/ProfileGUID/flags log। Case A (অন্য profile) = TIP selection সমস্যা; Case B (Suborno active তবু Roman) = key-event/composition সমস্যা, default repair-এ সারবে না।
- Focus synchronization: `ITfKeyEventSink::OnSetFocus(TRUE)`, `ITfThreadMgrEventSink::OnSetFocus(ITfDocumentMgr*, ITfDocumentMgr*)`, `ITfThreadFocusSink::OnSetThreadFocus()` — প্রতিটিতে `ReloadSettings` দিয়ে সর্বশেষ internal layout/mode load। Sink lifecycle code-এ যাচাই করা: `ITfKeystrokeMgr::AdviseKeyEventSink`/`UnadviseKeyEventSink`, thread-manager ও thread-focus sink-এর জন্য `ITfSource::AdviseSink`/`UnadviseSink` (cookie TF_INVALID_COOKIE-তে reset, duplicate advice নয়)।
- Registry notification: প্রতি TSF instance-এ `RegNotifyChangeKeyValue(HKCU\Software\Suborno)` watcher thread; thread শুধু message-only window-তে `PostMessage` করে, `ReloadSettings` চলে owning TSF thread-এ — watcher COM/engine ছোঁয় না। Top Bar বদল HKCU + broadcast notify দিয়েই পৌঁছায়।
- নিষিদ্ধ পথ অপরিবর্তিত: `WM_INPUTLANGCHANGEREQUEST` দিয়ে TIP activate নয়, `hklSubstitute` identity নয়, `hkl == NULL`-এ return নয়, hook/injection নয়।
- Indicator: legacy language bar লুকানো আর modern taskbar Input Indicator আলাদা; official নিশ্চয়তা নেই, আসল PC screenshot-ই প্রমাণ।
- Acceptance: per-app TRUE readback, fresh Notepad/WordPad/Chrome/Explorer-এ exact বাংলা, English mode-এ Roman, পাঁচ layout-এ একই CLSID/ProfileGUID, restart persistence, uninstall restore — CI সবুজের পর আসল PC test-ই শেষ প্রমাণ।

## Status (আলাদা করে)

- PR #57 implementation: complete (agent-reported, independently unverified; এই নথির সংশোধনসহ)।
- CI: pending — নতুন head-এর ফলই প্রমাণ।
- Real-PC acceptance: pending — per-thread Local mode (UI: per-app) চালু রেখে আসল PC typing + indicator screenshot ছাড়া নয়।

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

## ADDITIONAL FINAL CORRECTIONS — IMPLEMENTATION SAFETY

### A. HKL and substitute handling

- A NULL hkl is expected for TF_PROFILETYPE_INPUTPROCESSOR; it is not itself an error.
- Never return early merely because the text-service profile's hkl is NULL.
- Treat hklSubstitute as a separate keyboard-layout handle.
- Verify its actual runtime value and resolved KLID; never assume every TIP uses US layout.

### B. Complete input configuration preservation

- REG_MULTI_SZ is only the application's backup serialization format.
- Convert the captured entries into the documented semicolon-separated string before calling InstallLayoutOrTip.
- Verify each returned TIP individually using IsEnabledLanguageProfile with its CLSID, LANGID and ProfileGUID.
- Verify keyboard layouts independently.
- Do not assume EnumEnabledLayoutOrTip enumeration count or presence proves individual IME enablement.
- Validate preservation of Windows 8+ transient BCP-47 input configurations.
- Never reinstall every enumerated IME blindly.
- Rebuild the complete intended configuration whenever a correction is necessary; never repair by passing only one missing item to an API that rewrites the full list.

### C. Default profile verification

- After SetDefaultLayoutOrTip, independently verify the intended Suborno item using LOT_DEFAULT.
- Verify its exact LANGID, CLSID and ProfileGUID.
- Verify enablement and runtime activation separately.
- An API TRUE return alone is not a successful acceptance assertion.

### D. LANGID decision

- Explicitly document 0x0409 as an intentional product compatibility choice, not a mandatory Microsoft recommendation.
- Compare 0x0409 against the appropriate Bangla locale, including 0x0845 for Bangladesh.
- Test language-list integration, spelling association, default persistence, activation and candidate/composition behavior.
- Do not claim that choosing 0x0409 is required to avoid a Bengali language pack without supporting evidence.

### E. Root-cause evidence

- Treat Explorer-thread activation and fresh-app US initialization as hypotheses until verified by actual target-thread TSF evidence.
- Correlate GetActiveProfile, process/thread identity, foreground focus, selected layout and exact typing output.
- Distinguish wrong active TIP from correct active TIP with broken internal key-event processing.

| Application | Active profile | CLSID/ProfileGUID | Exact output |
| --- | --- | --- | --- |
| Explorer rename | Readback (pending) | Readback (pending) | বাংলা (video) |
| Notepad | Readback (pending) | Readback (pending) | বাংলা/Roman |
| WordPad | Readback (pending) | Readback (pending) | বাংলা/Roman |
| Chrome | Readback (pending) | Readback (pending) | বাংলা/Roman |

`GetActiveProfile()` must run in the relevant application's TSF thread context; `S_OK` only (`S_FALSE` = profile not found/not active, never PASS), with `TF_IPP_FLAG_ACTIVE` and `TF_IPP_FLAG_ENABLED` both checked.

### F. Event sink lifecycle

- Verify ITfKeystrokeMgr::AdviseKeyEventSink and UnadviseKeyEventSink.
- Verify ITfSource::AdviseSink and UnadviseSink for thread-manager and thread-focus sinks.
- Prevent duplicate advice and stale COM references.
- Verify OnTestKeyDown, OnKeyDown, OnKeyUp and composition processing in the actual failing application scenario.

### G. Final verification

- CI must GET-read back the per-thread setting after SET.
- Preserve the runner's original setting and restore it even after failure.
- Treat CI, actual Windows-user acceptance and taskbar indicator acceptance as separate statuses.
- Record all unresolved LANGID, Windows-version and configuration-preservation limitations explicitly.

## FINAL ARCHITECTURE CLARIFICATIONS

### 1. Separate installation and default selection

- Do not rely on undocumented ordering behavior when passing multiple profiles to InstallLayoutOrTip with ILOT_DEFPROFILE.
- Prefer installing the complete captured classic LANGID/KLID/TIP configuration with InstallLayoutOrTip(classicList, 0).
- Set the exact Suborno profile as default separately through documented SetDefaultLayoutOrTip(singleSubornoProfile, 0).
- Verify the exact LOT_DEFAULT item afterward.
- This sequence must be tested on supported Windows versions and must preserve all unrelated user input methods.

### 2. Configuration snapshot completeness

- EnumEnabledLayoutOrTip provides the classic keyboard-layout/TIP view.
- Preserve Windows 8+ BCP-47 language-list configuration separately.
- Validate transient LANGID preservation.
- Do not claim complete configuration backup until both representations have been tested.
- Until then, report the snapshot as partially verified, not fully complete.

### 3. Session activation isolation

- Persistent default TIP configuration is the primary solution for newly created application threads.
- TF_IPPMF_FORSESSION is not the routine application-switch mechanism.
- Default-only regression tests MUST run without session-wide activation.
- Session-repair tests MUST be separate and explicitly identify their global desktop scope.
- Do not allow session activation to hide a failed default-TIP regression.

CI বাস্তবায়ন: per-app (per-thread Local) regression দুই আলাদা leg-এ চলে — **default-only** leg-এ normal পথে session activation নেই বলেই শুধু persistent default configuration প্রমাণ হয়; **session-repair** leg আলাদাভাবে explicit `--activate-suborno-whole-desktop` global command চালায়, global desktop scope স্পষ্টভাবে চিহ্নিত। Fresh-process, focus-switch ও five-layout regression আলাদা।

### 4. Root-cause evidence

- Explorer's pre-existing Suborno activation remains a hypothesis until verified through its actual TSF thread.
- Fresh application profile identity must be measured, not inferred from Roman/Bangla output alone.
- Keep actual active-profile evidence, exact typing evidence and configuration-state evidence independently recorded.

### 5. Completion terminology

- Registered: verified.
- Enabled: verified.
- Default: verified.
- Active in target application: verified.
- Five internal layouts: independently verified.
- Classic configuration restoration: verified or blocked.
- BCP-47/transient preservation: pending until tested.
- Real-PC typing: pending until human acceptance.

উপরের "verified" শব্দগুলো CI/real-Windows evidence পাওয়ার পরই প্রযোজ্য; evidence ছাড়া প্রতিটি status pending/blocked হিসেবেই রিপোর্ট হবে। MD architecture ঠিক হওয়া, source implementation ঠিক হওয়া এবং আসল PC-তে typing সফল হওয়া তিনটি আলাদা acceptance milestone।

## FINAL REVIEW CORRECTIONS

### 1. Mozc implementation comparison

- Describe the installation/default-selection design as Mozc-inspired, not as an exact copy.
- Mozc's current implementation uses a single profile string for InstallLayoutOrTip(profile, 0) and SetDefaultLayoutOrTip(profile, 0), followed by FORPROCESS | FORSESSION activation.
- Suborno's complete captured classic LANGID/KLID/TIP list adaptation requires independent preservation and regression testing.

### 2. Session-repair safety

- TF_IPPMF_FORSESSION affects every thread on the current desktop.
- OtherProfileActive is not automatically a failure because the user may intentionally select another input method.
- Do not trigger global session repair merely because one application reports a different active profile.
- Make session repair an explicit, controlled recovery operation.
- Keep default-only, fresh-process and session-repair tests independent.

Code: layout selection শুধু HKCU `CurrentLayout` + registry notification; `ActivateLayoutProfile`-এ কোনো session-repair parameter নেই। Global activation শুধু `ActivateSubornoForWholeDesktopExplicitly()` / `--activate-suborno-whole-desktop`।

### 3. BCP-47 preservation blocker

- Classic LANGID/KLID/TIP capture is not equivalent to a complete Windows 8+ BCP-47 language-list backup.
- Do not claim complete configuration preservation while BCP-47 and transient profile restoration remain unverified.
- Do not perform destructive input-configuration rewrites where existing language-list state cannot be safely preserved.
- Keep classic restoration and BCP-47 restoration as separate acceptance requirements.

Status: BCP-47/transient preservation remains a production blocker until tested on real Windows; classic snapshot is partially verified only.

### 4. Root-cause evidence

- Microsoft documentation establishes that a text-service profile's hkl is NULL by design.
- Source-level evidence must independently establish the NULL-HKL early-return defect.
- Runtime evidence must establish the actual active profile in each affected application.
- Do not infer active-profile identity solely from Roman or Bangla output.
- Record source file, function, line range, commit, process ID, thread ID and exact runtime profile identity.

Evidence record (pending completion): source file/function/line/commit of the early-return path, and per-application PID/TID + GetActiveProfile identity, must be filled from the pre-fix commit and real Windows runs — not inferred.

### 5. User preference preservation

- Do not silently force Suborno as default every time the application starts if the user has deliberately selected another input method.
- Define and document whether default selection is an installation preference, an explicit user action or an automatic repair.
- Preserve subsequent user changes and restore the captured configuration on uninstall.

Code: default selection is an installation preference applied until `DefaultTipConfigured` is set once, or an explicit user action; afterwards a deliberate user change of default is respected on automatic startup/foreground calls.

## FINAL P0 CORRECTION — SESSION ACTIVATION AND INTERNAL LAYOUT SEPARATION

### Non-negotiable rule

Ordinary internal layout selection MUST NEVER trigger TF_IPPMF_FORSESSION.
The former `explicitSessionRepair` layout-selection instruction is rejected and removed from code and this document.

### Correct behavior

1. Top Bar layout selection updates only the selected internal layout in HKCU.
2. The configuration generation/version is updated.
3. RegNotifyChangeKeyValue notifies active Suborno instances.
4. Each TSF instance reloads the configuration on its owning TSF thread.
5. Native TSF focus callbacks ensure the latest internal layout is loaded.
6. The CLSID, ProfileGUID and registered LANGID remain unchanged.
7. No global TIP activation occurs during layout switching, mode switching, application startup or ordinary foreground changes.

### Session activation policy

- TF_IPPMF_FORSESSION affects all threads on the current desktop.
- It is NOT a target-application activation mechanism.
- It MUST NOT be called automatically merely because an application reports OtherProfileActive.
- It MUST NOT be called when selecting any of the five internal layouts.
- Retained only as the separate, explicitly labelled global command `--activate-suborno-whole-desktop`, which may replace other applications' active input method.
- Session-wide activation is isolated from all normal typing and layout-selection paths.

### Target application limitation

Documented SetDefaultLayoutOrTip with SDLOT_APPLYTOCURRENTTHREAD applies on the calling thread, not an arbitrary foreground HWND's thread.
TF_IPPMF_FORPROCESS targets the caller process; TF_IPPMF_FORSESSION targets all threads on the current desktop.
Neither mechanism provides arbitrary foreground-application-only activation from the separate Top Bar process.

### Root-cause evidence terminology

- Microsoft-confirmed: TIP hkl is NULL.
- Source-confirmed: early-return defect, only after exact source file/function/line/commit evidence is attached (PENDING).
- Runtime-confirmed: wrong active TIP, only after target-thread GetActiveProfile evidence (PENDING).
- Causality-confirmed: only after the source defect and runtime failure are correlated (PENDING).
- hklSubstitute runtime KLID evidence must be recorded; never assume US.

### Configuration terminology

Use "complete captured classic LANGID/KLID/TIP configuration" instead of "complete Windows input configuration" until BCP-47 and transient-profile preservation are fully verified. BCP-47 preservation remains a production blocker.

## FORENSIC — FALSE PASS CORRECTION (২০২৬-১২-২২ ১৮:৫৬ নির্দেশ)

### False PASS শৃঙ্খল (Case A, প্রমাণিত কাঠামো)

- WordPad আগে খোলা হয়েছিল, activation পরে; P0 design-এ layout বাছাই আগে থেকে খোলা app-এর thread বদলায় না, তাই WordPad thread US keyboard-এ ছিল, output ASCII `ami`।
- Verifier আলাদা fresh process-এ `GetActiveProfile()` চালাত; সেটি calling thread-এর profile ফেরত দেয়, target app-এর নয়। নতুন process default Suborno দিয়ে শুরু বলে PASS, কিন্তু WordPad thread-এর প্রমাণ নয়। Microsoft Q&A (৩ আগস্ট ২০২৬) অনুযায়ী standalone executable থেকে `GetActiveProfile()` নিজের thread-এর profile দিতে পারে, `AttachThreadInput()` দিয়েও TSF context নির্ভরযোগ্যভাবে bridge হয় না।
- সংশোধন: verifier এখন `[DIAG] verifierPid/verifierTid/foregroundHwnd/foregroundPid/foregroundTid/hr/type/langid/clsid/profileGuid/flags` ছাপে এবং PASS লাইনে স্পষ্ট লেখে target app thread প্রমাণ হয় না। আসল প্রমাণ: fresh WordPad process-এর ভেতর থেকে Suborno DLL-এর `ActivateEx`/`AdviseKeyEventSink`/key-event diagnostic (pid/tid/layout/imeEnabled), opt-in `SUBORNO_TSF_DIAGNOSTICS` env দিয়ে, normal use-এ বন্ধ, keystroke content record হয় না।

### Case A / B / C আলাদা

- **Case A (false PASS):** verifier ভুল thread-এ। Fix instrumentation + default setup-এর পর fresh WordPad, আগের সব WordPad instance বন্ধ, fresh PID record, default-only leg-এ `TF_IPPMF_FORSESSION` সম্পূর্ণ বন্ধ।
- **Case B (Suborno active, Roman):** key-event sink audit — `SubornoTSF.cpp` `InitKeyEventSink()` exact `tfClientId_`, `fForeground=TRUE` (Microsoft SampleIME-এর মতো), HRESULT trace; `OnTestKeyDown`/`OnKeyDown` eaten/passed + VK + layout + mode trace। Bangla mode (`ImeEnabled`) আর layout (`CurrentLayout`) আলাদা assertion; Avro selected মানেই Bangla mode ON নয়।
- **Case C (candidate বাংলা, committed ভুল/tofu):** saved Unicode codepoint-ই সিদ্ধান্ত। Codepoint বাংলা কিন্তু বাক্স দেখালে font rendering সমস্যা; ASCII `ami` হলে typing সমস্যা। WordPad test RTF এখন Nirmala UI font ব্যবহার করে, readback codepoint log হয়।

### তিনটি আলাদা acceptance

- Typing acceptance: fresh WordPad/Chrome/Notepad exact Unicode readback (পূর্ণ বাক্য "আমার সোনার বাংলা আমি তোমায় ভালোবাসি"), FORSESSION ছাড়া default-only।
- Font/rendering acceptance: codepoint ঠিক + Bengali-capable font-এ glyph; tofu typing FAIL নয়, আবার glyph দেখা typing PASS-ও নয়।
- Indicator acceptance: Server 2022 ENG visible = FAIL, Server 2025 ENG নেই = ওই environment-এই সীমাবদ্ধ, consumer Windows 10/11 আলাদা screenshot ছাড়া সাধারণ দাবি নয়।

### আগে থেকে খোলা app

Default বদলালে existing thread বদলায় না। পথ: app reopen, Win+Space, অথবা স্পষ্ট সম্মতিসহ labelled whole-desktop command (সতর্কতা: বর্তমান desktop-এর সব thread প্রভাবিত হয়)। Ordinary layout selection-এ session activation কখনো নয়।

### Success criteria

Fresh WordPad default-only PASS (session activation ছাড়া), fresh Chrome/Notepad আলাদা PASS, external verifier দিয়ে false target PASS অসম্ভব, পাঁচ layout-এ একই CLSID/ProfileGUID, তারপর আসল PC test বাধ্যতামূলক। এই প্রমাণ ছাড়া merge/সফল দাবি নয়।

## Correction (2026-12-23): external verifier is not target proof

- `GetActiveProfile` in a helper process reports that helper's own
  thread. A result like type=0x2 / LANGID 0x0409 does NOT prove
  WordPad/Notepad has US active, especially when the verifier ran
  before the target app launched.
- Acceptance = target PID/TID DLL evidence (ActivateEx,
  InitKeyEventSink, key events) + exact Bengali Unicode readback.
- `TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE` defers activation until the
  language switches; it is not immediate cross-language activation.
  Without it, language mismatch makes `ActivateProfile` fail
  (Microsoft Learn). `ChangeCurrentLanguage(0x0845)` is a same-thread
  experiment only, not installer provisioning.
- BLOCKED legs stay BLOCKED; warnings are not removed to hide them.
- Separate experiments, never mixed: A default-TIP only,
  B fresh target per-thread, C same-thread ChangeCurrentLanguage then
  ActivateProfile, D explicit session activation,
  E input-configuration preservation, F English-only user
  (no bn-BD entry / language pack).
