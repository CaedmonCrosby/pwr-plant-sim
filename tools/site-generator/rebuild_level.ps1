# Rebuilds /Game/PWRSite/PWRSite from out/manifest.json. The old map file is deleted first so the editor can never
# fall back to building into another loaded map (e.g. ControlRoom).
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Remove-Item "$root\..\..\unreal\PWRControlRoom\Content\PWRSite\PWRSite.umap" -Force -ErrorAction SilentlyContinue
& "$root\run_ue.ps1" ue_build_level.py
Get-Content "$root\tmp\ue_level.txt" -Tail 12
