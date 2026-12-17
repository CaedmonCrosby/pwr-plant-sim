# Usage: powershell -File run_ue.ps1 ue_materials.py   (then ue_import_meshes.py, ue_build_level.py)
param([Parameter(Mandatory = $true)][string]$Script)
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$engine = if ($env:UE_ROOT) { $env:UE_ROOT } else { "C:\Program Files\Epic Games\UE_5.8" }
$uproject = Resolve-Path "$root\..\..\unreal\PWRControlRoom\PWRControlRoom.uproject"
New-Item -ItemType Directory -Force "$root\tmp" | Out-Null
& "$engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $uproject "-ExecutePythonScript=$(("$root\ue\$Script") -replace '\\','/')" -unattended -nosplash -nullrhi -stdout -FullStdOutLogOutput *> "$root\tmp\ue_$Script.log"
Write-Host "log: $root\tmp\ue_$Script.log"

