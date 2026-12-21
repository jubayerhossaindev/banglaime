# Contributing to Suborno IME

Thank you for contributing to **Suborno IME**. All contributions must preserve compatibility with native Windows TSF/COM, C++23 portability for `engine/`, and the project's **GNU GPL v3.0 or later** (`GPL-3.0-or-later`) license.

## Contribution Rules

1. **License & SPDX Headers**:
   - Every new C++, header, `.rc`, `.iss`, or build file must carry:
     `// SPDX-License-Identifier: GPL-3.0-or-later` (or `; SPDX-License-Identifier: GPL-3.0-or-later` in `.iss`).
   - Never strip upstream copyright notices or third-party attributions (see `docs/LICENSE_COMPLIANCE.md` for the full attribution list).
2. **Engine Separation**:
   - Keep `engine/` 100% portable C++23 with zero `<windows.h>` includes so unit and golden-corpus tests compile and run cleanly on both Windows MSVC and Linux `g++`/`clang++`.
   - Put TSF/COM code in `platform/windows/tsf/` and host UI code in `apps/desktop/`.
3. **No Web/Script Runtimes**:
   - Do not introduce Node.js, Electron, WebView2, Python, or `.NET` runtime dependencies into Suborno IME binaries or the Windows installer.
4. **Tests Required**:
   - Any layout rule change, bug fix, or `ImeEngine` edit must include regression tests in `tests/` and pass `bash scripts/run_tests.sh` (and `ctest` on Windows).
5. **Truthful Verification**:
   - Never claim a Windows TSF or Inno Setup test passed unless it was actually executed on a Windows x64 environment.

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
   scripts\build_installer.bat
   ```
5. Document user-visible changes in `CHANGELOG.md`.
