<#
.SYNOPSIS  Reports the live CreateMove hook path, rage heartbeat flags, and
           whether the punch/spread fields resolve in the schema.
#>
[CmdletBinding()]
param([string]$Root = (Get-Location).Path)
$ErrorActionPreference = 'SilentlyContinue'

function Find-One([string]$name) {
    $roots = @("$env:LOCALAPPDATA\ArcticCS2", "$env:APPDATA\ArcticCS2", (Join-Path $Root '.artifacts'), $Root)
    foreach ($r in $roots) {
        if (-not (Test-Path -LiteralPath $r)) { continue }
        $f = Get-ChildItem -LiteralPath $r -Recurse -File -Filter $name -ErrorAction SilentlyContinue |
             Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if ($f) { return $f }
    }
    return $null
}

Write-Host "=== Rage triage ===`n" -ForegroundColor Cyan

$beat = Find-One 'rage-heartbeat.txt'
if ($beat) {
    Write-Host ("Heartbeat ({0})" -f $beat.LastWriteTime) -ForegroundColor Cyan
    Get-Content -LiteralPath $beat.FullName
    Write-Host ''
    $text = Get-Content -LiteralPath $beat.FullName -Raw
    if ($text -match 'status=.*input hook ready') { Write-Host 'Hook: GATHER-MOVEMENT input path (OnCreateMove is NOT installed)' -ForegroundColor Yellow }
    elseif ($text -match 'status=.*frame input ready') { Write-Host 'Hook: FRAME movement path (OnCreateMove is NOT installed)' -ForegroundColor Yellow }
    elseif ($text -match 'status=.*hook ready') { Write-Host 'Hook: legacy dwCreateMove (OnCreateMove is live)' -ForegroundColor Green }
    if ($text -match 'aaValid=1') { Write-Host 'Fake angle: computed' -ForegroundColor Green }
    else { Write-Host 'Fake angle: NOT computed - AA cannot work' -ForegroundColor Red }
} else {
    Write-Host 'No rage-heartbeat.txt - is the game running with the module injected?' -ForegroundColor Red
}

$mb = Join-Path $Root 'src\movement\BunnyHop.cpp'
if (Test-Path -LiteralPath $mb) {
    Write-Host "`nDetours in BunnyHop.cpp:" -ForegroundColor Cyan
    Select-String -Path $mb -Pattern '__fastcall\s+\w+\s*\(.*\)|original\s*\(' |
        Select-Object LineNumber, Line | Format-Table -AutoSize -Wrap
}

$rb = Join-Path $Root 'src\rage\RageBot.hpp'
if (Test-Path -LiteralPath $rb) {
    Write-Host "`nField fallbacks present in RageBot.hpp:" -ForegroundColor Cyan
    foreach ($n in 'm_pAimPunchServices','m_aimPunchAngle','m_aimPunchCache','m_fAccuracyPenalty','m_flSpread') {
        $c = (Select-String -Path $rb -Pattern $n).Count
        Write-Host ("  {0,-24} {1}" -f $n, $c)
    }
}

$diag = Find-One 'rage-diag.txt'
if ($diag) {
    Write-Host "`nDiag tail:" -ForegroundColor Cyan
    Get-Content -LiteralPath $diag.FullName -Tail 6
}
