<p align="center">
  <img src="docs/assets/suborno-readme-hero.svg" alt="সুবর্ণ — ভাষা আমার অধিকার, লেখা আমার শক্তি" width="100%" />
</p>

<h1 align="center">সুবর্ণ</h1>

<p align="center">
  <strong>ভাষা আমার অধিকার, লেখা আমার শক্তি</strong><br/>
  Windows-এর জন্য native বাংলা keyboard — একবার layout বাছুন, সব app-এ বাংলা লিখুন।
</p>

<p align="center">
  <img alt="Windows x64" src="https://img.shields.io/badge/Windows-x64-0078D4?logo=windows&logoColor=white" />
  <img alt="C++23" src="https://img.shields.io/badge/C%2B%2B-23-00599C?logo=cplusplus&logoColor=white" />
  <img alt="Native TSF" src="https://img.shields.io/badge/Native-TSF%20%2B%20COM-006A4E" />
  <a href="LICENSE"><img alt="GPL-3.0-or-later" src="https://img.shields.io/badge/License-GPL--3.0--or--later-F42A41.svg" /></a>
  <img alt="Release status" src="https://img.shields.io/badge/Download-শীঘ্রই%20আসছে-EA5455" />
</p>

<p align="center">
  <a href="#কেন-সুবর্ণ">কেন সুবর্ণ</a> ·
  <a href="#layout">Layout</a> ·
  <a href="#theme-ও-uiux">Theme ও UI/UX</a> ·
  <a href="#install">Install</a> ·
  <a href="#কীভাবে-ব্যবহার-করবেন">ব্যবহার</a> ·
  <a href="#সমস্যা-হলে-কী-করবেন">সমস্যা হলে</a> ·
  <a href="#সাধারণ-প্রশ্ন-faq">FAQ</a> ·
  <a href="#অবদান-contribution">অবদান</a>
</p>

---

> **সৎ অবস্থা (২৫ ডিসেম্বর ২০২৬):** সুবর্ণ এখনো public release হয়নি, download **শীঘ্রই আসছে**। মূল software তৈরি, CI-তে যাচাই চলমান, আসল PC যাচাই শেষ ধাপে। Production-ready দাবি এখনো করা হচ্ছে না — প্রমাণ ছাড়া PASS নয়, এই প্রকল্পের নিয়মই এটা।

## কেন সুবর্ণ

অনেক বাংলা keyboard-এ app বদলালেই layout বদলে যায়, আবার বাছতে হয়। সুবর্ণ উল্টো পথে হাঁটে:

- **একবার select, সব app-এ একই layout।** Notepad, WordPad, Chrome, Edge, Firefox, VS Code, Notepad++, MS Word, Explorer rename/search — সব জায়গায় একই বাংলা। App বদলালে আবার click নয়।
- **English বাছলেও সব জায়গায় English।** শেষ পছন্দই সত্য, Top Bar আসল অবস্থাই দেখায়।
- **Next-next-next install।** Installer-ই সব চালু করে দেয়, আপনাকে শুধু layout বেছে লিখতে হয়।
- **Windows-এর ভাষা বদলায় না।** System, Settings, Explorer English-ই থাকে, শুধু লেখা হয় বাংলায়। Bengali language pack লাগে না।
- **Hook নেই, driver নেই।** Windows-এর নিজস্ব native input পথ, তাই হালকা আর দ্রুত, কম RAM-এর PC-তেও চলার মতো করে বানানো।
- **Offline ও private।** যা লেখেন তা আপনার PC-তেই থাকে, কোথাও পাঠানো হয় না, account লাগে না।

## Layout

| Layout | কার জন্য |
|---|---|
| **Avro Phonetic** | English অক্ষরে বাংলা শব্দের উচ্চারণ লিখলেই বাংলা — `amar` লিখলে **আমার**। বেশিরভাগ মানুষের জন্য সহজ শুরু। |
| **Khipro** | দ্রুত fixed layout, অভ্যস্ত হলে গতি বেশি। |
| **National** | জাতীয় fixed layout। |
| **Probhat** | প্রভাত fixed layout। |
| **English** | সাধারণ English লেখা, Top Bar-এ লাল **English** দেখায়। |

