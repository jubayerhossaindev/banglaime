@echo off
setlocal enabledelayedexpansion

echo =======================================================
echo   Suborno IME - Inno Setup Installer Build
echo =======================================================

set ISCC_EXE=
if exist "%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" (
    set "ISCC_EXE=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
) else if exist "%ProgramFiles%\Inno Setup 6\ISCC.exe" (
    set "ISCC_EXE=%ProgramFiles%\Inno Setup 6\ISCC.exe"
) else (
    for /f "delims=" %%i in ('where ISCC.exe 2^>nul') do set "ISCC_EXE=%%i"
)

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
