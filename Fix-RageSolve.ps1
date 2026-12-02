#Requires -Version 5.1
<#
.SYNOPSIS
    Fixes the two reasons Rage does nothing: occlusion vetoing every shot, and
    the activation/toggle path.

.DESCRIPTION
    1. windows.h include (GetAsyncKeyState / GetTickCount64 had no guarantee)
    2. g_occlusionReady flag; occlusion no longer gates when BSP is unloaded
    3. edge-triggered toggle mode (mode 1 used to mean "always on")
    4. status text says which of the two is happening

    Report-only unless -Fix. Backups: *.solvebak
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
$file = 'src/rage/RageBot.hpp'
$path = Join-Path -Path $Root -ChildPath $file
if (-not (Test-Path -LiteralPath $path)) { throw "missing $file under $Root" }

$text = [System.IO.File]::ReadAllText($path)
$orig = $text
$log  = New-Object System.Collections.Generic.List[string]

function Apply-Literal {
    param([string]$Name, [string]$Find, [string]$Replace)
    if (-not $script:text.Contains($Find)) { $script:log.Add("SKIP  $Name (anchor not found)"); return }
    $n = ([regex]::Matches($script:text, [regex]::Escape($Find))).Count
    if ($n -gt 1) { $script:log.Add("SKIP  $Name ($n matches)"); return }
    $script:text = $script:text.Replace($Find, $Replace)
    $script:log.Add("OK    $Name")
}

# --- 1. windows.h ---------------------------------------------------------
if ($text -notmatch '#include\s*<windows\.h>') {
    Apply-Literal 'windows.h include' `
        '#include "src/visuals/esp/Occlusion.hpp"' `
        "#include `"src/visuals/esp/Occlusion.hpp`"`r`n#ifndef NOMINMAX`r`n#define NOMINMAX`r`n#endif`r`n#include <windows.h>"
} else {
    $log.Add('SKIP  windows.h include (already present)')
}

# --- 2. occlusion readiness flag -----------------------------------------
if ($text -match 'g_occlusionReady') {
    $log.Add('SKIP  g_occlusionReady (already present)')
} else {
    $m = [regex]::Match($text, '(?m)^.*g_holding\{false\};.*$')
    if ($m.Success) {
        $nl = if ($text -match "`r`n") { "`r`n" } else { "`n" }
        Apply-Literal 'g_occlusionReady global' $m.Value `
            ($m.Value + $nl + 'inline std::atomic<bool> g_occlusionReady{true};')
    } else {
        $log.Add('SKIP  g_occlusionReady global (g_holding line not found)')
    }
}

# --- 3. occlusion must not veto a candidate -------------------------------
Apply-Literal 'occlusion gate' `
'                bool wallbang = false;
                if (occlusion::Visible({eye.x, eye.y, eye.z}, {sample.x, sample.y, sample.z}, enemy.pawn)) {
                    // visible
                } else if (settings.wallbang) {
                    wallbang = true;
                } else {
                    continue;
                }' `
'                bool wallbang = false;
                // Occlusion adjusts a shot, it must never veto one. When the BSP
                // is not loaded Visible() is false for every pair, which used to
                // reject every candidate and leave Rage permanently idle.
                if (!g_occlusionReady.load(std::memory_order_relaxed) ||
                    occlusion::Visible({eye.x, eye.y, eye.z}, {sample.x, sample.y, sample.z}, enemy.pawn)) {
                    // visible, or occlusion unavailable
                } else if (settings.wallbang) {
                    wallbang = true;
                } else {
                    continue;
                }'

# --- 4. probe occlusion readiness once per tick --------------------------
Apply-Literal 'occlusion probe' `
'    Collect(*o, local, int(localTeam), eye, settings.fov, settings.maxDistance);' `
'    Collect(*o, local, int(localTeam), eye, settings.fov, settings.maxDistance);

    // A point is trivially visible from itself, so a degenerate ray is the
    // readiness test. If it fails, the BSP is unloaded and occlusion is off.
    bool occlusionOk = false;
    __try { occlusionOk = occlusion::Visible({eye.x, eye.y, eye.z}, {eye.x, eye.y, eye.z}, local); }
    __except (local_memory::Filter(GetExceptionCode())) { occlusionOk = false; }
    g_occlusionReady.store(occlusionOk, std::memory_order_relaxed);'

# --- 5. toggle mode: edge triggered --------------------------------------
$toggleFind = @'
    const bool held = g_holding.load(std::memory_order_relaxed) || KeyDownNow(settings.key);
    const bool active = settings.enabled && (settings.mode == 1 || held);
'@
$toggleRepl = @'
    const bool held = g_holding.load(std::memory_order_relaxed) || KeyDownNow(settings.key);
    // Mode 1 is a real toggle: latch on the press edge. The old expression
    // (mode == 1 || held) made toggle mode permanently on.
    static bool toggleLatched = false;
    static bool keyWasDown = false;
    if (settings.mode == 1) {
        if (held && !keyWasDown) toggleLatched = !toggleLatched;
        keyWasDown = held;
    }
    const bool active = settings.enabled && (settings.mode == 1 ? toggleLatched : held);
'@
Apply-Literal 'toggle mode' $toggleFind $toggleRepl

# --- 6. status distinguishes the two failures ----------------------------
Apply-Literal 'status text' `
'        g_status = "Rage: no valid target";' `
'        g_status = g_occlusionReady.load(std::memory_order_relaxed)
                       ? "Rage: no valid target"
                       : "Rage: no valid target (occlusion off)";'

# --- report --------------------------------------------------------------
$log | ForEach-Object { Write-Host "  $_" }
if ($text -eq $orig) { Write-Host "`nNo changes." -ForegroundColor Yellow; return }
if (-not $Fix) { Write-Host "`nDry run. Re-run with -Fix." -ForegroundColor Yellow; return }

Copy-Item -LiteralPath $path -Destination ($path + '.solvebak') -Force
[System.IO.File]::WriteAllText($path, $text, (New-Object System.Text.UTF8Encoding($false)))
Write-Host "`nWrote $file (backup: RageBot.hpp.solvebak)" -ForegroundColor Green
