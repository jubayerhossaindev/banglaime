<p align="center">
  <img src="docs/assets/suborno-readme-hero.svg" alt="সুবর্ণ — ভাষা আমার অধিকার, লেখা আমার শক্তি" width="100%" />
</p>

<h1 align="center">সুবর্ণ IME</h1>

<p align="center">
  <strong>ভাষা আমার অধিকার, লেখা আমার শক্তি</strong><br/>
  Windows-এর জন্য native বাংলা ইনপুট মেথড — C++23, Win32 ও Windows TSF দিয়ে তৈরি।
</p>

<p align="center">
  <img alt="C++23" src="https://img.shields.io/badge/C%2B%2B-23-00599C?logo=cplusplus&logoColor=white" />
  <img alt="Windows x64" src="https://img.shields.io/badge/Windows-x64-0078D4?logo=windows&logoColor=white" />
  <img alt="Native TSF" src="https://img.shields.io/badge/Native-TSF%20%2B%20COM-D80062" />
  <a href="LICENSE"><img alt="GPL-3.0-or-later" src="https://img.shields.io/badge/License-GPL--3.0--or--later-6C63FF.svg" /></a>
  <img alt="Release status" src="https://img.shields.io/badge/Release-প্রস্তুতি%20চলমান-EA5455" />
</p>

<p align="center">
  <a href="#বৈশিষ্ট্য">বৈশিষ্ট্য</a> ·
  <a href="#install">Install</a> ·
  <a href="#অগ্রগতি-progress-report">অগ্রগতি</a> ·
  <a href="#roadmap">Roadmap</a> ·
  <a href="#build--test">Build</a> ·
  <a href="#licence">Licence</a>
</p>

---

**সুবর্ণ** একটি native Windows বাংলা ইনপুট মেথড। কোনো browser wrapper নয়, কোনো global keyboard hook নয়, কোনো Bengali language pack-এর বাধ্যবাধকতা নয় — Windows-এর নিজস্ব Text Services Framework (TSF) দিয়েই সব app-এ বাংলা লেখা যায়।

