# 07 — Code Quality Audit

## Verified strengths

- Portable engine আলাদা target; C++23 feature target; GCC/MSVC warning-as-error options.
- Dictionary JSON parser-এ control/escape/surrogate validation ও atomic replacement regression tests আছে (বর্তমান local diff).
- `ClampSettings` invalid layout/style values normalize করে; tests cover fallback.
- TSF registration/profile activation, COM exports, no-global-keyboard-hook, installer prerequisites এবং real typing-এর জন্য Windows CI coverage আছে।

## Findings

1. Legacy native C++ ও current CMake C++ একই feature area duplicate করে; `DictionaryLoader`/`RegKey`/layout responsibilities বিভক্ত। **P1; source tree/project references verified.**
2. App includes TSF internal headers/source paths (`../tsf/...`) এবং app compiles selected TSF files; dependency boundary tight. **P2; include/CMake lists verified.**
3. Legacy `.vcxproj` warning levels `/W3`/`/W4`, `TreatWarningAsError=false` in some configs; canonical CMake Windows targets `/W4 /WX`. **P2; config verified.**
4. `.clang-format`, `.clang-tidy`, `.editorconfig` নেই; local `clang-format`, `clang-tidy`, Doxygen unavailable. **Verified by file/tool inventory.**
5. `docs/UPSTREAM_AUDIT.md` says legacy VCX uses C++17, but current untracked `.vcxproj` explicitly says `stdcpp23`; changelog includes old C++20 terminology. **P2; evidence mismatch.**
6. Code-level full per-line audit, Windows analyzer and VB warnings are not completed; no broad correctness/security claim. **Not Verified.**

## Recommendation

One canonical CMake graph, narrow public engine headers, localized OS adapters, warnings-as-errors in supported builds, clang-format/clang-tidy CI, and direct regression tests. Keep legacy source preserved until Windows parity comparison; don't bulk-rename or suppress warnings to force a green build.

