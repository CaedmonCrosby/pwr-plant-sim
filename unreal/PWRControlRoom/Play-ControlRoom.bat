@echo off
rem Opens the main control room shell (first person). Edit ENGINE if UE is installed elsewhere.
set ENGINE=C:\Program Files\Epic Games\UE_5.8
start "" "%ENGINE%\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0PWRControlRoom.uproject" /Game/ControlRoom/ControlRoom -game -windowed -ResX=1600 -ResY=900
