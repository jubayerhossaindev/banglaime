# Suborno IME Release Process

This document defines the release procedure for the x64 Windows package Suborno-Setup-x64.exe. The current project target is 0.1.0 (owner decision 2026-12-26; single source src/core/common/SubornoVersion.h). A version number in the source tree does not mean a release has been published.

## 1. Version consistency

Before preparing a release, verify that these sources agree:

- Root CMakeLists.txt project version.
- cmake/Version.cmake version variables.
- src/platform/windows/tsf/Define.h version macros.
- src/platform/windows/tsf/SubornoTSF.rc and apps/desktop/SubornoApp.rc file/product version resources.
- apps/installer/InstallerEngine.h product version and SubornoSetup.rc.in file version.
- CHANGELOG.md release notes.

The installed TSF DLL is SubornoIME.dll (no version in the filename, by owner decision 2026-12-23); upgrades delete any older versioned DLL (e.g. a versioned legacy DLL name) via the cleanup helper before re-registering COM. Keep the installer AppId stable across upgrades. Do not change the AppId to resolve an upgrade problem.

## 2. Source, license and packaging review

- Review the exact merge commit on main; do not publish from an unmerged feature branch.
- Confirm GPL-3.0-or-later licensing and the third-party notices in docs/THIRD_PARTY_NOTICES.md and docs/FONT_LICENSES.md.
- Check that pinned upstream parsers are test-only and are not linked into production targets.
- Check that the staged package contains only required x64 binaries, runtime assets, documentation and license files.
- Confirm that the MSVC runtime is statically linked and that no separate Visual C++ Redistributable is required.
- Confirm that no Bengali Windows language pack or extra Bengali Windows language is installed by the package.

## 3. Required CI evidence

The release candidate must pass the required checks for the exact candidate commit:

1. Formatting and static analysis.
2. Linux C++23 build and all configured CTest tests.
3. Windows x64 MSVC build and CTest.
4. Windows x64 Clang build and CTest.
5. Security workflow and CodeQL.
6. No-en-US-prerequisite install/uninstall tests (missing en-US, missing standard US keyboard).
7. x64 COM export and single-profile registration/activation checks (legacy GUIDs absent).
8. Installer compilation without warnings.
9. Fresh-install, upgrade/reinstall and uninstall tests.
10. Real Bengali typing E2E for all four user-facing layouts, including the actual Top Bar selection path.
11. User-data preservation and TSF/COM cleanup verification.

Any required FAIL, BLOCKED, SKIPPED, or UNVERIFIED gate must be resolved or explicitly reviewed before release approval. A passing run for an earlier commit is not evidence for the current candidate.

## 4. Local Windows verification

On a Windows 10/11 x64 build machine with Visual Studio Build Tools, Windows SDK, CMake and Ninja:

    scripts\build_windows.bat
    powershell -ExecutionPolicy Bypass -File scripts\build_installer.ps1
    certutil -hashfile dist\installer\Suborno-Setup-x64.exe SHA256

Record the actual compiler/toolchain versions, CTest results, installer build output, and SHA-256 hash. Never invent or reuse a checksum from a different installer build.

## 5. TSF language and layout acceptance

Suborno registers exactly one TSF profile, `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}`, under the **Bangla (Bangladesh)** identity (LANGID `0x0845`). Before release, verify:

- Installation succeeds with no en-US entry and no standard US keyboard in the user language list, without modifying that list.
- Only the single profile GUID (`...E501`) registers and activates under 0x0845; legacy GUIDs `...E502`-`...E505` are absent after fresh install, upgrade, and uninstall.
- The Top Bar and tray menu can select Avro, Khipro, National and Probhat (registry `CurrentLayout`), hiding the language bar indicator is an optional Settings opt-in, off by default (previous values saved once and restored on untick/uninstall; taskbar disappearance not guaranteed without real-PC proof), and per-app foreground activation types Bangla in a newly focused app without layout re-selection.
- No Bengali Windows language or language pack is installed.
- Switching the active layout and typing into the supported applications works as documented.

Do not introduce the old 0x0845 profile identity or require Win + Space for Suborno layout switching.

## 6. Installer lifecycle and user-data protection

Use clean Windows test accounts/VMs to verify fresh installation, in-place upgrade, reinstall, silent operation, and uninstall. Verify locked-DLL behavior. The installer must never force-close unrelated programs or block upgrade on a mapped DLL; old files are renamed aside. Uninstall renames the already-unregistered TSF DLL to a unique `*.dll.delete-<random>` name, deletes it immediately when possible, and otherwise queues only that unique name for deletion at the next restart, so reinstalling without a restart is safe; CI must verify the original DLL name is gone, the `PendingFileRenameOperations` entry targets only the renamed leftover, and COM/profile removal succeeded.

The elevated machine-wide uninstaller must preserve per-user preferences, custom dictionaries and AppData. It removes only the `SubornoIME` Run value when it exactly matches this installation's `Suborno.exe --tray` command; values for other installations and unrelated startup programs must remain unchanged. Verify COM/TSF registrations are removed and application files are cleaned up.

## 7. Release publication

The GitHub Actions workflow .github/workflows/release.yml runs on tags matching `v*` or manual dispatch. It builds and tests the Windows package, packages the full custom native installer and verifies its embedded payload, generates SHA256SUMS.txt and an SPDX SBOM, uploads the release artifact, and publishes a GitHub Release for a `v*` tag.

Only create the release tag after all required evidence has been reviewed. The published release must include the x64 installer, checksum file, SBOM, release notes, and links to the exact source commit. Authenticode signing must be reported as pending unless a trusted publisher certificate and timestamp have actually been applied and verified.
