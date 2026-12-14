# 04 — Technology Stack Review

**তথ্য-তারিখ: ১৪ ডিসেম্বর ২০২৬।** Rolling stable pages বদলাতে পারে; release pipeline-এ version pin/update policy রাখুন।

| প্রযুক্তি | যাচাইকৃত/প্রস্তাবিত সিদ্ধান্ত |
|---|---|
| C++ | C++23 রাখুন। C++26-এ এখন upgrade নয়; compiler/library support ও shipped API benefit আগে প্রমাণ করতে হবে। |
| Visual Studio/MSVC | Microsoft release history-তে Stable 18.13.0 (8 Dec 2026); release build-এ stable supported MSVC, CI-তে toolset assert করুন। Project `.vcxproj` `v145`, docs VS2022 বলে—একটি tested policy বেছে নিতে হবে। |
| Windows SDK | 10.0.28000 stable, docs-এ supported; compile SDK latest হলেও `_WIN32_WINNT`/installer minimum ও runtime API compatibility আলাদা যাচাই। |
| CMake | 4.5.1 stable (19 Nov 2026); presets schema 6 হলে minimum 3.25। বর্তমান CMake `3.24` minimum অসামঞ্জস্য। |
| Ninja | 1.13.2 stable (20 Nov 2025); Windows Ninja preset ও Linux CI-তেও একই generator ব্যবহার করুন। |
| Clang/format/tidy | LLVM 23.1.7 (2 Dec 2026); portable engine check, formatting ও static analysis-এ উপযুক্ত; Windows TSF shipping compiler হিসেবে MSVC রাখুন। |
| GoogleTest / Catch2 | GoogleTest 1.18.0 (10 Aug 2026) অথবা Catch2—দুটির একটি; বর্তমান custom harness ছোট, প্রথমে migrate করার বাধ্যবাধকতা নেই। প্রয়োজন হলে GoogleTest standard choice. |
| Google Benchmark | 1.10.0 (14 Oct 2026); optional benchmark target, correctness test-এর timing assertion নয়। |
| Dependency manager | বর্তমান CMake engine-এ third-party dependency দরকার নেই। Future deps এলে vcpkg manifest + pinned baseline (অথবা Conan 2, একটিই) ব্যবহার। |
| .NET | .NET 11 current STS; .NET 10 LTS-ও supported, দুটির বর্তমান EOS Nov 2028. Legacy .NET Framework 4.5.2 retired 2022. VB WinForms রাখলে conservative LTS `net10.0-windows` migration যাচাই করুন। |
| Sanitizers | GCC/Clang engine-এ ASan+UBSan; TSan কেবল বাস্তব concurrent portable code-এর জন্য Linux. TSAN MSVC/Windows TSF-এ ধরে নেবেন না। |
| Documentation | Markdown architecture/reference যথেষ্ট; public C++ API বাড়লে Doxygen stable release pin করে CI docs job. Doxygen latest patch এই audit-এ যাচাই করা হয়নি। |

Sources: [VS 2026 release history](https://learn.microsoft.com/en-us/visualstudio/releases/2026/release-history), [Windows SDK](https://learn.microsoft.com/en-us/windows/apps/windows-sdk/), [CMake v4.5.1](https://github.com/Kitware/CMake/releases/tag/v4.5.1), [Ninja](https://github.com/ninja-build/ninja/releases/tag/v1.13.2), [LLVM](https://github.com/llvm/llvm-project/releases/tag/llvmorg-23.1.7), [GoogleTest](https://github.com/google/googletest/releases/tag/v1.18.0), [Benchmark](https://github.com/google/benchmark/releases/tag/v1.10.0), [.NET support](https://dotnet.microsoft.com/en-us/platform/support/policy/dotnet-core), [.NET Framework lifecycle](https://learn.microsoft.com/en-us/lifecycle/products/microsoft-net-framework), [CMake preset schema](https://cmake.org/cmake/help/v3.25/manual/cmake-presets.7.html).

**Compatibility status:** Linux GCC 13.3 + CMake 3.28.3 local engine build evidence আছে; VS 18.13 + SDK 28000 with current relocated tree **Not Verified** (Windows host অনুপস্থিত)।