> **বর্তমান অবস্থা (২২ ডিসেম্বর ২০২৬):** মূল software তৈরি ও CI-যাচাইকৃত, release প্রস্তুতি চলমান। এখনো কোনো GitHub Release publish হয়নি — নিচের [অগ্রগতি](#অগ্রগতি-progress-report) অংশে প্রমাণভিত্তিক অবস্থা দেওয়া আছে।

## বৈশিষ্ট্য

| | |
|---|---|
| ⌨️ **৫টি layout** | বর্ণ Phonetic, অভ্র Phonetic, ক্ষিপ্র, জাতীয়, প্রভাত |
| 🪟 **Native TSF/COM** | Windows-এর official input পথ; composition ও candidate windowসহ |
| 🔢 **৬টি candidate** | শেখা পছন্দ, নিয়ম ও dictionary prefix মিলিয়ে সাজানো |
| 🌐 **সবখানে typing** | Notepad, Chrome, Edge, WordPad, VS Code, Terminal — CI-তে যাচাইকৃত |
| 🚫 **Hook নেই, language pack নেই** | একটিমাত্র TSF profile Bangla (Bangladesh) `0x0845`-এর অধীনে; taskbar language indicator লুকানো optional (default বন্ধ, Settings থেকে opt-in); Windows-এর ভাষা বদলায় না |
| 🎨 **Top Bar, tray, themes** | layout বাছাই, ১০টি theme, Settings, on-screen keyboard, layout editor |
| ♿ **Accessibility** | UI Automation provider, keyboard focus, contrast-যাচাইকৃত theme |
| 🔒 **Offline ও private** | typing data কোথাও পাঠানো হয় না; কোনো account লাগে না |
| 📦 **সহজ install/uninstall** | next-next-next installer; uninstall-এ সব মুছে যায়, restart ছাড়াই আবার install করা যায়, user data ও font থাকে |

বাংলা/English বদলাতে Top Bar বা tray ব্যবহার করুন; shortcut `Ctrl + Alt + B`।

## Install

> ⚠️ এখনো public release publish হয়নি। Release এলে এই অংশে download link ও checksum যোগ হবে।

ততদিন source থেকে build করা যায় (নিচে [Build & Test](#build--test))। Installer তৈরি হলে:

1. `Suborno-Setup-x64.exe` চালান, Next → Next → Install → Finish।
2. Top Bar থেকে পছন্দের layout বাছুন।
3. যেকোনো app-এ বাংলা লিখুন।

কোনো ভাষা-সেটিং বদলাতে হয় না, Bengali language pack লাগে না।

## অগ্রগতি (Progress Report)

সর্বশেষ যাচাই: **২২ ডিসেম্বর ২০২৬**

| বিষয় | অবস্থা |
|---|---|
| মূল engine (৫ layout) | ✅ সম্পন্ন — differential প্রমাণ: অভ্র ৪৭ লক্ষ, বর্ণ ৩১ লক্ষ, fixed layout ৪২ লক্ষ input, ০ mismatch |
| CI | ✅ সবুজ PR-গুলো `main`-এ merge হয়েছে; CI সবুজ ছাড়া merge নয় |
| Desktop typing E2E | ✅ Notepad (.txt round-trip), Chrome, Edge, VS Code, Terminal, WordPad — হুবহু বাক্য যাচাই: “আমার সোনার বাংলা আমি তোমায় ভালোবাসি” |
| Clean-room port | ✅ Derived ২৯/২৯ ফাইল `main`-এ (CandidateWindow PR #52, Dictionary PR #47) |
| একটিমাত্র TSF profile, indicator optional | 🟢 পাঁচ layout এক profile-এ; indicator লুকানো Settings opt-in (default বন্ধ, PC proof বাকি) |
| Welcome page ও নতুন logo | ✅ PR #31 merge হয়েছে |
| Suggestion engine (WFST) | ✅ PR #51 merge হয়েছে — clean-room WFST, ৩৮,৬৫৭ entry lexicon, binary trie pack |
| নিজস্ব AutoCorrect শব্দতালিকা (`autocorrect.tsv` → `autocorrect.sbd`) | ✅ PR #54 merge হয়েছে — নিজস্ব ৩৮৬-entry তালিকা |
| Icon নিজস্বকরণ | ✅ PR #56 merge হয়েছে — BornoTSF.ico সরানো; পাঁচ layout icon নিজস্ব করা বাকি |
| DPI / multi-monitor / screen reader | ⚪ NOT RUN — আসল Windows যাচাই বাকি |
| Release publish | ⛔ হয়নি — উপরের gate শেষ হলে |

প্রমাণ ছাড়া কোনো কিছুকে PASS বলা হয় না; green CI মানেই product acceptance নয়।

## Roadmap

1. **এখন:** এক-profile + optional indicatorসহ মূল software merge সম্পন্ন; আসল Windows যাচাই ও release প্রস্তুতি।
2. **এরপর:** আসল Windows যাচাই — .txt typing, DPI 125/150/200%, multi-monitor, screen reader, human visual review।
3. **Release:** version bump, checksum, SBOM, signing অবস্থা স্পষ্ট করে GitHub Release publish।
4. **পরে:** suggestion accuracy বাড়ানো (বড় licence-clean data), shortcut পছন্দ, SyncType QR, layout editor গভীরতা, ARM64 বিবেচনা।

## Architecture

Final blueprint অনুযায়ী hybrid modular কাঠামো: portable core, native Windows স্তর, zero runtime dependency।

- `src/core/` — portable C++23 engine: phonetic transliteration, fixed layouts, composition, Unicode/বাংলা processing। Windows header নেই।
- `src/platform/windows/` — TSF/COM, registry, candidate window, language bar।
- `apps/desktop/` — `Suborno.exe` Win32 host: Top Bar, tray, Settings, on-screen keyboard, layout editor, SyncType, About।
- `apps/diagnostics/` — native diagnostics।
- `resources/` — dictionary, layout data, font, icon।
- `tests/` — unit, differential/golden, architecture ও Windows E2E test।
- `apps/installer/` — full custom native UI + installer engine, embedded payload, no dependency।
- `docs/` — architecture, building, layouts, installation, testing, licence compliance।

নিয়ম: শুধু C++23; global hook/driver/background service নয়; Bengali language pack বাধ্যতামূলক নয়; push-এর আগে cross-build, format, lint ও test।

## Build & Test

### Portable engine (Linux)

প্রয়োজন: CMake 3.25+, C++23 GCC/Clang, Ninja।

```sh
cmake --preset linux-tests-release
cmake --build --preset linux-tests-release --parallel
ctest --preset linux-tests-release --output-on-failure
```

### Windows x64

প্রয়োজন: Windows 10/11 x64, Visual Studio Build Tools (MSVC C++23 + Windows SDK), CMake 3.25+, Ninja।

```bat
scripts\build_windows.bat
powershell -ExecutionPolicy Bypass -File scripts\build_installer.ps1
```

ফল: `Suborno.exe`, TSF DLL (`SubornoIME.dll`) ও `dist\installer\Suborno-Setup-x64.exe`। MSVC runtime statically linked — আলাদা runtime install লাগে না।

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Build instructions](docs/BUILDING.md)
- [Keyboard layouts ও shortcuts](docs/KEYBOARD_LAYOUTS.md)
- [Installation](docs/INSTALLATION.md) ও [uninstallation](docs/UNINSTALLATION.md)
- [Testing ও verification](docs/TESTING.md)
- [Troubleshooting](docs/TROUBLESHOOTING.md)
- [Licence ও attribution](docs/LICENSE_COMPLIANCE.md)
- [Release process](docs/RELEASE_PROCESS.md)

## Licence

সুবর্ণ **GPL-3.0-or-later** licence-এ বিতরণ করা হয়। দেখুন [LICENSE](LICENSE) ও [third-party notices](docs/THIRD_PARTY_NOTICES.md)।

তৃতীয় পক্ষের অংশের attribution সংশ্লিষ্ট notice ফাইলে রাখা হয়েছে; clean-room পুনর্লিখন শেষ হওয়া অংশে নিজস্ব মালিকানা প্রযোজ্য।

---

<p align="center"><strong>ভাষা আমার অধিকার, লেখা আমার শক্তি</strong></p>
