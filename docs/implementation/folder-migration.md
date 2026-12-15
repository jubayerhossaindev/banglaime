# Folder Migration

## Completed source moves

| আগের অবস্থান | বর্তমান অবস্থান | পদক্ষেপ / দায়িত্ব |
|---|---|---|
| `src/engine/*.h` | `engine/include/suborno/engine/` | Public C++23 engine headers |
| `src/engine/*.cpp` | `engine/src/` | Portable engine implementation |
| `src/app/` | `apps/desktop/` | Native Win32 host, UI, manifest ও resources |
| `src/tsf/` | `platform/windows/tsf/` | Current product TSF COM adapter |
| `layoutParsers/Layouts/` | `layouts/keyboard/` | National and Probhat keyboard implementations |
| `layoutParsers/Transliterators/` | `layouts/phonetic/` | Legacy phonetic implementation |
| `layoutParsers/khipro-port/` | `layouts/khipro/` | Legacy MIM parser and rules |
| `core/`, `display/`, `storage/` | `infrastructure/{core,display,storage}/` | Retained legacy shared implementation |
| `infra/` | `platform/windows/tsf/infrastructure/` | Legacy TSF services and sinks |
| `infra/Compartment.*` | `platform/windows/tsf/infrastructure/LegacyCompartment.*` | Renamed to avoid collision with the current TSF `Compartment` |
| `composition/EditSession.*`, `KeyEventSink.cpp` | `platform/windows/tsf/composition/` | Legacy TSF composition code |
| Root legacy registration/resources | `platform/windows/tsf/registry/` and `platform/windows/tsf/` | Registration, module definition, resource script and header |
| `assets/` and `Resources/` | `resources/{dictionaries,entries,fonts,images,layouts}/` | Source resources; installer runtime paths intentionally remain `assets/` |
| `tests/khipro_port_tests.cpp` and related project | `tests/portable-layout/` | Standalone layout regression project |

The root CMake project owns the current engine, layouts, Windows TSF adapter, desktop app and tests. The legacy `BornoTSF.vcxproj` paths and filters were updated to refer to moved legacy files; `BornoLite.vbproj` and its `.resx` inputs were updated to use the relocated images/layouts. RC icon paths, installer icon, Windows staging source paths and registration-script resource paths were updated as well. No source file was deleted.

## Retained at repository root

The VB.NET source, `My Project/`, `BornoLite.vbproj`, solution files, and legacy registration scripts remain at the root because they are separate legacy build/deployment entry points and are not part of the current CMake product graph. They have not been ported into CMake or modernized. The old Visual Studio project and the VB.NET app require Windows/MSBuild validation; their compatibility after path changes is **Not Verified** on this Linux host.

## Verification gate

The C++ portable build and tests must be rerun after these moves. A Windows x64 check is still required for the legacy `.vcxproj`, VB.NET resources, RC compilation, TSF registration/typing, installer staging, and uninstall behavior. The source resource directory is `resources/`; deployed application data remains under `{app}\assets\` by design.
