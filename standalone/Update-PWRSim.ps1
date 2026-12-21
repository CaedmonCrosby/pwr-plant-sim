param(
    [switch]$NoLaunch,
    [switch]$ForceUpdate,
    [string[]]$GameArgs = @()
)

$ErrorActionPreference = "Stop"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$Repo = "CaedmonCrosby/pwr-plant-sim"
$ReleaseTag = "standalone-latest"
$BaseDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$InstallDir = Join-Path $BaseDir "Windows"
$VersionFile = Join-Path $BaseDir "version.json"
$TempDir = Join-Path $BaseDir "_update_tmp"

function Get-RemoteText {
    param([string]$Url, [int]$TimeoutSec = 15)
    $Resp = Invoke-WebRequest -UseBasicParsing -TimeoutSec $TimeoutSec -Uri $Url
    $Text = if ($Resp.Content -is [byte[]]) {
        [System.Text.Encoding]::UTF8.GetString($Resp.Content)
    } else {
        [string]$Resp.Content
    }
    return ($Text -replace '^\uFEFF', '')
}

Write-Host "==============================================" -ForegroundColor Cyan
Write-Host "  PWR Plant Simulator (San Onofre) Launcher" -ForegroundColor Cyan
Write-Host "==============================================" -ForegroundColor Cyan

# Self-update this script from main (non-fatal if offline)
if (-not $env:PWRSIM_REEXEC) {
    try {
        $RemoteScriptUrl = "https://raw.githubusercontent.com/$Repo/main/standalone/Update-PWRSim.ps1"
        $RemoteScript = Get-RemoteText -Url $RemoteScriptUrl -TimeoutSec 10
        $LocalScript = Get-Content -Raw -Path $MyInvocation.MyCommand.Path
        if ($RemoteScript -and $RemoteScript.Trim() -ne $LocalScript.Trim() -and $RemoteScript -match "PWR Plant Simulator") {
            [System.IO.File]::WriteAllText($MyInvocation.MyCommand.Path, $RemoteScript, (New-Object System.Text.UTF8Encoding($false)))
            Write-Host "[Updater] Updated launcher script to latest version; restarting updater..." -ForegroundColor DarkGray
            $env:PWRSIM_REEXEC = "1"
            & $MyInvocation.MyCommand.Path @PSBoundParameters
            exit $LASTEXITCODE
        }
    } catch {
        # Offline or GitHub rate limit; continue gracefully
    }
}

# Load local installed state
$LocalState = @{ commit = ""; built_at = ""; packages = @{} }
if ((Test-Path $VersionFile) -and (-not $ForceUpdate)) {
    try {
        $Parsed = Get-Content -Raw $VersionFile | ConvertFrom-Json
        $LocalState.commit = $Parsed.commit
        $LocalState.built_at = $Parsed.built_at
        if ($Parsed.packages) {
            foreach ($p in $Parsed.packages.PSObject.Properties) {
                $LocalState.packages[$p.Name] = $p.Value
            }
        }
    } catch {}
}

function Download-File {
    param([string]$Url, [string]$OutFile)
    if (Get-Command curl.exe -ErrorAction SilentlyContinue) {
        & curl.exe -fL --retry 3 --progress-bar -o $OutFile $Url
        if ($LASTEXITCODE -ne 0) { throw "curl download failed ($LASTEXITCODE): $Url" }
    } else {
        Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $OutFile
    }
}

$Manifest = $null
try {
    Write-Host "Checking GitHub for updates..." -ForegroundColor Yellow
    $ManifestUrl = "https://github.com/$Repo/releases/download/$ReleaseTag/standalone-manifest.json"
    $ManifestJson = Get-RemoteText -Url $ManifestUrl -TimeoutSec 15
    $Manifest = $ManifestJson | ConvertFrom-Json
    if (-not $Manifest -or -not $Manifest.packages -or $Manifest.packages.Count -eq 0) {
        throw "Manifest did not contain any packages."
    }
} catch {
    Write-Host "Could not reach GitHub release ($($_.Exception.Message))." -ForegroundColor DarkYellow
    if (Test-Path (Join-Path $InstallDir "PWRControlRoom.exe")) {
        Write-Host "Launching installed offline version..." -ForegroundColor Green
    } else {
        throw "No local installation found and failed to reach GitHub release '$ReleaseTag'."
    }
}

