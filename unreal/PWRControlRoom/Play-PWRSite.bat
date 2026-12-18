@echo off
setlocal
rem Opens the PWR site map (CE 2x4 plant, SONGS-inspired coast site) directly from a repo clone.
rem Auto-detects Unreal Engine 5.8 and builds the C++ module if the prebuilt DLL is missing.

set "ENGINE="
if defined UE_5_8 if exist "%UE_5_8%\Engine\Binaries\Win64\UnrealEditor.exe" set "ENGINE=%UE_5_8%"
if not defined ENGINE if exist "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" set "ENGINE=C:\Program Files\Epic Games\UE_5.8"
if not defined ENGINE if exist "D:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" set "ENGINE=D:\Program Files\Epic Games\UE_5.8"
if not defined ENGINE if exist "D:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" set "ENGINE=D:\Epic Games\UE_5.8"

if not defined ENGINE (
    echo Could not find Unreal Engine 5.8.
    echo Install UE 5.8 via Epic Games Launcher, or set the UE_5_8 environment variable to your UE_5.8 folder.
    pause
    exit /b 1
)

set "UPROJECT=%~dp0PWRControlRoom.uproject"
set "DLL=%~dp0Binaries\Win64\UnrealEditor-PWRControlRoom.dll"

if "%~1"=="--build" goto :dobuild
if not exist "%DLL%" goto :dobuild
goto :launch

:dobuild
echo Building PWRControlRoom C++ module...
call "%ENGINE%\Engine\Build\BatchFiles\Build.bat" PWRControlRoomEditor Win64 Development -Project="%UPROJECT%" -WaitMutex -NoHotReload
if errorlevel 1 (
    echo Build failed. Make sure Visual Studio Build Tools are installed, or pull the latest prebuilt Binaries from git.
    pause
    exit /b 1
)

:launch
start "" "%ENGINE%\Engine\Binaries\Win64\UnrealEditor.exe" "%UPROJECT%" /Game/PWRSite/PWRSite -game -windowed -ResX=1600 -ResY=900
