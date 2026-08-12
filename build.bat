@echo off
setlocal

set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
set "SRC_DIR=%~dp0"
set "SRC_DIR=%SRC_DIR:~0,-1%"
set "BUILD_DIR=%SRC_DIR%\build-win"

if not exist "%VCVARS%" (
    echo ERROR: vcvars64.bat not found at "%VCVARS%"
    exit /b 1
)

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
