# 05 — Build System Audit

## বর্তমান

- Root [CMakeLists.txt](../../CMakeLists.txt): C++23 engine, tests, Windows TSF DLL ও Win32 host; target-based, static CRT policy, optional ASan/UBSan ও coverage.
- [CMakePresets.json](../../CMakePresets.json): Windows Ninja Debug/Release, Linux Makefiles Release; CI আবার আলাদা Ninja command চালায়।
- `tests/CMakeLists.txt`: আলাদা standalone project—root CTest-এ অন্তর্ভুক্ত নয়।
- [BornoTSF.vcxproj](../../BornoTSF.vcxproj) / `.slnx`: legacy native TSF, source list ও Boost include root; CMake source set নয়।
- [BornoLite.vbproj](../../BornoLite.vbproj) / `.sln`: legacy .NET Framework 4.5.2 app; native solution reference নেই।
- `.bat` scripts CMake/VS environment ও Inno Setup package চালায়।

## Findings

1. `CMakePresets.json` schema version 6, কিন্তু root minimum 3.24; schema v6 CMake 3.25 থেকে। **P1; verified.**
2. Linux preset generator Makefiles, CI Ninja; test presets নেই। **P2; verified.**
3. Legacy `.vcxproj` C++23 হলেও `BOOST_ROOT` চায়; Debug/Win32 `/MDd`, Debug/x64 `/MTd`, ফলে CRT policy target/config অনুযায়ী আলাদা। **P1; config inspection verified, Windows build Not Verified.**
4. `.slnx` x64/x86 বলে; project configurations Win32/x64. **P2; verified, IDE mapping Not Verified.**
5. Root CMake Linux-এ engine/tests build করে; Windows-only targets Linux থেকে যাচাই হয় না। **Verified by target guards.**
6. Current CI Windows `windows-latest` runner এবং `windows-2022` E2E; mutable runner/tool versions exact pin නොවේ. **Verified.**

## Proposed

CMake 3.25 baseline (preset schema-aligned), root presets configure/build/test, Ninja everywhere, `BUILD_TESTING` standard, CMake targets directory-local. `cmake --workflow` optional. Managed app থাকলে Windows CI-তে explicit `dotnet build/test`; CMake থেকে VB source compile নয়।

