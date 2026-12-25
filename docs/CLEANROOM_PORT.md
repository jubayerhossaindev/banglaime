# Clean-room port — নিজস্ব মালিকানার পথ

লক্ষ্য: BornoTSF-derived অংশগুলো ১:১ আচরণে নিজস্ব কোডে পুনর্লিখন, কোনো
feature delete না করে। প্রতিটি ধাপে আচরণ spec আগে, বাস্তবায়ন পরে;
differential/CI প্রমাণ ছাড়া কোনো অংশ বদলি নয়। বদলি শেষ হওয়া ফাইল থেকে
derived attribution সরবে; বাকি অংশে GPL-3.0-or-later attribution থাকবে
যতক্ষণ সেই কোড আছে।

## পদ্ধতি (প্রতিটি ধাপে)

1. Spec লেখক মূল ফাইল ও caller পড়ে শুধু বাইরে থেকে পর্যবেক্ষণযোগ্য আচরণ
   লেখেন — code, comment বা বাস্তবায়ন কৌশল নয়।
2. বাস্তবায়নকারী শুধু spec ও Microsoft-এর প্রকাশিত নথি থেকে নতুন কোড
   লেখেন; মূল ফাইল বা reference repo দেখেন না।
3. Public API অপরিবর্তিত থাকে, তাই caller/feature অক্ষত।
4. যাচাই: wincheck (clang-cl + Windows SDK, /W4 /WX), Linux build + CTest,
   CI-র Windows E2E/UI audit। Engine অংশে differential corpus ০ mismatch।
5. ধাপ অনুযায়ী আলাদা PR; CI সবুজ ছাড়া merge নয়।

## ধাপ তালিকা

| ধাপ | অংশ | অবস্থা |
|---|---|---|
| ১ | `RegKey` (registry wrapper) + `DisplayAttribute` (TSF display attribute COM) | চলমান |
| ২ | `Private.h`, `Globals`, `DllMain`, `Server` (COM server কাঠামো) | বাকি |
| ৩ | `Register` (TSF profile registration) | বাকি |
| ৪ | `LanguageBar`, `CandidateWindow` | বাকি |
| ৫ | `SubornoTSF` মূল class (composition/key handling) | বাকি |
| ৬ | Engine: `Types`, `Dictionary`, `KhiproEngine` | বাকি |
| ৭ | Engine: `BornoPhonetic`, `AvroPhonetic`, `FixedLayouts` | বাকি |
| ৮ | `autocorrect.tsv` নিজস্ব/মুক্ত AutoCorrect শব্দতালিকা, icon/logo নিজস্ব | বাকি |
| ৯ | About/docs/installer attribution হালনাগাদ, test oracle golden corpus-এ বদলি | বাকি |

আকার: TSF + engine প্রায় পুরো codebase — সপ্তাহের কাজ, ধাপে ধাপে।

## File-by-file হিসাব (১০০%, কিছু বাদ নয়)

মোট 62 ফাইল, 12215 লাইন (main `7346d53` অনুযায়ী)। ধাপ ১-এ পুনর্লিখিত: ৪ ফাইল, 398 লাইন মূল। প্রতিটি ধাপ শেষে এই তালিকা হালনাগাদ হবে।

