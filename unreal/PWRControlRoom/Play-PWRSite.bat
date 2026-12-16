@echo off
rem Opens the PWR site map (Westinghouse 4-loop style plant, coast, town) in first person.
rem Edit ENGINE if UE is installed elsewhere. First launch compiles shaders; expect a few minutes.
set ENGINE=C:\Program Files\Epic Games\UE_5.8
start "" "%ENGINE%\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0PWRControlRoom.uproject" /Game/PWRSite/PWRSite -game -windowed -ResX=1600 -ResY=900
