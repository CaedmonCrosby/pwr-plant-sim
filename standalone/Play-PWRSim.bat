@echo off
setlocal
title PWR Plant Simulator - Auto-Updater & Launcher
cd /d "%~dp0"

set "UPDATER=%~dp0Update-PWRSim.ps1"
if not exist "%UPDATER%" (
    echo Downloading PWR Sim updater...
    powershell -NoProfile -ExecutionPolicy Bypass -Command "[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; Invoke-WebRequest -UseBasicParsing -Uri 'https://raw.githubusercontent.com/CaedmonCrosby/pwr-plant-sim/main/standalone/Update-PWRSim.ps1' -OutFile '%UPDATER%'"
    if errorlevel 1 (
        echo Failed to download Update-PWRSim.ps1. Check your internet connection.
        pause
        exit /b 1
    )
)

powershell -NoProfile -ExecutionPolicy Bypass -File "%UPDATER%" %*
if errorlevel 1 (
    echo.
    echo Launch/update encountered an error. Press any key to close...
    pause >nul
    exit /b 1
)
