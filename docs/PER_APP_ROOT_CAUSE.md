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
