# 02 — Folder Structure Audit

> **Archive নোট (২২ ডিসেম্বর ২০২৬):** এই নথি ১৪ ডিসেম্বর ২০২৬-এর audit snapshot। তখনকার tree-তে থাকা legacy প্রকল্প ও নামের উল্লেখ ঐতিহাসিক evidence হিসেবে রাখা হয়েছে; বর্তমান পণ্য **Suborno IME**, এবং এই উল্লেখগুলো বর্তমান architecture, কোডের উৎস বা attribution-এর দাবি নয়। নির্দিষ্ট file path/script নাম যাচাইযোগ্যতার জন্য অপরিবর্তিত; বাধ্যতামূলক license/attribution নথি এই হালনাগাদে ছোঁয়া হয়নি।

| বর্তমান path | বর্তমান কাজ / evidence | সিদ্ধান্ত |
|---|---|---|
| `src/engine/` | Portable Unicode, transliteration, dictionary, layout ও IME state; CMake `suborno_engine` target | Canonical engine; নতুন top-level `engine/`-এ স্থানান্তর |
| `src/tsf/` | COM server, TSF sinks, Registry/settings, profile activation ও candidate UI | Windows adapter; `platform/windows/tsf/`-এ স্থানান্তর |
| `src/app/` | Native Win32 tray/host, settings/OSK/layout/about windows | `apps/suborno/`-এ স্থানান্তর |
| `core/`, `composition/`, `display/`, `infra/` | legacy `.vcxproj`-এর source groups; internal relative includes আছে | **এখন move/remove নয়**; legacy project-এ freeze, আলাদা migration gate |
| `layoutParsers/`, `storage/` | legacy parser, Boost headers, dictionary/Registry code ও Khipro MIM engine | legacy tree; CMake engine-এর সঙ্গে সমতুল্য ধরে নেওয়া যাবে না |
| `tests/` | custom C++ suite, Windows tests ও আলাদা layout CMake project | root CTest-এ একীভূত; portable layout suite থাকবে |
| `assets/` | বর্তমান runtime dictionary/layout/font/icons | canonical assets |
| `Resources/`, `My Project/` | VB WinForms resources/generated settings | VB app retire না হওয়া পর্যন্ত legacy-তে রাখা |
| `installer/windows/` | Inno Setup current Suborno install/stage paths | আপাতত রাখা; rename-এর প্রয়োজন নেই |
| `scripts/`, `.github/workflows/` | native build, installer, E2E ও CI | current paths বজায়, relocated sources follow করবে |
| `docs/` | product/build/license/release guides; কিছু version/path drift আছে | audit ও implementation reports যোগ; existing guides update |
| `build/`, `dist/` | generated build/staging; `.gitignore`-এ ignored | source tree নয় |

## Duplicate / compatibility evidence

SHA-256 দিয়ে দেখা হয়েছে: `assets/entries/ac.json` == `assets/dictionaries/ac.json`; legacy `layoutParsers/khipro-port/bn-khipro.mim` == `assets/layouts/bn-khipro.mim`। Legacy scripts প্রথম path জোড়া ব্যবহার করে, current packaging দ্বিতীয় জোড়া। References migrate না হওয়া পর্যন্ত উভয় copy থাকবে।

`LICENSE` এবং `LICENSE.md` byte-identical নয়—আইনি যাচাই ছাড়া merge/delete নয়। Root `BornoTSF.*`, `resource.h`, `Register.cpp`, `DllMain.cpp`, `.bat` এবং VB files legacy project-এর অংশ।

## Proposed action

শুধু canonical CMake source-কে `engine/`, `platform/windows/tsf/`, `apps/suborno/`-এ স্থানান্তর করা হবে। Legacy tree-এর risky moves deferred; report-এ migration requirements থাকবে। **Priority P1; CMake path change risk medium; legacy move risk high.**