if ($Manifest) {
    $NeedUpdate = @()
    foreach ($pkg in $Manifest.packages) {
        $InstalledHash = $LocalState.packages[$pkg.name]
        $ExeExists = Test-Path (Join-Path $InstallDir "PWRControlRoom.exe")
        if ($ForceUpdate -or (-not $ExeExists) -or ($InstalledHash -ne $pkg.sha256)) {
            $NeedUpdate += $pkg
        }
    }

    if ($NeedUpdate.Count -eq 0) {
        Write-Host "Up to date! (commit $($Manifest.commit), built $($Manifest.built_at))" -ForegroundColor Green
    } else {
        $TotalMB = [math]::Round((($NeedUpdate | Measure-Object -Property size -Sum).Sum / 1MB), 1)
        Write-Host "Update available! Commit $($Manifest.commit) ($($NeedUpdate.Count) package(s), $TotalMB MB)" -ForegroundColor Cyan
        if ($Manifest.notes) {
            Write-Host "  Changes: $($Manifest.notes)" -ForegroundColor Gray
        }

        New-Item -ItemType Directory -Force -Path $TempDir | Out-Null
        New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null

        # Make sure game isn't running while patching
        Get-Process -Name "PWRControlRoom*" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue

        foreach ($pkg in $NeedUpdate) {
            $SizeMB = [math]::Round(($pkg.size / 1MB), 1)
            Write-Host "`nDownloading $($pkg.file) ($SizeMB MB)..." -ForegroundColor Yellow
            $ZipPath = Join-Path $TempDir $pkg.file
            $Url = "https://github.com/$Repo/releases/download/$ReleaseTag/$($pkg.file)"
            Download-File -Url $Url -OutFile $ZipPath

            Write-Host "Verifying SHA256..." -ForegroundColor DarkGray
            $ActualHash = (Get-FileHash -Algorithm SHA256 -Path $ZipPath).Hash.ToLower()
            if ($ActualHash -ne $pkg.sha256.ToLower()) {
                Remove-Item -Force -ErrorAction SilentlyContinue $ZipPath
                throw "Hash mismatch for $($pkg.file)! Expected $($pkg.sha256), got $ActualHash"
            }

            if ($pkg.clean_dir) {
                $CleanTarget = Join-Path $InstallDir $pkg.clean_dir
                if (Test-Path $CleanTarget) {
                    Write-Host "Cleaning old $($pkg.clean_dir)..." -ForegroundColor DarkGray
                    Remove-Item -Recurse -Force $CleanTarget
                }
            }

            Write-Host "Extracting $($pkg.file)..." -ForegroundColor Yellow
            # tar.exe (built into Win10/11) is 5-10x faster than Expand-Archive
            if (Get-Command tar.exe -ErrorAction SilentlyContinue) {
                & tar.exe -xf $ZipPath -C $InstallDir
                if ($LASTEXITCODE -ne 0) {
                    Expand-Archive -Path $ZipPath -DestinationPath $InstallDir -Force
                }
            } else {
                Expand-Archive -Path $ZipPath -DestinationPath $InstallDir -Force
            }

            Remove-Item -Force -ErrorAction SilentlyContinue $ZipPath
            $LocalState.packages[$pkg.name] = $pkg.sha256.ToLower()
        }

        Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $TempDir

        $LocalState.commit = $Manifest.commit
        $LocalState.built_at = $Manifest.built_at
        $VersionJson = $LocalState | ConvertTo-Json -Depth 5
        [System.IO.File]::WriteAllText($VersionFile, $VersionJson, (New-Object System.Text.UTF8Encoding($false)))
        Write-Host "`nUpdate complete!" -ForegroundColor Green
    }
}

# Check UE prerequisites marker (only runs once on a brand-new PC if needed)
$PrereqMarker = Join-Path $BaseDir ".prereqs_checked"
$PrereqExe = Join-Path $InstallDir "Engine\Extras\Redist\en-us\UEPrereqSetup_x64.exe"
if ((-not (Test-Path $PrereqMarker)) -and (Test-Path $PrereqExe)) {
    # Check if VC++ 2015-2022 x64 redist is already installed
    $VcReg = Get-ItemProperty -Path "HKLM:\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" -ErrorAction SilentlyContinue
    if (-not $VcReg -or $VcReg.Installed -ne 1) {
        Write-Host "Installing Unreal Engine Windows prerequisites (one-time)..." -ForegroundColor Yellow
        Start-Process -FilePath $PrereqExe -ArgumentList "/install /passive /norestart" -Wait
    }
    Set-Content -Path $PrereqMarker -Value (Get-Date -Format o)
}

if (-not $NoLaunch) {
    $Exe = Join-Path $InstallDir "PWRControlRoom.exe"
    if (-not (Test-Path $Exe)) {
        throw "Game executable not found at $Exe"
    }
    Write-Host "Launching PWR Plant Simulator..." -ForegroundColor Green
    Start-Process -FilePath $Exe -ArgumentList ($GameArgs + @("-windowed", "-ResX=1600", "-ResY=900"))
}
