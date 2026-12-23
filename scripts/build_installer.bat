@echo off
rem SPDX-FileCopyrightText: 2026 Suborno IME Authors
rem SPDX-License-Identifier: GPL-3.0-or-later
setlocal enabledelayedexpansion

echo =======================================================
echo   Suborno IME - Inno Setup Installer Build
echo =======================================================

where ISCC.exe >nul 2>&1
if errorlevel 1 goto missing_iscc

echo Using Inno Setup Compiler from PATH
call "%~dp0build_windows.bat"
if errorlevel 1 exit /b 1

if not exist "dist\installer" mkdir "dist\installer"
ISCC.exe /DStagingDir="..\..\dist\staging-x64" /DOutputDir="..\..\dist\installer" "installer\windows\suborno_installer.iss"
if errorlevel 1 (
    echo [ERROR] ISCC compilation failed.
    exit /b 1
)

echo.
echo [SUCCESS] Built dist\installer\Suborno-Setup-x64.exe
certutil -hashfile "dist\installer\Suborno-Setup-x64.exe" SHA256
exit /b 0

:missing_iscc
echo [ERROR] ISCC.exe (Inno Setup 6 Compiler) not found in PATH.
exit /b 1
