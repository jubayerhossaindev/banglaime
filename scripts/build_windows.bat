@echo off
setlocal enabledelayedexpansion
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Copyright (C) Jubayer Hossain

echo =======================================================
echo   Suborno IME - Windows x64 Release Build ^& Staging
echo =======================================================

where cmake >nul 2>&1
if errorlevel 1 (
    echo [ERROR] cmake not found in PATH.
    exit /b 1
)

where cl >nul 2>&1
if errorlevel 1 (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if exist "!VSWHERE!" (
        for /f "usebackq tokens=*" %%i in (`"!VSWHERE!" -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
            if exist "%%i\VC\Auxiliary\Build\vcvars64.bat" (
                call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
            )
        )
    )
)
where cl >nul 2>&1
if errorlevel 1 (
    echo [ERROR] MSVC x64 compiler ^(cl.exe^) not found. Run from x64 Native Tools Command Prompt or install Visual Studio Build Tools.
    exit /b 1
)

rem Always start from a clean CMake cache so a previous /MD build cannot leak into this /MT build.
cmake --fresh --preset windows-x64-release
if errorlevel 1 (
    echo [ERROR] CMake configure failed.
    exit /b 1
)

cmake --build --preset windows-x64-release
if errorlevel 1 (
    echo [ERROR] Build failed.
    exit /b 1
)

ctest --test-dir build\windows-msvc-release --output-on-failure
if errorlevel 1 (
    echo [ERROR] Automated tests failed.
    exit /b 1
)

set STAGING=dist\staging-x64
if exist "%STAGING%" rmdir /s /q "%STAGING%"
mkdir "%STAGING%\assets\dictionaries"
mkdir "%STAGING%\assets\suggestion"
mkdir "%STAGING%\assets\layouts"
mkdir "%STAGING%\assets\icons"
mkdir "%STAGING%\assets\fonts"
mkdir "%STAGING%\docs"

copy /y "build\windows-msvc-release\Suborno.exe" "%STAGING%\Suborno.exe" >nul
if errorlevel 1 exit /b 1
copy /y "build\windows-msvc-release\SubornoIME.dll" "%STAGING%\SubornoIME.dll" >nul
if errorlevel 1 exit /b 1
copy /y "build\windows-msvc-release\SubornoTsfCleanup.exe" "%STAGING%\SubornoTsfCleanup.exe" >nul
if errorlevel 1 exit /b 1
copy /y "build\windows-msvc-release\tests\suborno_tsf_profile_activate.exe" "%STAGING%\SubornoTsfProfileActivate.exe" >nul
if errorlevel 1 exit /b 1
copy /y "build\windows-msvc-release\tests\suborno_tsf_dll_lock_holder.exe" "%STAGING%\SubornoTsfDllLockHolder.exe" >nul
if errorlevel 1 exit /b 1
copy /y "LICENSE" "%STAGING%\LICENSE" >nul
if errorlevel 1 exit /b 1
copy /y "docs\KEYBOARD_LAYOUTS.md" "%STAGING%\docs\KEYBOARD_LAYOUTS.md" >nul
if errorlevel 1 exit /b 1
copy /y "docs\LICENSE_COMPLIANCE.md" "%STAGING%\docs\LICENSE_COMPLIANCE.md" >nul
if errorlevel 1 exit /b 1
copy /y "build\windows-msvc-release\generated\autocorrect.sbd" "%STAGING%\assets\dictionaries\autocorrect.sbd" >nul
if errorlevel 1 exit /b 1
copy /y "resources\dictionaries\ac.json" "%STAGING%\assets\dictionaries\ac.json" >nul
"build\windows-msvc-release\tests\suborno_pack_lexicon.exe" "resources\suggestion\lexicon.tsv" "%STAGING%\assets\suggestion\lexicon.pack"
if errorlevel 1 exit /b 1
copy /y "resources\suggestion\nextword.tsv" "%STAGING%\assets\suggestion\nextword.tsv" >nul
copy /y "resources\suggestion\provenance.json" "%STAGING%\assets\suggestion\provenance.json" >nul
if errorlevel 1 exit /b 1
copy /y "resources\layouts\phonetic\bn-khipro.mim" "%STAGING%\assets\layouts\bn-khipro.mim" >nul
if errorlevel 1 exit /b 1
copy /y "resources\fonts\NotoSansBengali.ttf" "%STAGING%\assets\fonts\NotoSansBengali.ttf" >nul
if errorlevel 1 exit /b 1
copy /y "resources\fonts\OFL.txt" "%STAGING%\assets\fonts\OFL.txt" >nul
if errorlevel 1 exit /b 1
copy /y "resources\icons\*.ico" "%STAGING%\assets\icons\" >nul
if errorlevel 1 exit /b 1
copy /y "build\windows-msvc-release\generated\suborno.ico" "%STAGING%\assets\icons\suborno.ico" >nul
if errorlevel 1 exit /b 1

where dumpbin >nul 2>&1
if errorlevel 1 (
    echo [ERROR] dumpbin.exe not found; static MSVC runtime dependency verification cannot run.
    exit /b 1
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "scripts\windows\verify_static_crt.ps1" -DumpBinPath "dumpbin.exe" -BinaryDirectory "%STAGING%"
if errorlevel 1 (
    echo [ERROR] Static MSVC runtime dependency verification failed.
    exit /b 1
)

echo [SUCCESS] Staged verified x64 Release artifacts in %STAGING%
exit /b 0
