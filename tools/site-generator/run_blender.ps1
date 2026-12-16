# Usage: powershell -File run_blender.ps1 [-Script blender\build_all.py]
# Set $env:BLENDER to blender.exe if it is not in the default install location.
param([string]$Script = "blender\build_all.py")
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$blender = if ($env:BLENDER) { $env:BLENDER } else { "$env:LOCALAPPDATA\Programs\Blender Foundation\blender-5.3.0-windows-x64\blender.exe" }
New-Item -ItemType Directory -Force "$root\tmp" | Out-Null
& $blender -b --python "$root\$Script" *> "$root\tmp\blender.log"
Get-Content "$root\tmp\blender.log" -Tail 25
