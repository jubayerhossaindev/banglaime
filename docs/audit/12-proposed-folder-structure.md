# 12 — Proposed Folder Structure

> **Status:** This was the target design at audit time. The portable engine, app, TSF sources, and portable layout test CMake project have since been migrated in the isolated implementation worktree; see `docs/implementation/folder-migration.md` for the actual scope and deferred legacy folders.

```text
apps/
  suborno/                 # Win32 host sources/resources
engine/
  CMakeLists.txt
  include/suborno/engine/  # target's stable header boundary
  src/                     # portable implementation
platform/
  windows/
    tsf/                   # COM server, TSF sinks, profile/registration
      CMakeLists.txt
    common/                # shared Registry/settings helpers only if truly shared
tests/
  CMakeLists.txt           # root CTest integration
  portable-layout/         # independent engine-port tests/fixtures if useful
  windows/                 # TSF-specific test executables
assets/
  dictionaries/ layouts/ fonts/ image/
installer/windows/
docs/
  audit/                   # this report
  implementation/          # actual change/test report
scripts/
cmake/                     # shared project helpers if target count justifies it
legacy/
  README.md                # future isolated legacy trees, after safe path migration
```

## Implementation scope / actions

- `src/engine` → `engine/`; public include path becomes `engine/include/suborno/engine` only where API boundary is useful.
- `src/tsf` → `platform/windows/tsf`; update resource icon relative paths and all test/build/docs references.
- `src/app` → `apps/suborno`; keep `.rc`, manifest and application resources target-local.
- `tests` stays top-level; move standalone parser suite to `tests/portable-layout` and include it in root CTest while retaining an independent configure path if CI needs one.
- `assets`, `installer`, `docs`, `scripts` remain because names already communicate purpose and are used by release scripts.
- Old root `core/`, `composition/`, `display/`, `infra/`, `storage/`, `layoutParsers/`, VB files, `Resources/`, `.vcxproj/.slnx/.vbproj/.sln` are **not** moved in first safe migration: paths are consumed by legacy project/resource/scripts and cannot be Windows-tested here. Mark/track as legacy in roadmap; move only with a tested project-root/path conversion.
- `build/` and `dist/` remain generated/ignored; no `modules/`, `third_party/`, `benchmarks/`, `public/` or `tools/` folder until a concrete need exists.

## Migration risk

Engine path changes: medium (includes, test fixtures, coverage filter). TSF/app moves: medium-high (resource compiler paths, Windows-only compile/link/COM). Legacy relocation: high and deferred. **No runtime file or registration identifier changes planned.**

