# 14 — Engineering Scorecard

**Scoring date:** 2026-12-14  
**Scale:** 0 = absent; 5 = partial implementation with meaningful evidence; 10 = complete, repeatable evidence for the production target. Scores describe the current isolated tree, not the desired state. Windows-only items are capped where current Windows validation is unavailable.

| Category | Score | Evidence and remaining gap |
|---|---:|---|
| Modern C++23 | 8/10 | Root target requires C++23; GCC 13.3 and Clang 18.1.3 builds/tests pass. MSVC current-tree verification is pending. |
| Software architecture | 8/10 | Modular monolith, public portable engine boundary, Windows adapter/app targets, automated engine include-boundary CTest. Legacy parallel tree remains. |
| Folder structure | 8/10 | Canonical engine/app/TSF/test paths are separated. Legacy VB.NET and VS trees are intentionally retained. |
| Code quality | 7/10 | GCC/Clang warning-as-error builds and tests pass. clang-tidy, cppcheck and complete manual source review remain. |
| Native Windows engineering | 4/10 | Native host and Win32 resources exist; the migrated tree has not been compiled/run with Windows SDK. |
| TSF / COM | 4/10 | TSF server, exports and prior integration tests exist; current migration has no Windows-run evidence. |
| Bengali composition | 7/10 | Borno/Avro/Khipro/fixed layouts and golden/regression cases pass; full rule specification and compatibility corpus are incomplete. |
| Unicode correctness | 7/10 | UTF-8/16/32 conversion, Bengali grapheme handling, malformed cases and deterministic scalar round-trip property pass. Unicode version/normalization policy is not fully specified. |
| Performance | 5/10 | Current test reports timing samples; no stable baseline, Google Benchmark suite, startup/memory budget or regression gate. |
| Security | 5/10 | Initial threat model, malformed-input tests, ASan/UBSan fuzz smoke and engine boundary test exist. Windows review, signing, SBOM and dependency scanning are missing. |
| Reliability | 6/10 | Portable CTest and sanitizer suites pass; Windows lifecycle/upgrade/rollback evidence remains pending. |
| Testing | 8/10 | 25 engine cases, layout regressions, architecture test, GCC/Clang builds and sanitizer/coverage tests. TSF integration isn't locally validated. |
| Fuzz testing | 5/10 | Clang 18 libFuzzer completed 1,000 seed-guided smoke runs with ASan/UBSan and no finding. Long-duration campaigns, corpus retention and CI execution are pending. |
| Build engineering | 7/10 | Target-based CMake, schema-v6 presets, C++23 and production test-off build. Ninja preset execution and Windows configurations remain unverified locally. |
| CI/CD | 7/10 | Existing Linux and Windows workflows updated; local tests pass. Remote workflow was not triggered for this branch. |
| Dependency management | 5/10 | Current CMake product adds no third-party dependency. No vcpkg baseline/SBOM; legacy Boost and managed binary provenance still need review. |
| Maintainability | 7/10 | Source ownership and CMake targets are clearer; formatting/analyzer gates and legacy-tree ownership remain open. |
| Scalability | 6/10 | New keyboard/layout support fits existing engine/asset model. No plugin ABI is justified; deeper domain/API contracts are not yet documented. |
| Documentation | 8/10 | Bangla audit and implementation reports, architecture, security model and ADRs exist. API/Doxygen and validated release support matrix remain. |
| Release engineering | 5/10 | Existing Inno pipeline and Windows workflow provide a basis. Current installer build, signed artifact and `.exe` are not verified/generated. |

## Interpretation

No 10/10 score is claimed. Release readiness is gated by MSVC/Clang-cl builds, actual TSF/COM and supported-Windows testing, installer validation, dependency/license provenance, and signed/reproducible artifacts. See [final audit](FINAL-AUDIT-REPORT.md) and [final implementation report](../implementation/FINAL-IMPLEMENTATION-REPORT.md).