উদাহরণ: Avro-তে `amar sOnar bangla ami tOmay valObasi` লিখলে হয় **আমার সোনার বাংলা আমি তোমায় ভালোবাসি**।

Layout বদলানো যায় Top Bar থেকে, tray menu থেকে, কিংবা shortcut `Ctrl + Alt + B` দিয়ে বাংলা/English বদলে।

## Theme ও UI/UX

সুবর্ণের চেহারা একটাই design system থেকে আসে — সব window-তে একই রঙ, একই spacing, একই গোল corner, লাল-সবুজ স logo সব জায়গায়।

<p align="center">
  <img src="docs/assets/suborno-ui-design-concept.jpg" alt="সুবর্ণ UI design concept — Light, Dark ও Green theme-এ compact Top Bar ও on-screen keyboard" width="720" />
</p>

<p align="center"><em>Design concept: Light, Dark ও Green theme-এ Top Bar ও on-screen keyboard। এটি নকশার ছবি, আসল app-এর screenshot নয়।</em></p>

### তিনটি theme

| Theme | কেমন |
|---|---|
| **Light** | সাদা পটভূমি, পরিষ্কার কালো লেখা, দিনের আলোয় আরাম। |
| **Dark** | গাঢ় পটভূমি, চোখে কম চাপ, রাতে লেখার জন্য। |
| **Green** | সুবর্ণের নিজের পরিচয় — গাঢ় সবুজে সাদা লেখা, লাল accent। |

আগের অনেক theme বাদ দিয়ে শুধু এই তিনটিই রাখা হয়েছে, যাতে বাছাই সহজ হয় আর প্রতিটা theme যত্নে ঠিক থাকে।

### Top Bar

পর্দার উপরে ছোট্ট compact বার — বামে লাল-সবুজ **স** logo, পাশে এখনকার layout-এর নাম, তারপর Settings-এর gear আর close। খালি জায়গা নেই, বাড়তি লেখা নেই। English থাকলে শুধু লাল **English**। Layout-এর নামে click করলেই menu খোলে।

### Layout Menu

Avro, Khipro, National, Probhat, English — যেটা চলছে তার পাশে tick। নিচে Keyboard Layout Editor, যেখানে নিজের মতো করে key সাজানো যায়।

### Candidate suggestion

লিখতে লিখতে শব্দের পরামর্শ আসে লেখার ঠিক নিচে, **নিচে নিচে তালিকা** হয়ে, নম্বরসহ — আমার, আমাকে, আমাদের। হালকা animation-এ আসে, লেখার সঙ্গে সঙ্গে সরে, যেটা বাছা তার highlight স্পষ্ট। Number key চেপে বা click করে বাছা যায়।

### On-screen keyboard (OSK)

পর্দায় ভেসে থাকা keyboard, আসল keyboard-এর মতোই key সাজানো। উপরে বড় **ENG / বাংলা** pill, প্রতিটা key-তে মাঝখানে বড় English অক্ষর আর কোণে ছোট লাল বাংলা অক্ষর। Key গুলো চওড়া, গোল corner, নরম ছায়া — click করলেই লেখা হয়।

### Settings

একই পরিচিত tab কাঠামো — General, Interface, Topbar, Input। Card-এর ভেতর পরিষ্কার option, checkbox-এর বদলে toggle switch, theme বাছাই এক জায়গায়। কোনো লেখা কাটে না, primary বোতাম স্পষ্ট।

### Welcome ও About

প্রথমবার খুললে লাল-সবুজ আবহে **সুবর্ণ** আর slogan — *ভাষা আমার অধিকার, লেখা আমার শক্তি*। About-এ version ও licence-এর তথ্য।

### Accessibility

সব theme-এ লেখা আর পটভূমির contrast WCAG AA মানে যাচাই করা, keyboard focus স্পষ্ট, icon বোতামে নাম আছে যাতে screen reader পড়তে পারে।

## Install

> ⚠️ এখনো public download নেই — **শীঘ্রই আসছে**। Release এলে এখানে download link ও checksum যোগ হবে।

Release এলে install হবে এমন সহজ:

