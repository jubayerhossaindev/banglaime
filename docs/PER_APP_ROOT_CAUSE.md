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
- Format `0x0409:{CLSID}{ProfileGUID}`; IME guidance: https://learn.microsoft.com/en-us/windows/apps/develop/input/input-method-editor-requirements
- `input.dll` System32 full path থেকে load; already-default হলে rewrite নয় (`EnumEnabledLayoutOrTip` যাচাই)।
- App startup-এ default TIP যাচাই (installer অন্য account-এ চললেও ঠিক হয়)।
- Uninstall-এ US layout `0x0409:0x00000409` default ফেরত (`--restore-default-input`)।
- Indicator hidden প্রতিবার re-assert (`ShowStatus=3`)।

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

- `ITfInputProcessorProfiles::ActivateProfile` শুধু calling thread-এর জন্য কাজ করে; অন্য process-এর thread-এ জোর করে activate করা যায় না।
- `WM_INPUTLANGCHANGEREQUEST` শুধু HKL (keyboard layout) বদলায়; text service (TIP)-এর কোনো HKL নেই (`hkl` NULL), তাই এই message দিয়ে TIP activate হয় না।
- `hklSubstitute` হলো TIP-এর বদলে ব্যবহৃত plain layout (এখানে US) — ওটা post করলে US keyboard select হয়, Suborno নয়।
- সঠিক পথ: TIP-কে user-enabled তালিকায় যোগ করে default করা (`InstallLayoutOrTip` + `ILOT_DEFPROFILE`), যাতে নতুন thread Suborno দিয়েই শুরু হয়। Microsoft IME guidance এটাই বলে।
- Bangla/English internal mode থাকায় default TIP হলেও English mode-এ Roman-ই থাকবে — ব্যবহারকারীর English typing ভাঙবে না।

### ঝুঁকি ও সতর্কতা

- `InstallLayoutOrTip` user-এর পুরো input-method configuration rewrite করে; প্রতি foreground change-এ ডাকলে অন্য process-এর সদ্য করা বদল হারাতে পারে (race)। তাই আগে `EnumEnabledLayoutOrTip` দিয়ে যাচাই — already default+enabled হলে কিছুই rewrite নয়।
- `SetDefaultLayoutOrTip` Microsoft Learn-এ নথিভুক্ত নয় (undocumented); তাই documented `ILOT_DEFPROFILE` flag-ই প্রধান পথ।
- `ILOT_CLEANINSTALL` কখনো নয় — সব layout/TIP disable করে দেয়।
- Per-user setting: installer elevated অন্য account-এ চললে আসল user-এর তালিকায় যোগ হবে না; তাই app startup-এও যাচাই/বসানো হয়।
- Uninstall-এ আগের default হিসেবে US layout ফেরত যায়; ব্যবহারকারীর আগের default অন্য IME হলে সেটি capture করা হয়নি (নির্ভরযোগ্য documented উপায় পাওয়া যায়নি, registry guess করা হয়নি)।
- `InstallLayoutOrTip` FALSE মানে unspecified error — log রাখা হয়।

### Indicator গভীরভাবে

- একাধিক input method enabled থাকলে Windows taskbar-এ ENG indicator দেখায়।
- Legacy desktop language bar চালু + `ShowStatus=3` (Hidden) + `ITfLangBarMgr::ShowFloating(TF_SFT_HIDDEN)` re-assert — এই কাঠামোতেই indicator hidden থাকে।
- `SPI_GET/SETSYSTEMLANGUAGEBAR` legacy bar চালু/বন্ধ করে।
- CI-তে registry assert `ShowStatus=3` + taskbar crop screenshot দুটোই evidence; screenshot একা প্রমাণ নয়।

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

- দুপুর: সব PR merge, main CI ১৮/১৮ সবুজ — কিন্তু আসল PC-তে typing fail (video প্রমাণ)।
- বিকেল: root cause প্রমাণ (`hkl` NULL, Microsoft docs), PR #57 তৈরি।
- CI per-app test-এ Roman `bangla` reproduce — আসল bug ধরা পড়ল।
- Fix: default TIP (`InstallLayoutOrTip` + `ILOT_DEFPROFILE`), indicator re-assert, uninstall restore।
- Human-flow CI test + screenshot/video evidence যোগ; recorder FFmpeg MP4।
- বাকি: CI পুরো সবুজ প্রমাণ, তারপর আসল PC typing test, তারপর merge/release (আলাদা অনুমতি)।

### শিক্ষা

- CI সবুজ মানেই product acceptance নয়।
- Runner-এর default setting আর আসল user PC-র setting আলাদা হতে পারে — user-এর মতো setting-এ test করতে হবে।
- প্রমাণ ছাড়া "কাজ করবে / indicator দেখাবে না" জাতীয় দাবি নয়।
