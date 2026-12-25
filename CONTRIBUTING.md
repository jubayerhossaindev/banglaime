# Contributing to Suborno IME

Thank you for contributing to **Suborno IME**. All contributions must preserve compatibility with native Windows TSF/COM, C++23 portability for `engine/`, and the project's **GNU GPL v3.0 or later** (`GPL-3.0-or-later`) license.

## Contribution Rules

1. **License & SPDX Headers** (REUSE 3.3):
   <!-- REUSE-IgnoreStart -->
   - Every new own C++, header, `.rc`, `.iss`, build, script, or config
     file must carry both tags in its comment syntax, e.g. in C++:
     `// SPDX-FileCopyrightText: 2026 Suborno IME Authors` and
     `// SPDX-License-Identifier: GPL-3.0-or-later`
     (use `;` in `.iss`/`.def`, `#` in CMake/YAML/shell, `rem` in `.bat`).
   <!-- REUSE-IgnoreEnd -->
   - Files that cannot carry a comment (Markdown, JSON, binary, data
     tables) and third-party files are annotated in `REUSE.toml`
     instead; never edit a third-party file just to add a header.
   - `LICENSES/` contains verbatim license texts only; human-readable
     notices go in `docs/THIRD_PARTY_NOTICES.md` / `docs/FONT_LICENSES.md`.
   - Never strip upstream copyright notices or third-party attributions (see `docs/LICENSE_COMPLIANCE.md` for the full attribution list).
   - Verify with `reuse lint` before pushing; it must report compliant.
2. **Engine Separation**:
   - Keep `engine/` 100% portable C++23 with zero `<windows.h>` includes so unit and golden-corpus tests compile and run cleanly on both Windows MSVC and Linux `g++`/`clang++`.
   - Put TSF/COM code in `platform/windows/tsf/` and host UI code in `apps/desktop/`.
3. **No Web/Script Runtimes**:
   - Do not introduce Node.js, Electron, WebView2, Python, or `.NET` runtime dependencies into Suborno IME binaries or the Windows installer.
4. **Tests Required**:
   - Any layout rule change, bug fix, or `ImeEngine` edit must include regression tests in `tests/` and pass `bash scripts/run_tests.sh` (and `ctest` on Windows).
5. **Truthful Verification**:
   - Never claim a Windows TSF or native installer test passed unless it was actually executed on a Windows x64 environment.

## Workflow

1. Fork or branch from `main`.
2. Make focused changes in `engine/`, `layouts/`, `platform/windows/tsf/`, `apps/desktop/`, `resources/`, `tests/`, or `installer/windows/`.
3. Run the C++23 test suite:

   ```bash
   bash scripts/run_tests.sh
   ```

4. On Windows x64, also run:

   ```bat
   scripts\build_windows.bat
   powershell -ExecutionPolicy Bypass -File scripts\build_installer.ps1
   ```

5. Document user-visible changes in `CHANGELOG.md`.
