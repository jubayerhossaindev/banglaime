# 13 — Implementation Roadmap

| Phase | Action | Priority | Risk | Exit criteria |
|---|---|---:|---:|---|
| 0 | Snapshot all tracked/untracked state; document product identities and legacy ownership | P0 | Low | Original checkout untouched; no asset/registration IDs lost |
| 1 | Save audit reports; decide canonical CMake product vs legacy project support | P0 | Low | Findings have location, evidence and Not Verified labels |
| 2 | Relocate current CMake-only engine, TSF and app targets; update all includes/resources/scripts/docs | P1 | Medium-high | Linux engine plus Windows CI build succeeds; no source duplication |
| 3 | CMake presets/min-version align; modular CMake targets; unified CTest incl portable regressions | P1 | Medium | Configure/build/test presets work on Linux + MSVC |
| 4 | Add format/static-analysis configs; run on canonical sources; fix only new issues | P2 | Medium | CI gates pass and warnings remain enabled |
| 5 | Decide managed app: port parity into native UI or migrate separately to .NET 10 LTS | P1 | High | Missing `libcpphonetic.dll` resolved/license-cleared or app retired with feature parity |
| 6 | Legacy directory relocation or retirement | P2 | High | References/resource/installer/Registry/users validated on Windows before move |
| 7 | Reproducible releases: pin Actions, toolchain/SDK/Inno, artifact hash/signing/provenance | P2 | Medium | clean-run binary and installer checksums captured |

## Hard release gates

- Do not change CLSID/profile GUIDs/AppId, HKCU paths, language profile behavior or user data cleanup without an explicit migration plan.
- Do not delete duplicate dictionaries/MIM or old source files until old batch scripts, `.vcxproj`, VB `.resx` and install paths no longer reference them.
- Windows Debug/Release, COM registration/rollback, app E2E, installer and uninstall must pass before calling a Windows-only move verified.
- If the build requires unavailable proprietary/untracked binary, mark **Not Verified** rather than silently replacing it.

