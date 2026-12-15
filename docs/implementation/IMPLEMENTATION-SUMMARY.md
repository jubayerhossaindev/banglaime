# বাস্তবায়ন সারাংশ

## উদ্দেশ্য

Audit-এ সুপারিশ করা নিরাপদ, সীমিত architecture migration বাস্তবায়ন করা হয়েছে। লক্ষ্য ছিল C++23-এর বর্তমান canonical product-কে পরিচ্ছন্ন target-ভিত্তিক CMake organization-এ নেওয়া, legacy project-গুলোর অযাচাইকৃত runtime/resource পথ অক্ষত রাখা এবং portable test suites-কে এক জায়গা থেকে চালানো।

## বাস্তবায়িত পরিবর্তন

- Portable engine `src/engine/` থেকে `engine/include/suborno/engine/` ও `engine/src/`-এ স্থানান্তর।
- Native Win32 host `src/app/` থেকে `apps/desktop/`-এ স্থানান্তর।
- বর্তমান TSF COM implementation `src/tsf/` থেকে `platform/windows/tsf/`-এ স্থানান্তর।
- Portable layout regression project `tests/portable-layout/`-এ স্থানান্তর এবং root CTest-এ অন্তর্ভুক্ত।
- Root CMake-কে `engine/`, `layouts/`, `platform/windows/tsf/`, `apps/desktop/` ও `tests/`-এর target-local CMake files দিয়ে সংগঠিত।
- Legacy parser, shared storage/display/core, এবং Visual Studio source references-কে প্রদত্ত `layouts/`, `infrastructure/`, `platform/windows/tsf/` ও `resources/` structure-এ স্থানান্তর; MSBuild, VB resource, RC, installer ও staging path-গুলো সমন্বয়।
- CMake 3.25+ / Presets schema v6, Ninja generator এবং Linux/Windows Debug/Release preset যোগ।
- CI, direct test script এবং user-facing build/contribution/release/testing documentation নতুন source path-এ হালনাগাদ।

## ইচ্ছাকৃতভাবে অপরিবর্তিত

VB.NET app, পুরোনো `.vcxproj`/solution, এবং legacy TSF implementation-গুলোর runtime parity এখনো Windows-এ যাচাই হয়নি। VB project-এর মূল source files root-এ রাখা হয়েছে; shared legacy implementation-গুলো নতুন target tree-তে সরানো হলেও Windows/MSBuild build সফল না হওয়া পর্যন্ত migration-টি verified নয়।

## ফলাফল ও সীমা

GCC Debug/Release, Clang Debug, ASan/UBSan, `BUILD_TESTING=OFF` production configuration এবং direct test script সফল। বিস্তারিত [build verification](build-verification.md) ও [testing results](testing-results.md)-এ রয়েছে।

Windows TSF/COM, Windows SDK resource compilation, installer, VB.NET build/runtime, Windows CI job ও `.exe` উৎপাদন এই Linux পরিবেশে **Not Verified**। Ninja অনুপস্থিত থাকায় exact Ninja presets চালানো যায়নি; একই CMake target graph Unix Makefiles generator দিয়ে যাচাই করা হয়েছে।

এই কাজটি isolated branch/worktree-তে হয়েছে: `/workspaces/codespaces-blank/banglaime-implementation`, branch `audit/architecture-modernization`। মূল shared checkout-এ পরিবর্তন কপি বা merge করা হয়নি।
