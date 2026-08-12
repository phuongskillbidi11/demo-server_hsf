@echo off
setlocal

set "SRC_DIR=%~dp0"
set "SRC_DIR=%SRC_DIR:~0,-1%"
set "BUILD_DIR=%SRC_DIR%\build-win"

REM Locate the C++ toolchain instead of hardcoding a path to one installation.
REM This file previously pointed at a BuildTools install that no longer exists on
REM this machine; the resulting failure was reported by cmd as
REM   'build.bat' is not recognized as an internal or external command
REM which names the wrong file entirely and sends you looking in the wrong place.
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo ERROR: vswhere.exe not found at "%VSWHERE%"
    exit /b 1
)

REM Written through a temp file rather than a `for /f` backtick: the path to
REM vswhere contains "(x86)", and cmd mis-parses those parentheses inside a
REM backtick block even when the whole path is quoted.
set "VSTMP=%TEMP%\demo_server_vsinstall.txt"
"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath > "%VSTMP%"
set "VSINSTALL="
set /p VSINSTALL=<"%VSTMP%"
del "%VSTMP%" >nul 2>&1

if not defined VSINSTALL (
    echo ERROR: no Visual Studio installation carrying the C++ x64 toolset was found
    exit /b 1
)

set "VCVARS=%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" (
    echo ERROR: vcvars64.bat not found at "%VCVARS%"
    exit /b 1
)

echo Using toolchain: %VSINSTALL%
call "%VCVARS%" >nul
if errorlevel 1 (
    echo ERROR: failed to initialize MSVC environment
    exit /b 1
)

cmake -S "%SRC_DIR%" -B "%BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 (
    echo ERROR: cmake configure failed
    exit /b 1
)

cmake --build "%BUILD_DIR%"
if errorlevel 1 (
    echo ERROR: build failed
    exit /b 1
)

echo.
echo Build succeeded: %BUILD_DIR%\demo_card_server.exe
endlocal
