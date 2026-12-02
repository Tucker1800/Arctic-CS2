#Requires -Version 5.1
<#
.SYNOPSIS
    Places exactly one rage::Tick() immediately after the live
    camera_runtime::SetOptions call in InternalRuntime.cpp.

.DESCRIPTION
    The previous version used an "already inserted?" window of live.Index+4,
    but the insert lands at live.Index+4 (blank line + 2 comments + call), so
    the window missed it and a second Tick was added.

    This removes ALL Tick/Diagnose lines and the comment lines the patcher
    adds, then inserts one call. Idempotent.

    Backups: *.ticksite.bak
#>
[CmdletBinding()]
param([string]$Root = '', [switch]$Fix)

$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($Root)) {
    if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) { $Root = $PSScriptRoot }
    elseif (-not [string]::IsNullOrWhiteSpace($MyInvocation.MyCommand.Path)) {
        $Root = Split-Path -Path $MyInvocation.MyCommand.Path -Parent
    } else { $Root = (Get-Location).Path }
}
$Root = (Resolve-Path -Path $Root).Path.TrimEnd('\', '/')
$rel  = 'src/runtime/InternalRuntime.cpp'
$path = Join-Path -Path $Root -ChildPath $rel
if (-not (Test-Path -LiteralPath $path)) { throw "missing $rel" }

$raw    = (New-Object System.Text.UTF8Encoding($false, $false)).GetString([System.IO.File]::ReadAllBytes($path))
$isCrlf = $raw.Contains("`r`n")
$text   = $raw.Replace("`r`n", "`n")
$orig   = $text
$lines  = $text -split "`n"

Write-Host ("{0}: {1} lines, {2}" -f $rel, $lines.Count, $(if ($isCrlf) { 'CRLF' } else { 'LF' }))

# ---------------------------------------------------------------- find live
$liveIndex = -1
for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match 'camera_runtime::SetOptions' -and $lines[$i] -match 'misc\.cameraFov') {
        $liveIndex = $i
    }
}
if ($liveIndex -lt 0) {
    # fall back to the last SetOptions call
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match 'camera_runtime::SetOptions') { $liveIndex = $i }
    }
}
if ($liveIndex -lt 0) { throw "no camera_runtime::SetOptions call found in $rel" }

$indent = ([regex]::Match($lines[$liveIndex], '^\s*')).Value
Write-Host ("live SetOptions at L{0}, indent {1}" -f ($liveIndex + 1), $indent.Length)
Write-Host ("  {0}" -f $lines[$liveIndex].Trim())

# ------------------------------------------------------- strip every Tick
$dropRx = '^\s*rage::Tick\(\);\s*$|^\s*rage::Diagnose\(\);\s*$|rageDiagOnce|^\s*//\s*Rage owns the angle'
$removed = 0
$kept = New-Object System.Collections.Generic.List[string]
foreach ($line in $lines) {
    if ($line -match $dropRx) { $removed++; continue }
    $kept.Add($line)
}
Write-Host ("removed {0} Tick/Diagnose/comment line(s)" -f $removed)

# ------------------------------------------- re-find live in the new array
$arr = $kept.ToArray()
$liveIndex = -1
for ($i = 0; $i -lt $arr.Count; $i++) {
    if ($arr[$i] -match 'camera_runtime::SetOptions' -and $arr[$i] -match 'misc\.cameraFov') {
        $liveIndex = $i
    }
}
if ($liveIndex -lt 0) {
    for ($i = 0; $i -lt $arr.Count; $i++) {
        if ($arr[$i] -match 'camera_runtime::SetOptions') { $liveIndex = $i }
    }
}
if ($liveIndex -lt 0) { throw "live SetOptions vanished during strip" }

# ------------------------------------------------------------- insert once
$insert = @(
    '',
    ($indent + '// Rage polls its own bind key, so no shared input state is needed here.'),
    ($indent + 'rage::Tick();')
)
$out = New-Object System.Collections.Generic.List[string]
for ($i = 0; $i -lt $arr.Count; $i++) {
    $out.Add($arr[$i])
    if ($i -eq $liveIndex) { foreach ($l in $insert) { $out.Add($l) } }
}
$text = ($out -join "`n")
Write-Host ("inserted one rage::Tick() after L{0}" -f ($liveIndex + 1))

