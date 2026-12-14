# Technology পরিবর্তন

## গৃহীত

- **C++23**: Portable engine এবং CMake native targets-এর standard। GCC 13.3.0 ও Clang 18.1.3 দিয়ে Linux compile/test হয়েছে।
- **CMake 3.25 minimum** এবং **Presets schema v6**: schema/version mismatch দূর করে। Linux ও Windows x64, Debug ও Release preset সংজ্ঞায়িত।
- **Ninja**: presets এবং CI-তে generator; বর্তমান development container-এ executable অনুপস্থিত থাকায় preset execution করা যায়নি।
- **Target-based CMake**: engine, TSF support/DLL, app, unit tests ও portable layout tests পৃথক target।
- **CTest**: root suite-এ engine unit/golden tests এবং Khipro/phonetic layout regression অন্তর্ভুক্ত।
- **ASan + UBSan / GCC coverage flags**: opt-in compiler-specific target options; Windows/MSVC-তে এগুলো বাধ্যতামূলক নয়।
- **GitHub Actions**: বিদ্যমান Linux/Windows pipeline-এর paths ও root CTest invocation নতুন layout-এ সংশোধিত; workflow remote-এ trigger হয়নি।

## যোগ করা হয়নি

- GoogleTest/Catch2, Google Benchmark, Conan/vcpkg, Doxygen ও C++ modules যোগ হয়নি। Existing test harness যথেষ্ট এবং এখনো package dependency নেই।
- TSan যোগ হয়নি; বর্তমান code review-এ এটির জন্য প্রয়োজন প্রতিষ্ঠিত নয়।
- VB.NET stack migrate করা হয়নি। Legacy project-টি .NET Framework 4.5.2 target করে বলে supported .NET migration আলাদা compatibility ও UI/COM interop সিদ্ধান্ত দাবি করে।
- কোনো Windows SDK version, new NuGet/native dependency, compiler toolset pin বা plugin framework এই পরিবর্তনে বাধ্যতামূলক করা হয়নি।

## Tooling validation

Container-এ CMake 3.28.3, GCC 13.3.0, Clang 18.1.3 ও Unix Makefiles পাওয়া গেছে। Ninja, `clang-format`, `clang-tidy`, `gcovr`, Doxygen এবং `actionlint` পাওয়া যায়নি। অনুপস্থিত toolchain-এর ফলাফলকে সফল বা ব্যর্থ lint/security gate বলা হয়নি।
