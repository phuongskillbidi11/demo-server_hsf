@echo off
setlocal

REM Stops the card server. Leaves RabbitMQ running on purpose.
REM
REM The broker holds messages that have not been consumed yet, and other things
REM may be using it. Stopping it is a separate, deliberate act -- pass /broker if
REM that is really what you want.

echo Stopping card server...
taskkill /im demo_card_server.exe /f >nul 2>&1
if errorlevel 1 (
    echo   was not running
) else (
    echo   stopped
)

if /i "%~1"=="/broker" (
    echo Stopping RabbitMQ...
    wsl -u root -e bash -lc "systemctl stop rabbitmq-server" >nul 2>&1
    echo   stopped
    echo.
    echo   Durable messages survive this. They are on disk and come back with the broker.
) else (
    echo.
    echo RabbitMQ left running. Add /broker to stop it too.
)

endlocal
