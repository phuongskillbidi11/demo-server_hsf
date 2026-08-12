@echo off
setlocal enabledelayedexpansion

REM Starts everything the card server needs, in the order it needs it.
REM
REM   1. RabbitMQ, inside WSL
REM   2. the card server itself, in its own window so its log stays visible
REM
REM The Qt lab app is NOT started here. It is a monitoring tool, not part of the
REM service: whoever consumes hsf.card.issued in production is a different program.
REM Run it by hand when you want to watch messages arrive.

set "SRC_DIR=%~dp0"
set "SRC_DIR=%SRC_DIR:~0,-1%"
set "EXE=%SRC_DIR%\build-win\demo_card_server.exe"

echo ================================================================
echo  Starting card registration service
echo ================================================================
echo.

REM ---------- 1. the binary has to exist ----------
if not exist "%EXE%" (
    echo [X] demo_card_server.exe not found at:
    echo     %EXE%
    echo.
    echo     Build it first:  build.bat
    exit /b 1
)
echo [1/4] Executable       OK

REM ---------- 2. RabbitMQ ----------
wsl -u root -e bash -lc "systemctl start rabbitmq-server" >nul 2>&1

set "BROKER_UP="
for /l %%i in (1,1,20) do (
    if not defined BROKER_UP (
        for /f %%r in ('wsl -u root -e bash -lc "rabbitmqctl status >/dev/null 2>&1 && echo up" 2^>nul') do (
            if "%%r"=="up" set "BROKER_UP=1"
        )
        if not defined BROKER_UP (
            ping -n 3 127.0.0.1 >nul
        )
    )
)

if not defined BROKER_UP (
    echo [X] RabbitMQ did not come up. Look at it with:
    echo     wsl -u root -e bash -lc "systemctl status rabbitmq-server"
    exit /b 1
)
echo [2/4] RabbitMQ         OK

REM ---------- 3. the management page has to be reachable from Windows ----------
REM WSL2 forwards localhost per port and sometimes misses one. When that happens
REM the broker is fine and only the browser cannot reach it, which looks like a
REM broker failure and is not. `wsl --shutdown` then re-running this fixes it.
REM
REM No credential on this probe. The question is only whether the port answers
REM from Windows, and an unauthenticated request answers that just as well: 401
REM proves the management API is listening. Passing -u would mean baking a
REM password into a tracked file for no extra information.
set "MGMT_CODE="
for /f %%c in ('curl.exe -s -o NUL -w "%%{http_code}" http://localhost:15672/api/overview 2^>nul') do set "MGMT_CODE=%%c"

if "%MGMT_CODE%"=="200" (
    echo [3/4] Management UI    OK
) else if "%MGMT_CODE%"=="401" (
    echo [3/4] Management UI    OK
) else (
    echo [3/4] Management UI    UNREACHABLE from Windows ^(HTTP %MGMT_CODE%^)
    echo       The broker is running - only localhost forwarding is broken.
    echo       Fix:  wsl --shutdown    then run this script again.
)

REM ---------- 4. the card server ----------
tasklist /fi "imagename eq demo_card_server.exe" 2>nul | find /i "demo_card_server.exe" >nul
if not errorlevel 1 (
    echo [4/4] Card server      ALREADY RUNNING - leaving it alone
) else (
    REM Launch the executable directly with start's /d switch, not through
    REM `cmd /k "cd /d "%%DIR%%" && exe"`. That nested-quote form parses wrong and
    REM silently starts nothing at all: `start` returns 0, no window appears, and
    REM the only symptom is that the server is not running.
    REM
    REM /d matters. The server resolves config\ and frontend\ relative to the
    REM working directory, so starting it from anywhere else gives a running
    REM process that serves no pages and reads no configuration.
    REM
    REM `ping` rather than `timeout`: timeout aborts with "Input redirection is
    REM not supported" the moment stdin is not a console, which happens as soon
    REM as this script is piped or run from a tool.
    start "Card Registration Server" /d "%SRC_DIR%\build-win" "%EXE%"
    ping -n 4 127.0.0.1 >nul
    echo [4/4] Card server      STARTED in its own window
)

echo.
echo ================================================================
echo  Web UI          http://localhost:8091/dashboard.html
echo  Employees       http://localhost:8091/employees.html
echo  API keys        http://localhost:8091/api-keys.html
echo  RabbitMQ admin  http://localhost:15672      ^(user from config\rabbitmq.json^)
echo.
echo  Queue           hsf.card.issued
echo  Exchange        hsf.card        routing key  card.issued
echo.
echo  Stop everything with:  stop.bat
echo ================================================================

endlocal
