# Architecture পরিবর্তন

## নির্বাচিত কাঠামো

Project-টি **Modular Monolith**, যার portable engine-এ Clean/Hexagonal boundary রাখা হয়েছে। TSF হলো Windows platform adapter; Win32 host আলাদা application target। Runtime component-গুলো একই process বা deployment model-এ অপ্রয়োজনীয়ভাবে ভাগ করা হয়নি।

## Dependency দিক

```text
apps/desktop ───────────────┐
layouts ────────────────────┤
infrastructure ────────────┤
platform/windows/tsf ───────┼──> suborno_engine
tests ──────────────────────┘
```

- `engine/`: Windows API-নিরপেক্ষ typing, Unicode, dictionary ও layout/composition logic; public header boundary `engine/include/suborno/engine/`।
- `platform/windows/tsf/`: COM/TSF DLL এবং platform-specific settings/profile integration; engine-এর public API ব্যবহার করে।
- `apps/desktop/`: native Win32 tray/settings host; engine ও TSF shared support target link করে।
- `layouts/`: legacy keyboard and phonetic parsers; product CMake and legacy MSBuild paths point to this shared source set.
- `infrastructure/`: legacy core, display, and storage implementation, isolated from the current TSF adapter under `platform/windows/tsf/`.
- `tests/`: portable engine ও layout regression executable; platform test tools Windows-only build condition-এ।
- `cmake/ProjectOptions.cmake`: common warnings, sanitizer এবং coverage configuration।

## Build boundary

Root `CMakeLists.txt` language standard, CTest এবং top-level target graph সংজ্ঞায়িত করে। প্রত্যেক module নিজস্ব `CMakeLists.txt`-এ source list ও target dependencies রাখে। Native product-এর একটিই canonical CMake source graph। Legacy Visual Studio ও VB.NET project আলাদা রয়ে গেছে; এদের CMake-এ পুনরায় যুক্ত করা হয়নি।

## সামঞ্জস্য রক্ষা

TSF CLSID, পাঁচটি profile GUID, registry path, installer identity এবং user-facing runtime asset layout পরিবর্তন করা হয়নি। `.rc`-এর relocated icon paths সংশোধন হয়েছে। Windows runtime আচরণ এই পরিবেশে যাচাই করা সম্ভব হয়নি; এই IDs ও deployment behavior Windows CI-তে পুনরায় যাচাই করা আবশ্যক।

## ইচ্ছাকৃতভাবে বাদ

Plugin ABI, C++ modules, microservices, dependency manager, GoogleTest/Catch2/Benchmark এবং interface-only wrapper library যোগ করা হয়নি: বর্তমান code/dependency graph-এ এগুলোর জন্য প্রমাণিত প্রয়োজন নেই। Project-এর বর্তমান নিজস্ব test harness বজায় আছে।
