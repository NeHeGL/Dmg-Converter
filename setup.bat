@echo off
rem DMG Converter: setup for Windows. Double-click for the menu, or name what you want: setup.bat app | build | shortcuts
rem It prepares what is needed the first time. The GitHub release is built with: setup.bat build
setlocal
cd /d "%~dp0"
set "DO=%~1"
if defined DO goto :go
echo.
echo   DMG Converter
echo.
echo     1. Start app
echo     2. Build .exe
echo     3. Add to Start menu and desktop
echo.
choice /c 123Q /n /m "  Pick a number, or Q to quit: "
if errorlevel 4 exit /b 0
if errorlevel 3 set "DO=shortcuts" & goto :go
if errorlevel 2 set "DO=build" & goto :go
if errorlevel 1 set "DO=app" & goto :go
:go
call :dispatch %2
set RC=%errorlevel%
rem a double-clicked window must not vanish before the problem can be read
if not "%RC%"=="0" if "%~1"=="" if not defined CI (
    echo.
    echo Something did not work. The messages above say why.
    pause
)
exit /b %RC%

:dispatch
set "DO=%DO:-=_%"
if /i "%DO%"=="app" goto :do_app
if /i "%DO%"=="build" goto :do_build
if /i "%DO%"=="shortcuts" goto :do_shortcuts
echo Use: setup.bat app | build | shortcuts
exit /b 2

:do_app
if not exist "DMG-Converter.exe" call :build
if not exist "DMG-Converter.exe" exit /b 1
start "" "DMG-Converter.exe"
exit /b 0

:do_build
call :build %1
set RC=%errorlevel%
if not defined CI pause
exit /b %RC%

:do_shortcuts
goto :shortcuts

:shortcuts
if not exist "DMG-Converter.exe" call :build
if not exist "DMG-Converter.exe" exit /b 1
set "TARGET=%~dp0DMG-Converter.exe"
set "ARGS="
powershell -NoProfile -Command "$w = New-Object -ComObject WScript.Shell; $to = if ($env:SETUP_SHORTCUT_DIR) { $env:SETUP_SHORTCUT_DIR } else { $null }; foreach ($p in 'Programs','Desktop') { $f = if ($to) { $to } else { [Environment]::GetFolderPath($p) }; $l = $w.CreateShortcut((Join-Path $f 'DMG Converter.lnk')); $l.TargetPath = $env:TARGET; $l.Arguments = $env:ARGS; $l.WorkingDirectory = (Get-Location).Path; $l.IconLocation = (Join-Path (Get-Location).Path 'icon.ico'); $l.Save() }; 'Shortcuts added: Start menu and desktop'"
if not defined CI pause
exit /b 0

rem ---- build the program ----
:build
:: setup.bat — Build DMG-Converter (Release, x64)
:: Requires: an MSVC toolchain (Visual Studio 2022 or just the Build Tools) with the
:: C++ workload, plus CMake 3.20+. If neither is found, this script offers to install
:: "Build Tools for Visual Studio 2022" (CLI-only, no IDE) via winget.

setlocal

:: Try to locate vswhere so we can find the VS install automatically
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo No MSVC toolchain found ^(vswhere.exe missing^).
    where winget >nul 2>&1
    if errorlevel 1 (
        echo ERROR: winget is not available either, so this can't be installed automatically.
        echo Install "Build Tools for Visual Studio 2022" manually from:
        echo   https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio-2022
        echo Select the "Desktop development with C++" workload, then re-run this script.
        exit /b 1
    )
    echo.
    set /p INSTALL_CONFIRM="Install 'Build Tools for Visual Studio 2022' now via winget? [~2-3GB download] (y/N): "
    if /i not "%INSTALL_CONFIRM%"=="y" (
        echo Aborting. Install it yourself, then re-run this script:
        echo   winget install --id Microsoft.VisualStudio.2022.BuildTools -e --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
        exit /b 1
    )
    winget install --id Microsoft.VisualStudio.2022.BuildTools -e --source winget --accept-package-agreements --accept-source-agreements --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
    if errorlevel 1 ( echo winget install failed. & exit /b 1 )
    if not exist "%VSWHERE%" (
        echo ERROR: Install finished but vswhere.exe still not found. Try a new terminal window and re-run.
        exit /b 1
    )
)

:: Find the VS install path
for /f "usebackq tokens=*" %%i in (
    `"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`
) do set "VS_PATH=%%i"

if "%VS_PATH%"=="" (
    echo ERROR: No Visual Studio installation with C++ tools found.
    exit /b 1
)

:: Bootstrap the VS environment (x64 native tools)
call "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1

:: CMake ships with the VS Build Tools/Visual Studio "C++ CMake tools" component but
:: isn't always on PATH outside a Developer Command Prompt - fall back to the copy
:: bundled under the VS install if the global "cmake" isn't found.
where cmake >nul 2>&1
if errorlevel 1 (
    set "CMAKE=%VS_PATH%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
) else (
    set "CMAKE=cmake"
)
if not exist "%CMAKE%" if not "%CMAKE%"=="cmake" (
    echo ERROR: CMake not found. Install "C++ CMake tools for Windows" via the Visual Studio Installer,
    echo or install CMake separately from https://cmake.org/download/
    exit /b 1
)

:: Configure (only needed first time or when CMakeLists.txt changes)
if not exist build\CMakeCache.txt (
    echo Configuring...
    "%CMAKE%" -B build -S . -A x64
    if errorlevel 1 ( echo CMake configure failed. & exit /b 1 )
)

:: Build
echo Building Release...
"%CMAKE%" --build build --config Release
if errorlevel 1 ( echo Build failed. & exit /b 1 )

:: Copy to project root for convenience
copy /Y build\Release\DMG-Converter.exe DMG-Converter.exe >nul
echo.
echo Done!  DMG-Converter.exe is ready.
endlocal
exit /b %errorlevel%
