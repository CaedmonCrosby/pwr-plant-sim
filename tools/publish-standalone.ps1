param(
    [switch]$SkipBuild,
    [string]$Version = "",
    [switch]$NoBump,
    [string]$Notes = "",
    [string]$OutDir = "C:\Users\caedc\PWR Sim\PWRControlRoom-Standalone",
    [string]$UE = "C:\Program Files\Epic Games\UE_5.8"
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$UProject = Join-Path $RepoRoot "unreal\PWRControlRoom\PWRControlRoom.uproject"
$VersionFile = Join-Path $RepoRoot "VERSION"
$Owner = "CaedmonCrosby"
$Repo = "pwr-plant-sim"
$RollingTag = "standalone-latest"

# ---- Resolve semantic release version (vX.X.Y starting at v0.0.1; default auto-bumps Y only!)
if ($Version) {
    $CleanVer = $Version.TrimStart("v", "V").Trim()
} elseif (Test-Path $VersionFile) {
    $CleanVer = (Get-Content -Raw $VersionFile).Trim().TrimStart("v", "V")
} else {
    $CleanVer = "0.0.1"
}

if ($CleanVer -notmatch '^(\d+)\.(\d+)\.(\d+)$') {
    throw "Invalid semantic version '$CleanVer'. Expected X.X.Y (e.g. 0.0.1)."
}

# Fetch GitHub token from git credential manager (exact ASCII LF bytes via Python)
$CredOut = (& python -c "import subprocess; print(subprocess.check_output(['git','credential','fill'], input=b'protocol=https\nhost=github.com\n\n').decode())") -join "`n"
if ($CredOut -match "password=([^\r\n]+)") {
    $Token = $Matches[1].Trim()
} else {
    throw "Could not retrieve GitHub token from git credential fill."
}

$Headers = @{
    Authorization = "Bearer $Token"
    Accept = "application/vnd.github+json"
    "X-GitHub-Api-Version" = "2022-11-28"
    "User-Agent" = "PWRSim-Publisher"
}

# If no explicit -Version override and tag vX.X.Y already exists on GitHub, auto-bump Y (never X!)
if (-not $Version -and -not $NoBump) {
    $CheckTag = "v$CleanVer"
    $TagExists = $false
    try {
        $null = Invoke-RestMethod -Headers $Headers -Uri "https://api.github.com/repos/$Owner/$Repo/releases/tags/$CheckTag"
        $TagExists = $true
    } catch {
        $TagExists = $false
    }
    if ($TagExists) {
        $Parts = $CleanVer.Split(".")
        $NextY = [int]$Parts[2] + 1
        $CleanVer = "$($Parts[0]).$($Parts[1]).$NextY"
        Write-Host "=== Auto-bumped minor/patch release version to v$CleanVer ===" -ForegroundColor Cyan
    }
}

$ReleaseTag = "v$CleanVer"
[System.IO.File]::WriteAllText($VersionFile, "$CleanVer`n", (New-Object System.Text.UTF8Encoding($false)))

# Keep in-game menu version string in sync with VERSION before building!
$MenuCpp = Join-Path $RepoRoot "unreal\PWRControlRoom\Source\PWRControlRoom\PWRMenuWidget.cpp"
if (Test-Path $MenuCpp) {
    $MenuText = [System.IO.File]::ReadAllText($MenuCpp)
    $UpdatedMenu = [regex]::Replace($MenuText, 'v\d+\.\d+\.\d+  •  UE 5\.8', "$ReleaseTag  •  UE 5.8")
    if ($UpdatedMenu -ne $MenuText) {
        [System.IO.File]::WriteAllText($MenuCpp, $UpdatedMenu, (New-Object System.Text.UTF8Encoding($false)))
        Write-Host "  Synced in-game menu version to $ReleaseTag" -ForegroundColor Gray
    }
}

Write-Host "=== Release Version: $ReleaseTag (rolling alias: $RollingTag) ===" -ForegroundColor Green

if (-not $SkipBuild) {
    Write-Host "=== Packaging standalone Win64 build ($ReleaseTag) ===" -ForegroundColor Cyan
    Get-Process -Name "UnrealEditor*" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
    & "$UE\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun `
        -project="$UProject" -noP4 -platform=Win64 -clientconfig=Development `
        -cook -allmaps -build -stage -pak -prereqs -archive -archivedirectory="$OutDir" `
        -map=/Game/PWRSite/PWRSite -utf8output
    if ($LASTEXITCODE -ne 0) { throw "RunUAT BuildCookRun failed with exit $LASTEXITCODE" }
}

$WinDir = Join-Path $OutDir "Windows"
if (-not (Test-Path (Join-Path $WinDir "PWRControlRoom.exe"))) {
    throw "Packaged build not found at $WinDir"
}

# Copy launcher into OutDir too so USB copy also works out of the box
Copy-Item -Force (Join-Path $RepoRoot "standalone\Play-PWRSim.bat") $OutDir
Copy-Item -Force (Join-Path $RepoRoot "standalone\Update-PWRSim.ps1") $OutDir

$StageDir = Join-Path $OutDir "_release_zips"
if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null

function Make-Zip {
    param([string]$ZipFile, [string[]]$RelPaths)
    $FullZip = Join-Path $StageDir $ZipFile
    $ValidPaths = @($RelPaths | Where-Object { Test-Path (Join-Path $WinDir $_) })
    if ($ValidPaths.Count -eq 0) { throw "No valid paths found for $ZipFile" }
    $PyCode = @"
import os, sys, zipfile
root, out_zip = sys.argv[1], sys.argv[2]
items = sys.argv[3:]
with zipfile.ZipFile(out_zip, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=1, allowZip64=True) as zf:
    for item in items:
        full = os.path.join(root, item)
        if os.path.isfile(full):
            zf.write(full, item.replace('\\\\', '/'))
        elif os.path.isdir(full):
            for dp, dns, fns in os.walk(full):
                dns.sort()
                for fn in sorted(fns):
                    fp = os.path.join(dp, fn)
                    arc = os.path.relpath(fp, root).replace('\\\\', '/')
                    zf.write(fp, arc)
"@
    & python -c $PyCode $WinDir $FullZip @ValidPaths
    if ($LASTEXITCODE -ne 0) { throw "python zip failed for $ZipFile" }
    $Info = Get-Item $FullZip
    $Hash = (Get-FileHash -Algorithm SHA256 -Path $FullZip).Hash.ToLower()
    return @{ file = $ZipFile; size = $Info.Length; sha256 = $Hash; path = $FullZip }
}

Write-Host "=== Creating modular release archives ===" -ForegroundColor Cyan

# 1) Engine runtime + root bootstrapper (rarely changes -> other PC downloads once!)
$RootFiles = @("Engine", "PWRControlRoom.exe")
Get-ChildItem -Path $WinDir -File -Filter "Manifest_*.txt" | ForEach-Object { $RootFiles += $_.Name }
$EngZip = Make-Zip -ZipFile "PWRSim-Engine.zip" -RelPaths $RootFiles

# 2) Game C++ binaries (changes only when C++ changes; exclude giant .pdb debug symbols!)
$Win64Bin = Join-Path $WinDir "PWRControlRoom\Binaries\Win64"
Get-ChildItem -Path $Win64Bin -Filter "*.pdb" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
$BinZip = Make-Zip -ZipFile "PWRSim-GameBinaries.zip" -RelPaths @("PWRControlRoom\Binaries", "PWRControlRoom\Plugins", "PWRControlRoom\Config")

# 3) Game cooked content/paks (changes when map/meshes/materials/audio change)
$PakZip = Make-Zip -ZipFile "PWRSim-GameContent.zip" -RelPaths @("PWRControlRoom\Content")

$Commit = (git -C $RepoRoot rev-parse --short HEAD).Trim()
if (-not $Notes) {
    $Notes = (git -C $RepoRoot log -1 --pretty=%s).Trim()
}

$Packages = @(
    @{ name = "engine";       file = $EngZip.file; size = $EngZip.size; sha256 = $EngZip.sha256; clean_dir = "" }
    @{ name = "game_bin";     file = $BinZip.file; size = $BinZip.size; sha256 = $BinZip.sha256; clean_dir = "PWRControlRoom\Binaries" }
    @{ name = "game_content"; file = $PakZip.file; size = $PakZip.size; sha256 = $PakZip.sha256; clean_dir = "PWRControlRoom\Content" }
)

foreach ($p in $Packages) {
    $MB = [math]::Round($p.size / 1MB, 1)
    Write-Host ("  {0,-26} {1,7} MB  sha256={2}" -f $p.file, $MB, $p.sha256.Substring(0, 12)) -ForegroundColor Gray
    if ($p.size -gt 2000MB) {
        throw "$($p.file) exceeds GitHub Releases 2 GB single-asset limit ($MB MB)!"
    }
}

$ManifestObj = [ordered]@{
    version         = 1
    release_version = $ReleaseTag
    commit          = $Commit
    built_at        = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
    notes           = $Notes
    packages        = $Packages
}

# Check existing rolling manifest so we skip unchanged big zips on rolling tag AND preserve any published macOS section!
$OldHashes = @{}
try {
    $OldResp = Invoke-WebRequest -UseBasicParsing -TimeoutSec 10 -Uri "https://github.com/$Owner/$Repo/releases/download/$RollingTag/standalone-manifest.json"
    $OldText = if ($OldResp.Content -is [byte[]]) { [System.Text.Encoding]::UTF8.GetString($OldResp.Content) } else { [string]$OldResp.Content }
    $OldMan = ($OldText -replace '^\uFEFF', '') | ConvertFrom-Json
    foreach ($op in $OldMan.packages) { $OldHashes[$op.file] = $op.sha256.ToLower() }
    if ($OldMan.PSObject.Properties['macos'] -and $OldMan.macos) {
        $ManifestObj["macos"] = $OldMan.macos
    }
} catch {}

$ManifestPath = Join-Path $StageDir "standalone-manifest.json"
$ManifestJson = $ManifestObj | ConvertTo-Json -Depth 8
[System.IO.File]::WriteAllText($ManifestPath, $ManifestJson, (New-Object System.Text.UTF8Encoding($false)))

function Upload-AssetToRelease {
    param($RelObj, [string]$LocalPath, [string]$AssetName, [string]$ContentType)
    $UploadBase = $RelObj.upload_url -replace "\{\?.*$", ""
    $Existing = $RelObj.assets | Where-Object { $_.name -eq $AssetName }
    if ($Existing) {
        Invoke-RestMethod -Method Delete -Headers $Headers -Uri "https://api.github.com/repos/$Owner/$Repo/releases/assets/$($Existing.id)" | Out-Null
    }
    Write-Host "  Uploading $AssetName -> $($RelObj.tag_name)..." -ForegroundColor Yellow
    & curl.exe -fsS --progress-bar -X POST `
        -H "Authorization: Bearer $Token" `
        -H "Accept: application/vnd.github+json" `
        -H "Content-Type: $ContentType" `
        --data-binary "@$LocalPath" `
        "${UploadBase}?name=$([uri]::EscapeDataString($AssetName))" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Upload failed for $AssetName ($LASTEXITCODE)" }
}

function Publish-ToTag {
    param([string]$TargetTag, [string]$Title, [bool]$SkipUnchangedZips, [bool]$MakeLatest)
    Write-Host "=== Publishing to GitHub Release '$TargetTag' ===" -ForegroundColor Cyan
    git -C $RepoRoot tag -f $TargetTag HEAD
    git -C $RepoRoot push -f origin "refs/tags/$TargetTag"

    $Rel = $null
    try {
        $Rel = Invoke-RestMethod -Headers $Headers -Uri "https://api.github.com/repos/$Owner/$Repo/releases/tags/$TargetTag"
    } catch {
        $Rel = $null
    }

    $BodyText = "Standalone build **$ReleaseTag** of **PWR Plant Simulator (San Onofre)** — Windows & macOS cross-play, global online multiplayer, no Unreal Engine required.`n`n" +
        "- **Easy Download Page (PC & Mac):** https://caedmoncrosby.github.io/pwr-plant-sim/`n" +
        "- **Version:** ``$ReleaseTag`` (commit ``$Commit``)`n" +
        "- **Built:** $($ManifestObj.built_at)`n" +
        "- **What's new:** $Notes`n`n" +
        "### Easy 1-Click Install (Windows PC)`n" +
        "1. Download **``PWRSim-Launcher.exe``** below (or from the download page above).`n" +
        "2. Double-click it — installs automatically, adds a Desktop shortcut, and auto-updates every time you play.`n`n" +
        "### macOS (Apple Silicon — Unsigned Test Build)`n" +
        "1. Download **``PWRSim-macOS.dmg``** (when published) or **``Play-PWRSim.command``**.`n" +
        "2. Since test builds are unsigned, **Right-click → Open** on first launch (or run ``xattr -cr /Applications/PWRControlRoom.app``)."

    if (-not $Rel) {
        $CreateBody = @{
            tag_name    = $TargetTag
            name        = $Title
            body        = $BodyText
            draft       = $false
            prerelease  = $false
            make_latest = if ($MakeLatest) { "true" } else { "false" }
        } | ConvertTo-Json
        $Rel = Invoke-RestMethod -Method Post -Headers $Headers -ContentType "application/json" `
            -Uri "https://api.github.com/repos/$Owner/$Repo/releases" -Body $CreateBody
    } else {
        $PatchBody = @{
            tag_name    = $TargetTag
            name        = $Title
            body        = $BodyText
            make_latest = if ($MakeLatest) { "true" } else { "false" }
        } | ConvertTo-Json
        $Rel = Invoke-RestMethod -Method Patch -Headers $Headers -ContentType "application/json" `
            -Uri "https://api.github.com/repos/$Owner/$Repo/releases/$($Rel.id)" -Body $PatchBody
    }

    foreach ($z in @($EngZip, $BinZip, $PakZip)) {
        $HasAsset = ($Rel.assets | Where-Object { $_.name -eq $z.file }) -ne $null
        if ($SkipUnchangedZips -and $HasAsset -and ($OldHashes[$z.file] -eq $z.sha256)) {
            Write-Host "  Skipping unchanged $($z.file) on $TargetTag" -ForegroundColor DarkGray
        } else {
            Upload-AssetToRelease -RelObj $Rel -LocalPath $z.path -AssetName $z.file -ContentType "application/zip"
        }
    }

    $LauncherExe = Join-Path $RepoRoot "standalone\PWRSim-Launcher.exe"
    if (Test-Path $LauncherExe) {
        Upload-AssetToRelease -RelObj $Rel -LocalPath $LauncherExe -AssetName "PWRSim-Launcher.exe" -ContentType "application/vnd.microsoft.portable-executable"
    }
    Upload-AssetToRelease -RelObj $Rel -LocalPath (Join-Path $RepoRoot "standalone\Play-PWRSim.bat") -AssetName "Play-PWRSim.bat" -ContentType "application/octet-stream"
    Upload-AssetToRelease -RelObj $Rel -LocalPath (Join-Path $RepoRoot "standalone\Play-PWRSim.command") -AssetName "Play-PWRSim.command" -ContentType "application/octet-stream"
    Upload-AssetToRelease -RelObj $Rel -LocalPath $ManifestPath -AssetName "standalone-manifest.json" -ContentType "application/json"
}

# 1) Update rolling 'standalone-latest' (so all existing auto-updaters pull the latest build automatically)
Publish-ToTag -TargetTag $RollingTag -Title "PWR Plant Simulator $ReleaseTag (Auto-Updating Latest)" -SkipUnchangedZips $true -MakeLatest $false

# 2) Publish immutable versioned release tag 'vX.X.Y' as the Latest GitHub Release!
Publish-ToTag -TargetTag $ReleaseTag -Title "PWR Plant Simulator $ReleaseTag" -SkipUnchangedZips $false -MakeLatest $true

Write-Host "=== Published $ReleaseTag ($Commit) to https://github.com/$Owner/$Repo/releases/tag/$ReleaseTag ===" -ForegroundColor Green