1. Installer চালান।
2. Next → Next → Install → Finish।
3. Top Bar থেকে পছন্দের layout বাছুন, যেমন Avro।
4. যেকোনো app-এ বাংলা লিখুন।

আলাদা করে ভাষা-সেটিং বদলাতে হয় না, Bengali language pack লাগে না, English keyboard সরাতে হয় না।

Uninstall করলে software মুছে যাবে, কিন্তু আপনার settings ও শেখা শব্দ থেকে যাবে, যাতে আবার install করলে আগের মতোই পান। সব মুছতে চাইলে uninstall-এর সময় সেই option বাছা যাবে।

ততদিন developer-রা source থেকে build করতে পারেন, নিচে [Build & Test](#build--test) দেখুন।

## কীভাবে ব্যবহার করবেন

1. **Layout বাছুন একবার।** Top Bar-এ Avro বাছলে সব app-এ Avro-ই থাকবে।
2. **লিখুন উচ্চারণে।** Avro-তে `ami banglay gan gai` লিখলেই বাংলা হবে।
3. **পরামর্শ বাছুন।** Candidate তালিকা থেকে number key বা click।
4. **English দরকার হলে** Top Bar থেকে English, অথবা `Ctrl + Alt + B`, অথবা `Win + Space`। আবার বাংলায় ফিরতেও একই পথ।
5. **Theme বদলান** Settings থেকে — Light, Dark বা Green।
6. **পর্দার keyboard** দরকার হলে Top Bar/tray থেকে on-screen keyboard খুলুন।

## সমস্যা হলে কী করবেন

| সমস্যা | কী করবেন |
|---|---|
| বাংলা না হয়ে English অক্ষর আসছে | Top Bar দেখুন English আছে কিনা। Avro বাছুন, তারপর লিখুন। |
| এক app-এ বাংলা, আরেকটায় English | এটা হওয়ার কথা নয় — একবার Avro বেছে সব app-এ দেখুন। তবু হলে versionসহ issue খুলুন, কোন app-এ হলো লিখে দিন। |
| Top Bar দেখা যাচ্ছে না | Tray icon থেকে Top Bar দেখানোর option চালু করুন, Settings-এ Topbar tab দেখুন। |
| Candidate আসছে না | Settings-এ suggestion চালু আছে কিনা দেখুন। |
| লেখা ধীর মনে হচ্ছে | Theme বদলে দেখুন, অন্য ভারী app বন্ধ করে দেখুন। তবু হলে PC-র RAM ও Windows versionসহ issue খুলুন। |
| Uninstall-এর পরও কিছু রয়ে গেছে | PC একবার restart করে দেখুন। Settings ও শেখা শব্দ ইচ্ছা করেই রাখা হয়, সব মুছতে চাইলে uninstall-এর delete-all option ব্যবহার করুন। |

আরও বিস্তারিত: [Troubleshooting](docs/TROUBLESHOOTING.md)।

## সাধারণ প্রশ্ন (FAQ)

**সুবর্ণ কি ফ্রি?**
হ্যাঁ, সম্পূর্ণ ফ্রি ও open source, GPL-3.0-or-later licence-এ।

**কোন Windows-এ চলবে?**
Windows 10 ও 11, 64-bit। কম RAM-এর পুরোনো PC-র কথা ভেবেই হালকা করে বানানো।

**Bengali language pack লাগবে?**
না। Windows-এর ভাষা English থাকলেও বাংলা লেখা যাবে।

**আমার লেখা কি কোথাও পাঠানো হয়?**
না। সবকিছু আপনার PC-তেই হয়, internet লাগে না, account লাগে না।

**কোন layout দিয়ে শুরু করব?**
Avro Phonetic। উচ্চারণে লিখলেই বাংলা, শিখতে সবচেয়ে সহজ।

**App বদলালে কি আবার layout বাছতে হবে?**
না, সেটাই সুবর্ণের মূল কথা — একবার বাছলে সব app-এ একই layout।

**Download কবে পাব?**
শীঘ্রই। Release publish হলে এই README-তেই link আসবে। এখনো তারিখ দেওয়া হচ্ছে না, কারণ প্রমাণ ছাড়া কথা দেওয়া এই প্রকল্পের নিয়ম নয়।

## Privacy

- লেখা, শেখা শব্দ, settings — সব আপনার PC-তে।
- কোনো telemetry, account বা cloud sync বাধ্যতামূলক নয়।
- Password লেখার জায়গায় শেখা বন্ধ থাকে।
- Uninstall-এ settings রাখা বা সব মোছা, সিদ্ধান্ত আপনার।

## অগ্রগতি (সৎ অবস্থা)

| বিষয় | অবস্থা |
|---|---|
| মূল engine ও layout | ✅ তৈরি, differential test-এ যাচাইকৃত |
| CI | ✅ Windows ও Linux-এ স্বয়ংক্রিয় test চলমান |
| সব app-এ এক layout | 🟡 CI-তে প্রমাণ আছে, আসল PC-তে শেষ যাচাই চলমান |
| নতুন UI/UX design system | 🟡 Design তৈরি, আসল app-এ বসানো চলমান |
| Public release | ⛔ এখনো হয়নি — download শীঘ্রই |

Green CI মানেই কাজ শেষ নয় — আসল PC-তে সাধারণ মানুষের মতো ব্যবহার করে প্রমাণ মিললেই release।

## Architecture (developer-দের জন্য)

- `src/core/` — portable C++23 engine: phonetic transliteration, fixed layout, composition, বাংলা Unicode processing। Windows header নেই।
- `src/platform/windows/` — TSF/COM, candidate window, language bar।
- `apps/desktop/` — `Suborno.exe` host: Top Bar, tray, Settings, on-screen keyboard, layout editor, About, Welcome।
- `resources/` — dictionary, layout data, font, icon।
- `tests/` — unit, differential/golden ও Windows E2E test।
- `installer/windows/` — Inno Setup x64 installer।
- `docs/` — architecture, building, layout, installation, testing, licence।

নিয়ম: শুধু C++23, global hook/driver/background service নয়, Bengali language pack বাধ্যতামূলক নয়, push-এর আগে local format/lint/build/test ১০০%।

## Build & Test

### Portable engine (Linux)

প্রয়োজন: CMake 3.25+, C++23 GCC/Clang, Ninja।

```sh
cmake --preset linux-tests-release
cmake --build --preset linux-tests-release --parallel
ctest --preset linux-tests-release --output-on-failure
```

### Windows x64

প্রয়োজন: Windows 10/11 x64, Visual Studio Build Tools (MSVC C++23 + Windows SDK), CMake 3.25+, Ninja, Inno Setup 6।

```bat
scripts\build_windows.bat
scripts\build_installer.bat
```

ফল: `Suborno.exe`, TSF DLL (`SubornoIME.dll`) ও `dist\installer\Suborno-Setup-x64.exe`। আলাদা runtime install লাগে না।

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Build instructions](docs/BUILDING.md)
- [Keyboard layouts ও shortcuts](docs/KEYBOARD_LAYOUTS.md)
- [Installation](docs/INSTALLATION.md) ও [uninstallation](docs/UNINSTALLATION.md)
- [Testing ও verification](docs/TESTING.md)
- [Troubleshooting](docs/TROUBLESHOOTING.md)
- [Licence ও attribution](docs/LICENSE_COMPLIANCE.md)
- [Release process](docs/RELEASE_PROCESS.md)

## অবদান (Contribution)

অবদান স্বাগত — bug report, test, documentation, code, সবই। শুরু করার আগে [CONTRIBUTING.md](CONTRIBUTING.md) পড়ুন।

মূল নিয়মগুলো: প্রমাণ ছাড়া PASS দাবি নয়, test দুর্বল করে green নয়, অন্যের code/data licence ছাড়া copy নয়, আর ব্যবহারকারীর অভিজ্ঞতাই শেষ কথা — একবার select, সব app-এ বাংলা।

## Licence

সুবর্ণ **GPL-3.0-or-later** licence-এ বিতরণ করা হয়। দেখুন [LICENSE](LICENSE) ও [third-party notices](docs/THIRD_PARTY_NOTICES.md)। Font-এর attribution সংশ্লিষ্ট notice ফাইলে রাখা হয়েছে।

---

<p align="center"><strong>ভাষা আমার অধিকার, লেখা আমার শক্তি</strong></p>