| ফাইল | শ্রেণি | লাইন | অবস্থা |
|---|---|---:|---|
| `README.md` | doc উল্লেখ | 341 | বাকি |
| `apps/desktop/AboutWindow.cpp` | derived code | 705 | বাকি |
| `apps/desktop/SubornoApp.rc` | resource/build | 40 | বাকি |
| `docs/ARCHITECTURE.md` | doc উল্লেখ | 56 | বাকি |
| `docs/BUILDING.md` | doc উল্লেখ | 72 | বাকি |
| `docs/IMPLEMENTATION_PLAN.md` | doc উল্লেখ | 29 | বাকি |
| `docs/INSTALLATION.md` | doc উল্লেখ | 54 | বাকি |
| `docs/LICENSE_COMPLIANCE.md` | doc উল্লেখ | 35 | বাকি |
| `docs/RELEASE_PROCESS.md` | doc উল্লেখ | 77 | বাকি |
| `docs/TEST_PLAN.md` | doc উল্লেখ | 79 | বাকি |
| `docs/TROUBLESHOOTING.md` | doc উল্লেখ | 46 | বাকি |
| `docs/UNINSTALLATION.md` | doc উল্লেখ | 49 | বাকি |
| `docs/audit/01-project-overview.md` | doc উল্লেখ | 24 | বাকি |
| `docs/audit/02-folder-structure-audit.md` | doc উল্লেখ | 27 | বাকি |
| `docs/audit/03-architecture-review.md` | doc উল্লেখ | 26 | বাকি |
| `docs/audit/05-build-system-audit.md` | doc উল্লেখ | 24 | বাকি |
| `docs/audit/09-security-reliability-audit.md` | doc উল্লেখ | 19 | বাকি |
| `docs/audit/11-proposed-architecture.md` | doc উল্লেখ | 33 | বাকি |
| `docs/audit/FINAL-AUDIT-REPORT.md` | doc উল্লেখ | 42 | বাকি |
| `docs/audit/README.md` | doc উল্লেখ | 30 | বাকি |
| `docs/implementation/folder-migration.md` | doc উল্লেখ | 30 | বাকি |
| installer (deleted; full custom native engine in apps/installer) | resource/build | - | সম্পন্ন |
| `src/core/common/Types.h` | derived code | 325 | বাকি |
| `src/core/layouts/FixedLayouts.cpp` | derived code | 381 | বাকি |
| `src/core/layouts/FixedLayouts.h` | derived code | 23 | বাকি |
| `src/core/phonetic/AvroPhonetic.h` | derived code | 27 | বাকি |
| `src/core/phonetic/BornoPhonetic.cpp` | derived code | 450 | বাকি |
| `src/core/phonetic/BornoPhonetic.h` | derived code | 49 | বাকি |
| `src/core/phonetic/Dictionary.cpp` | derived code | 256 | বাকি |
| `src/core/phonetic/Dictionary.h` | derived code | 43 | বাকি |
| `src/core/phonetic/KhiproEngine.cpp` | derived code | 568 | বাকি |
| `src/core/phonetic/KhiproEngine.h` | derived code | 117 | বাকি |
| `src/installer/SubornoTsfCleanup.cpp` | derived code | 714 | বাকি |
| `src/platform/windows/CMakeLists.txt` | resource/build | 11 | বাকি |
| `src/platform/windows/registry/RegKey.cpp` | derived code | 115 | ✅ ধাপ ১-এ পুনর্লিখিত |
| `src/platform/windows/registry/RegKey.h` | derived code | 44 | ✅ ধাপ ১-এ পুনর্লিখিত |
| `src/platform/windows/tsf/CMakeLists.txt` | resource/build | 110 | বাকি |
| `src/platform/windows/tsf/DllMain.cpp` | derived code | 24 | বাকি |
| `src/platform/windows/tsf/Globals.cpp` | derived code | 230 | বাকি |
| `src/platform/windows/tsf/Globals.h` | derived code | 56 | বাকি |
| `src/platform/windows/tsf/Private.h` | derived code | 23 | বাকি |
| `src/platform/windows/tsf/Register.cpp` | derived code | 377 | বাকি |
| `src/platform/windows/tsf/Server.cpp` | derived code | 145 | বাকি |
| `src/platform/windows/tsf/SubornoTSF.cpp` | derived code | 1726 | বাকি |
| `src/platform/windows/tsf/SubornoTSF.def` | resource/build | 6 | বাকি |
| `src/platform/windows/tsf/SubornoTSF.h` | derived code | 191 | বাকি |
| `src/platform/windows/tsf/SubornoTSF.rc` | resource/build | 44 | বাকি |
| `src/platform/windows/tsf/display/CandidateWindow.cpp` | derived code | 517 | বাকি |
| `src/platform/windows/tsf/display/CandidateWindow.h` | derived code | 86 | বাকি |
| `src/platform/windows/tsf/display/DisplayAttribute.cpp` | derived code | 181 | ✅ ধাপ ১-এ পুনর্লিখিত |
| `src/platform/windows/tsf/display/DisplayAttribute.h` | derived code | 58 | ✅ ধাপ ১-এ পুনর্লিখিত |
| `src/platform/windows/tsf/languagebar/LanguageBar.cpp` | derived code | 288 | বাকি |
| `src/platform/windows/tsf/languagebar/LanguageBar.h` | derived code | 51 | বাকি |
| `tests/unit/layouts/test_fixed_layouts_upstream_differential.cpp` | test oracle | 454 | বাকি |
| `tests/unit/phonetic/test_avro_upstream_differential.cpp` | test oracle | 116 | বাকি |
| `tests/unit/phonetic/test_borno_phonetic.cpp` | test oracle | 295 | বাকি |
| `tests/unit/phonetic/test_borno_upstream_differential.cpp` | test oracle | 84 | বাকি |
| `tests/unit/phonetic/test_khipro_upstream_differential.cpp` | test oracle | 80 | বাকি |
| `tests/upstream_reference/BornoPhonetic.hpp` | test oracle | 606 | বাকি |
| `tests/windows/windows_tsf_dll_lock_holder.cpp` | test oracle | 98 | বাকি |
| `tests/windows/windows_tsf_input_smoke.cpp` | test oracle | 446 | বাকি |
| `tests/windows/windows_tsf_profile_activate.cpp` | test oracle | 181 | বাকি |
