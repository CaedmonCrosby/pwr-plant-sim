# Runs a ue/*.py script that needs the editor to keep ticking (Play In Editor tests). The script must quit the editor itself.
# Usage: powershell -File run_ue_ingame.ps1 ue_test_solid.py
param([Parameter(Mandatory = $true)][string]$Script)
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$engine = if ($env:UE_ROOT) { $env:UE_ROOT } else { "C:\Program Files\Epic Games\UE_5.8" }
$uproject = (Resolve-Path "$root\..\..\unreal\PWRControlRoom\PWRControlRoom.uproject").Path
New-Item -ItemType Directory -Force "$root\tmp" | Out-Null
# -ExecCmds cannot hold a quoted path, so use the short path without spaces
$py = (New-Object -ComObject Scripting.FileSystemObject).GetFolder("$root\ue").ShortPath + "\$Script" -replace '\\', '/'
if ($py -match ' ') { throw "No short path for $py" }
$p = Start-Process "$engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -WindowStyle Hidden -PassThru `
    -ArgumentList "`"$uproject`" -ExecCmds=`"py $py`" -unattended -nosplash -nullrhi -nosound -UseFixedTimeStep -FPS=30 -stdout -FullStdOutLogOutput" `
    -RedirectStandardOutput "$root\tmp\ue_$Script.log"
$null = $p.Handle
if (-not $p.WaitForExit(3000000)) { $p.Kill(); Write-Host "timed out" }
Write-Host "exit $($p.ExitCode)  log: $root\tmp\ue_$Script.log"
