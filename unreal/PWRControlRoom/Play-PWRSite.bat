@echo off
rem Opens the PWR site map (CE 2x4 plant, SONGS-inspired coast site) as a third-person character (V toggles first person; Shift run; Space jump/mantle).
rem Edit ENGINE if UE is installed elsewhere. First launch compiles shaders; expect a few minutes.
set ENGINE=C:\Program Files\Epic Games\UE_5.8
start "" "%ENGINE%\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0PWRControlRoom.uproject" /Game/PWRSite/PWRSite -game -windowed -ResX=1600 -ResY=900
