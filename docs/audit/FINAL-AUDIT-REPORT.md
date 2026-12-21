# Final Architecture & Technology Audit

> **Archive নোট (২২ ডিসেম্বর ২০২৬):** এই নথি ১৪ ডিসেম্বর ২০২৬-এর audit snapshot। তখনকার tree-তে থাকা legacy প্রকল্প ও নামের উল্লেখ ঐতিহাসিক evidence হিসেবে রাখা হয়েছে; বর্তমান পণ্য **Suborno IME**, এবং এই উল্লেখগুলো বর্তমান architecture, কোডের উৎস বা attribution-এর দাবি নয়। নির্দিষ্ট file path/script নাম যাচাইযোগ্যতার জন্য অপরিবর্তিত; বাধ্যতামূলক license/attribution নথি এই হালনাগাদে ছোঁয়া হয়নি।

**Project:** Suborno IME (audit snapshot-এ legacy `BornoLite`/`BornoTSF` প্রকল্পসহ তখনকার tree)  
**Audit date:** 14 December 2026  
**Overall health:** **AMBER — viable C++23 foundation, but parallel legacy stacks and unverified Windows/managed paths prevent a clean production-ready claim.**

> **Scope and timing:** This report records the repository state observed before the architecture migration in this same work. Findings and paths below are a dated audit snapshot, not a claim that the post-audit migration has been revalidated. Implemented changes and their separate verification status are recorded in `docs/implementation/`.

## Executive summary

The current CMake tree already separates a portable C++23 engine, Windows TSF COM DLL and native Win32 host. That is the right foundation. The largest structural risk is not a lack of modern folder names: it is that the checkout also contains an independent legacy native TSF Visual Studio source tree and a VB.NET Framework 4.5.2 WinForms UI. The two native TSF paths compile different sources and use different packaging/registration conventions. The legacy VB project references a `libcpphonetic.dll` absent from the source inventory. These should be preserved until owners choose the supported product and feature parity is established.

Recommended architecture is a **modular monolith** with selective Clean/Hexagonal boundaries: portable engine; Windows TSF adapter; native host; one CMake target graph; one release/installer pipeline. Keep C++23 and use supported MSVC for Windows; Clang for portable analysis. No plugin ABI, microservices, modules or new dependency manager is justified today.

## Priority findings

| ID | Finding / evidence | Priority | Risk / action |
|---|---|---:|---|
| A1 | At the audit snapshot, the current `src/` product and root legacy source tree both implemented TSF; `.vcxproj` owned `core/composition/display/infra/storage/layoutParsers`, while CMake owned `src/tsf`. | P1 | High; name source-of-truth, preserve legacy until parity/Windows build confirmed |
| A2 | VB targets .NET Framework 4.5.2 (retired 2022) and references missing `libcpphonetic.dll`. | P1 | High; verify license/binary/runtime, then retire or separately migrate to supported .NET |
| A3 | CMake minimum 3.24 conflicts with CMakePresets schema v6 (introduced 3.25). | P1 | Low; align minimum and preset metadata |
| A4 | Legacy registration scripts elevate and copy DLL into system directories; uninstaller deletes user and machine data. | P1 | High; migrate users to current installer; preserve data; do not run as canonical deploy path |
| A5 | Legacy dependencies include unpinned Boost.Regex; `LICENSE` and `LICENSE.md` differ; duplicate dictionary/MIM have old consumers. | P1/P2 | Medium; license/dependency/provenance check; consolidate only after references migrate |
| A6 | CI has useful Linux sanitizer/coverage and Windows TSF/installer/E2E breadth, but no managed build, clang-tidy/format or compiler matrix. | P2 | Medium; add targeted gates and pin toolchain/actions |
| A7 | Performance timing assertion is inside correctness suite; a concurrent ASan run failed only the 500 μs timing bound. | P2 | Low; isolate benchmark from deterministic test |
| A8 | Docs/toolchain drift: legacy `.vcxproj` says C++23/v145 while older audit/docs cite C++17 or VS2022/v143. | P2 | Medium; document tested version and refresh references |

## Selected design and technology

- Modular monolith, engine → platform adapters → app; TSF is an OS-loaded COM adapter.
- C++23; latest audited stable tool releases: CMake 4.5.1, Ninja 1.13.2, LLVM 23.1.7, GoogleTest 1.18.0, Google Benchmark 1.10.0.
- Windows SDK 10.0.28000 stable. Visual Studio Stable 18.13.0 as of 8 Dec 2026; validate C++23 and the `v145` setting on Windows CI.
- .NET 10 LTS preferred if VB remains; .NET 11 is current STS. Neither makes a legacy binary dependency/license issue disappear.
- No package manager until external dependency exists; then pin one manager and baseline. ASan/UBSan on portable engine; TSan only if measured concurrency needs it.
- Folder target in [proposed structure](12-proposed-folder-structure.md); source migration in [roadmap](13-implementation-roadmap.md).

## Verification limits

At audit time, recursive inventory found 218 non-build files, 113 tracked + 105 untracked. Prior Linux evidence: Release and direct tests passed, portable layouts 2/2, coverage CTest passed; ASan had 23/24 due timing bound, with no memory finding. Earlier GitHub run 49281838462 passed on commit 521c2e3, not the current dirty snapshot. Windows/MSVC/SDK, legacy VCX/VB builds, COM runtime, installer, managed/native integration and signing are **Not Verified** for the current state.

The audit itself does not claim per-line review of all 218 files or security certification. Findings cite inspected project/source/build references; remaining validation is explicitly in roadmap.

