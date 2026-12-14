@echo off
setlocal enabledelayedexpansion

echo =======================================================
echo   Suborno IME - Inno Setup Installer Build
echo =======================================================

set ISCC_EXE=
for /f "delims=" %%i in ('where ISCC.exe 2^>nul') do if not defined ISCC_EXE set "ISCC_EXE=%%i"
if not defined ISCC_EXE set "ISCC_EXE=C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
if not exist "%ISCC_EXE%" set "ISCC_EXE="

if "%ISCC_EXE%"=="" (
    echo [ERROR] ISCC.exe (Inno Setup 6 Compiler) not found.
    exit /b 1
)

echo Using Inno Setup Compiler: "%ISCC_EXE%"
call "%~dp0build_windows.bat"
if errorlevel 1 exit /b 1

if not exist "dist\installer" mkdir "dist\installer"
"%ISCC_EXE%" /DStagingDir="..\..\dist\staging-x64" /DOutputDir="..\..\dist\installer" "installer\windows\suborno_installer.iss"
if errorlevel 1 (
    echo [ERROR] ISCC compilation failed.
    exit /b 1
)

echo.
echo [SUCCESS] Built dist\installer\Suborno-Setup-x64.exe
certutil -hashfile "dist\installer\Suborno-Setup-x64.exe" SHA256
exit /b 0
