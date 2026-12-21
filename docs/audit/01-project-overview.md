# 01 — Project Overview

> **Archive নোট (২২ ডিসেম্বর ২০২৬):** এই নথি ১৪ ডিসেম্বর ২০২৬-এর audit snapshot। তখনকার tree-তে থাকা legacy প্রকল্প ও নামের উল্লেখ ঐতিহাসিক evidence হিসেবে রাখা হয়েছে; বর্তমান পণ্য **Suborno IME**, এবং এই উল্লেখগুলো বর্তমান architecture, কোডের উৎস বা attribution-এর দাবি নয়। নির্দিষ্ট file path/script নাম যাচাইযোগ্যতার জন্য অপরিবর্তিত; বাধ্যতামূলক license/attribution নথি এই হালনাগাদে ছোঁয়া হয়নি।

## Product shape

Checkout-এ একই Bangla IME-এর দুইটি পৃথক native implementation এবং একটি managed controller আছে:

1. **বর্তমান Suborno product:** root `CMakeLists.txt` থেকে C++23 portable `suborno_engine`, Windows `SubornoTSF.dll`, Win32 `Suborno.exe`, tests ও Inno Setup package। Linux-এ CMake শুধু portable engine/tests build করে।
2. **Legacy native TSF প্রকল্প (snapshot-এ `BornoTSF`):** root `BornoTSF.vcxproj` ও `BornoTSF.slnx`; `core/`, `composition/`, `display/`, `infra/`, `storage/`, `layoutParsers/` এবং root registration/resource files compile করে। এটি CMake graph-এর অংশ নয়।
3. **Legacy managed UI (snapshot-এ `BornoLite`):** `BornoLite.vbproj` / `BornoLite.sln`, WinForms UI, `.NET Framework 4.5.2`, VB resource/settings ও P/Invoke। Native CMake app-এর সঙ্গে solution dependency নেই।

## Dependency direction (বর্তমান)

`tests → suborno_engine`; Windows TSF ও Win32 host উভয়ই engine link করে। TSF/host settings ও Registry-র মাধ্যমে coordinate করে এবং registered message broadcast করে। Legacy native TSF প্রকল্পটি এক আলাদা TSF stack ও Boost.Regex-নির্ভর layout path ব্যবহার করে। VB UI resource files load করে; runtime-এ `libcpphonetic.dll` load করার চেষ্টা করে।

## Identity & compatibility anchors

বর্তমান installer/app identity `Suborno`, CLSID `{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}`, পাঁচটি profile GUID এবং `HKCU\Software\Suborno`-এ settings। Refactor-এ এগুলো অপরিবর্তিত রাখা আবশ্যক। Legacy scripts-এ `BornoTSF` registry/data names এবং System32/SysWOW64 installation path আছে।

## Verified / Not Verified

- **Verified:** ১৪ ডিসেম্বরের inventory-তে 218 source/config/resource/document files: 113 tracked, 105 untracked (generated `build/` বাদে)। Root CMake, presets, VS projects, scripts, installer, docs, CI ও assets enumerated.
- **Not Verified:** legacy `.vcxproj`/`.vbproj` Windows build; missing binary dependency-সহ VB runtime; current worktree CI run.
- **Risk:** Git working tree audit-এর আগে থেকেই dirty ছিল। Implementation isolated worktree-তে চলছে; original checkout untouched.