# ------------------------------------------------------------ include line
if ($text -notmatch '#include\s+"src/rage/RageBot\.hpp"') {
    $inc = $text -split "`n"
    $at = -1
    for ($i = 0; $i -lt $inc.Count; $i++) {
        if ($inc[$i] -match '^#include\s+"src/') { $at = $i; break }
    }
    if ($at -ge 0) {
        $list = New-Object System.Collections.Generic.List[string]
        for ($i = 0; $i -lt $inc.Count; $i++) {
            $list.Add($inc[$i])
            if ($i -eq $at) { $list.Add('#include "src/rage/RageBot.hpp"') }
        }
        $text = ($list -join "`n")
        Write-Host "added RageBot.hpp include"
    } else {
        Write-Host "WARNING: no src/ include found - add #include ""src/rage/RageBot.hpp"" by hand" -ForegroundColor Yellow
    }
} else {
    Write-Host "RageBot.hpp include already present"
}

# ------------------------------------------------------------------- write
Write-Host "`n=== write ==="
if ($text -eq $orig) {
    Write-Host "  nothing to change"
} elseif (-not $Fix) {
    Write-Host "  dry run - re-run with -Fix" -ForegroundColor Yellow
} else {
    $write = if ($isCrlf) { $text.Replace("`n", "`r`n") } else { $text }
    Copy-Item -LiteralPath $path -Destination ($path + '.ticksite.bak') -Force
    [System.IO.File]::WriteAllText($path, $write, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host ("  wrote {0} (backup: InternalRuntime.cpp.ticksite.bak)" -f $rel) -ForegroundColor Green
}

# ------------------------------------------------------------------ verify
$final = if ($Fix) {
    (New-Object System.Text.UTF8Encoding($false, $false)).GetString([System.IO.File]::ReadAllBytes($path)).Replace("`r`n","`n")
} else { $text }
$fl = $final -split "`n"

$ticks = @()
$sets  = @()
for ($i = 0; $i -lt $fl.Count; $i++) {
    if ($fl[$i] -match 'rage::Tick\(\);') { $ticks += ($i + 1) }
    if ($fl[$i] -match 'camera_runtime::SetOptions') {
        $sets += [pscustomobject]@{ Line = $i + 1; Live = ($fl[$i] -match 'misc\.cameraFov') }
    }
}
$liveLine = 0
foreach ($s in $sets) { if ($s.Live) { $liveLine = $s.Line } }
if ($liveLine -eq 0 -and $sets.Count -gt 0) { $liveLine = $sets[$sets.Count - 1].Line }

Write-Host "`n=== verify ==="
Write-Host ("  Tick count      : {0}  (lines: {1})" -f $ticks.Count, ($ticks -join ', '))
foreach ($s in $sets) {
    Write-Host ("  SetOptions L{0}{1}" -f $s.Line, $(if ($s.Live) { ' [LIVE]' } else { '' }))
}

$okCount  = ($ticks.Count -eq 1)
$okPlace  = ($okCount -and $liveLine -gt 0 -and $ticks[0] -gt $liveLine -and ($ticks[0] - $liveLine) -le 6)
$okInc    = [bool]($final -match '#include\s+"src/rage/RageBot\.hpp"')

Write-Host ("  {0} exactly one rage::Tick()" -f $(if ($okCount) { '[x]' } else { '[ ]' }))
Write-Host ("  {0} Tick sits within 6 lines after the live SetOptions" -f $(if ($okPlace) { '[x]' } else { '[ ]' }))
Write-Host ("  {0} RageBot.hpp included" -f $(if ($okInc) { '[x]' } else { '[ ]' }))

if ($okCount -and $okPlace -and $okInc) {
    Write-Host "`nCall site correct. Rebuild." -ForegroundColor Green
    Write-Host "`nContext around the call:" -ForegroundColor Cyan
    $from = [Math]::Max(0, $ticks[0] - 5)
    $to   = [Math]::Min($fl.Count - 1, $ticks[0] + 2)
    for ($i = $from; $i -le $to; $i++) {
        Write-Host ("  {0,4}: {1}" -f ($i + 1), $fl[$i])
    }
} else {
    Write-Host "`nStill wrong - paste the verify block above." -ForegroundColor Red
}
