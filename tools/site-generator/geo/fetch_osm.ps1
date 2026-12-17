# Usage: powershell -File fetch_osm.ps1 -Name osm_all -Query '[out:json][timeout:150];(way(33.335,-117.600,33.405,-117.510);>;);out body;'
param([string]$Name, [string]$Query)
$h = @{ "User-Agent" = "pwr-plant-sim/1.0 (caedcros@gmail.com)" }
$out = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "$Name.json"
$mirrors = "https://overpass-api.de/api/interpreter", "https://overpass.private.coffee/api/interpreter", "https://overpass.openstreetmap.fr/api/interpreter", "https://maps.mail.ru/osm/tools/overpass/api/interpreter", "https://overpass.kumi.systems/api/interpreter"
for ($round = 0; $round -lt 3; $round++) {
    foreach ($u in $mirrors) {
        try {
            Invoke-WebRequest -Uri $u -Method Post -Body @{ data = $Query } -Headers $h -TimeoutSec 170 -UseBasicParsing -OutFile $out
            $first = (Get-Content $out -TotalCount 1)
            if ($first -and $first.TrimStart().StartsWith("{")) { Write-Host "OK $u $out $((Get-Item $out).Length)"; return }
            Write-Host "BAD body from $u"
        } catch { Write-Host "ERR $u $($_.Exception.Message.Split([char]10)[0])" }
    }
    Start-Sleep 10
}
