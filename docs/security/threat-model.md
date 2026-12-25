# Suborno Threat Model

**Status:** Initial architecture-level model; not a penetration test or complete code audit.

## Scope and trust boundaries

The current product graph contains a portable C++23 engine, a Windows TSF in-process COM DLL, a native Win32 tray/settings host, user-scoped registry settings, local dictionary/layout assets, and an installer that deploys/registers the TSF server. The legacy VB.NET and Visual Studio source trees remain separate and are not covered by the current CMake build.

| Asset / boundary | Security property |
|---|---|
| Keystrokes and composed text in host applications | Confidentiality; no unexpected persistence or telemetry |
| Dictionary/layout/config input | Bounded parsing and predictable failure on malformed content |
| TSF DLL and COM registration | Integrity, correct architecture, safe COM lifetime and registration scope |
| User settings and custom dictionaries | User-scope access, compatibility, preservation on uninstall |
| Installer and release binaries | Provenance, integrity, least privilege and rollback behavior |

## Threats and current controls

| Threat | Existing evidence/control | Residual risk / required validation |
|---|---|---|
| Malformed UTF-8/UTF-16 or arbitrary input reaches conversion/composition | Unicode conversion and malformed JSON regression coverage; opt-in Clang libFuzzer target exercises Unicode, dictionary, phonetic and composition entry points | Fuzz smoke is not exhaustive; run longer fuzz campaigns, retain crash cases, and test Windows TSF boundary inputs |
| Malformed or oversized dictionary content causes invalid state or resource exhaustion | Dictionary JSON parser rejects malformed syntax; fuzz input is capped at 64 KiB | Production asset loading limits and all filesystem error paths need Windows validation |
| Native engine gains an accidental COM/Win32 dependency | Root CTest architecture test scans engine headers/sources for Windows, COM, TSF and platform include paths | It checks includes, not every possible indirect dependency or linker symbol |
| COM registration or installer upgrade leaves a broken service | Existing Windows integration workflow tests exports, failure-injection/unregister retry, installation and typing on Windows runners | This migration has not run that workflow; verify clean install, upgrade, rollback and uninstall after merge |
| Legacy scripts elevate and manipulate system directories or delete data | Audit identified legacy self-elevating registration/unregistration scripts; current custom native setup is the intended deployment path | Keep legacy scripts out of release instructions and migrate users before retiring them |
| Typed text leaks through diagnostics/logging | Treat typed text as sensitive by default; no new logging/telemetry was introduced in this work | Existing application logging/data flow was not exhaustively audited; verify crash reports and logs never capture text |
| Dependency or build supply-chain compromise | Current CMake product has no new third-party dependency from this change | Legacy Boost/managed binary provenance, action pinning, SBOM, vulnerability scans and signing remain outstanding |

## Security requirements

1. Never include typed text or personal dictionary contents in default logs, crash reports, or CI artifacts.
2. Keep parsing and conversion failures explicit; cap external input and avoid success-shaped fallback for malformed persisted data.
3. Keep the portable engine independent of Win32/COM and preserve least-scope registration/user-data behavior.
4. Treat installers, registration scripts, DLL exports and registry changes as security-sensitive; test failure and rollback paths on Windows.
5. Add external dependencies only with version/baseline, license, provenance and vulnerability review.

## Verification state

The local Clang 18.1.3 ASan/UBSan libFuzzer smoke run completed 1,000 inputs without a sanitizer finding. GCC/Clang portable test suites and the engine-boundary CTest pass. Windows COM/TSF, installer, registry permissions, code signing, dependency scanning, SBOM generation, and complete logging review are **Not Verified**.
