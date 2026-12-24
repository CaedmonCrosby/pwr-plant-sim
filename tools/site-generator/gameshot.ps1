# Usage: powershell -File gameshot.ps1 -Name gate [-Pre "PWRGo control"] [-Wait 150] [-Map /Game/PWRSite/PWRSite]
# Launches the game, runs console commands, takes a 1600x900 screenshot to tmp\<Name>.png, then kills the game.
param([string]$Name = "shot", [string]$Pre = "", [int]$Wait = 150, [string]$Map = "/Game/PWRSite/PWRSite", [int]$Delay = 900)
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$engine = if ($env:UE_ROOT) { $env:UE_ROOT } else { "C:\Program Files\Epic Games\UE_5.8" }
$uproject = (Resolve-Path "$root\..\..\unreal\PWRControlRoom\PWRControlRoom.uproject").Path
New-Item -ItemType Directory -Force "$env:USERPROFILE\shots" | Out-Null
$out = (("$env:USERPROFILE\shots\$Name.png") -replace '\\', '/')
if (Test-Path "$env:USERPROFILE\shots\$Name.png") { Remove-Item "$env:USERPROFILE\shots\$Name.png" -Force }
$cmds = @()
if ($Pre) { $cmds += $Pre }
$cmds += "r.MotionBlurQuality 0", "r.HighResScreenshotDelay $Delay", "HighResShot 1600x900 filename=`"$out`""
$cmdline = '"{0}" "{1}" {2} -game -windowed -ResX=1600 -ResY=900 -nosplash -dpcvars="Editor.AsyncTextureCompilation=0,Editor.AsyncStaticMeshCompilation=0" -ExecCmds="{3}"' -f "$engine\Engine\Binaries\Win64\UnrealEditor.exe", $uproject, $Map, ($cmds -join ",")
$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ CommandLine = $cmdline }
$pid_ = $r.ProcessId
$t = 0
while ($t -lt $Wait -and -not (Test-Path "$env:USERPROFILE\shots\$Name.png")) { Start-Sleep 3; $t += 3 }
Start-Sleep 2
Stop-Process -Id $pid_ -Force -ErrorAction SilentlyContinue
Get-Process UnrealEditor -ErrorAction SilentlyContinue | Stop-Process -Force
if (Test-Path "$env:USERPROFILE\shots\$Name.png") { Write-Host "OK $root\tmp\$Name.png" } else { Write-Host "NO SHOT" }
