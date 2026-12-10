<#
.SYNOPSIS  Print the rage heartbeat and the last diag lines so the flags are visible.
#>
[CmdletBinding()]
param([string]$Root = (Get-Location).Path)
$ErrorActionPreference = 'SilentlyContinue'
$dirs = @("$env:LOCALAPPDATA\ArcticCS2", "$env:APPDATA\ArcticCS2", (Join-Path $Root '.artifacts'))
$beat = $null
foreach ($d in $dirs) {
    if (Test-Path -LiteralPath $d) {
        $f = Get-ChildItem -LiteralPath $d -Filter 'rage-heartbeat.txt' -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($f) { $beat = $f; break }
    }
}
if (-not $beat) {
    $beat = Get-ChildItem -Path $env:LOCALAPPDATA, $env:APPDATA, $Root -Recurse -Filter 'rage-heartbeat.txt' -ErrorAction SilentlyContinue | Select-Object -First 1
}
if ($beat) {
    Write-Host ("Heartbeat: {0}" -f $beat.FullName) -ForegroundColor Cyan
    Get-Content -LiteralPath $beat.FullName
} else {
    Write-Host 'rage-heartbeat.txt not found - is the game running with the module injected?' -ForegroundColor Yellow
}
$diag = Get-ChildItem -Path $env:LOCALAPPDATA, $env:APPDATA, $Root -Recurse -Filter 'rage-diag.txt' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($diag) {
    Write-Host "`nDiag tail:" -ForegroundColor Cyan
    Get-Content -LiteralPath $diag.FullName -Tail 8
}
Write-Host "`nRead it: antiAim=1, aaValid=1 means the fake exists. noRecoil=1 means zero-punch runs." -ForegroundColor Green
