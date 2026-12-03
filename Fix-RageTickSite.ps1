#Requires -Version 5.1
<#
.SYNOPSIS
    Moves rage::Tick() from the reset branch to the per-frame path, un-gates
    anti-aim, and adds a heartbeat written from inside Tick().

.DESCRIPTION
    rage::Tick() was inserted after the FIRST camera_runtime::SetOptions in
    InternalRuntime.cpp, which is the "reset" call (false, 90.f, false) inside
    a nested block - it does not run per frame. This moves the call to the
    live path (the call carrying misc.cameraFov), removes the old one, and
    writes %LOCALAPPDATA%\ArcticCS2\rage-heartbeat.txt every 60 ticks so
    "is Tick running" is answered by a file rather than a guess.

    Report-only unless -Fix. Backups: *.tickbak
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

function Read-Text([string]$rel) {
    $p = Join-Path -Path $Root -ChildPath $rel
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    return (New-Object System.Text.UTF8Encoding($false, $false)).GetString([System.IO.File]::ReadAllBytes($p))
}
function Write-Text([string]$rel, [string]$text) {
    $p = Join-Path -Path $Root -ChildPath $rel
    Copy-Item -LiteralPath $p -Destination ($p + '.tickbak') -Force
    [System.IO.File]::WriteAllText($p, $text, (New-Object System.Text.UTF8Encoding($false)))
}

$rtRel = 'src/runtime/InternalRuntime.cpp'
$botRel = 'src/rage/RageBot.hpp'
$rt = Read-Text $rtRel
$bot = Read-Text $botRel
if ($null -eq $rt) { throw "missing $rtRel" }
if ($null -eq $bot) { throw "missing $botRel" }

$rtCrlf  = $rt.Contains("`r`n")
$botCrlf = $bot.Contains("`r`n")
$rt  = $rt.Replace("`r`n", "`n")
$bot = $bot.Replace("`r`n", "`n")
$rtOrig  = $rt
$botOrig = $bot

# ===========================================================================
# 1. locate the live SetOptions call
# ===========================================================================
Write-Host "=== 1. call sites ===" -ForegroundColor Cyan
$rtLines = $rt -split "`n"
$setOpt = @()
for ($i = 0; $i -lt $rtLines.Count; $i++) {
    if ($rtLines[$i] -match 'camera_runtime::SetOptions') {
        $setOpt += [pscustomobject]@{
            Index = $i; Line = ($i + 1); Text = $rtLines[$i]
            Live  = ($rtLines[$i] -match 'misc\.cameraFov')
            Indent = ([regex]::Match($rtLines[$i], '^\s*')).Value
        }
    }
}
foreach ($s in $setOpt) {
    Write-Host ("  L{0} {1} {2}" -f $s.Line, $(if ($s.Live) { '[LIVE]' } else { '      ' }), $s.Text.Trim())
}

$live = $setOpt | Where-Object { $_.Live } | Select-Object -First 1
if (-not $live) { $live = $setOpt | Select-Object -Last 1 }
if (-not $live) { throw "no camera_runtime::SetOptions call found in $rtRel" }
Write-Host ("  chosen live site: L{0}" -f $live.Line) -ForegroundColor Green

$tickIndent = $live.Indent + '    '

# ===========================================================================
# 2. remove stale Tick / Diagnose lines before the live site
# ===========================================================================
$tickBefore = @()
for ($i = 0; $i -lt $rtLines.Count; $i++) {
    if ($i -ge $live.Index) { break }
    if ($rtLines[$i] -match 'rage::Tick\(\);|rage::Diagnose\(\)|rageDiagOnce|Rage reads rage::settings') {
        $tickBefore += $i
    }
}
Write-Host ("`n  stale Tick/Diagnose lines before L{0}: {1}" -f $live.Line, $tickBefore.Count)
foreach ($i in $tickBefore) { Write-Host ("    L{0}: {1}" -f ($i + 1), $rtLines[$i].Trim()) }

# ===========================================================================
# 3. rebuild InternalRuntime.cpp
# ===========================================================================
$newLines = New-Object System.Collections.Generic.List[string]
$alreadyAfter = $false
for ($i = 0; $i -lt $live.Index + 4 -and $i -lt $rtLines.Count; $i++) {
    if ($i -gt $live.Index -and $rtLines[$i] -match 'rage::Tick\(\);') { $alreadyAfter = $true }
}

for ($i = 0; $i -lt $rtLines.Count; $i++) {
    if ($tickBefore -contains $i) { continue }
    $newLines.Add($rtLines[$i])
    if ($i -eq $live.Index -and -not $alreadyAfter) {
        $newLines.Add('')
        $newLines.Add($tickIndent + '// Rage owns the angle only while its own bind is held, and polls the')
        $newLines.Add($tickIndent + '// key itself, so no shared input state is needed here.')
        $newLines.Add($tickIndent + 'rage::Tick();')
        Write-Host ("`n  inserted rage::Tick() after L{0}" -f $live.Line) -ForegroundColor Green
    }
}
$rt = ($newLines -join "`n")

# include, if absent
if ($rt -notmatch '#include\s+"src/rage/RageBot\.hpp"') {
    $incLines = $rt -split "`n"
    $target = -1
    for ($i = 0; $i -lt $incLines.Count; $i++) {
        if ($incLines[$i] -match '^#include\s+"src/' ) { $target = $i; break }
    }
    if ($target -ge 0) {
        $list = New-Object System.Collections.Generic.List[string]
        for ($i = 0; $i -lt $incLines.Count; $i++) {
            $list.Add($incLines[$i])
            if ($i -eq $target) { $list.Add('#include "src/rage/RageBot.hpp"') }
        }
        $rt = ($list -join "`n")
        Write-Host ("  inserted RageBot.hpp include after L{0}" -f ($target + 1)) -ForegroundColor Green
    } else {
        Write-Host "  WARNING: no src/ include found; add #include ""src/rage/RageBot.hpp"" by hand" -ForegroundColor Yellow
    }
} else {
    Write-Host "  RageBot.hpp include already present"
}

# ===========================================================================
# 4. RageBot.hpp: heartbeat + anti-aim before the entity gate
# ===========================================================================
Write-Host "`n=== 4. RageBot.hpp ===" -ForegroundColor Cyan

if ($bot.Contains('rage-heartbeat.txt')) {
    Write-Host "  heartbeat already present"
} else {
    $anchor = 'g_ticks.fetch_add(1, std::memory_order_relaxed);'
    $idx = $bot.IndexOf($anchor)
    if ($idx -lt 0) {
        Write-Host "  MISS: g_ticks.fetch_add line not found" -ForegroundColor Red
    } else {
        $lineEnd = $bot.IndexOf("`n", $idx)
        $beat = @'
    // Heartbeat written from inside Tick(): if this file exists, Tick() is
    // running. It answers "is the runtime calling us" without any patching at
    // the call site, and records the stage we stopped at.
    {
        static unsigned lastBeat = 0;
        const unsigned now = g_ticks.load(std::memory_order_relaxed);
        if (now - lastBeat >= 60 || lastBeat == 0) {
            lastBeat = now;
            std::ofstream beat("C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\rage-heartbeat.txt",
                               std::ios::trunc);
            if (beat) {
                beat << "ticks=" << now
                     << "\nstatus=" << g_status.load(std::memory_order_relaxed)
                     << "\ntargets=" << g_targetCount.load(std::memory_order_relaxed)
                     << "\nstride=0x" << std::hex << g_stride.load(std::memory_order_relaxed) << std::dec
                     << "\nocclusion=" << (g_occlusionReady.load(std::memory_order_relaxed) ? 1 : 0)
                     << "\nantiAim=" << (settings.antiAim ? 1 : 0)
                     << "\nrageEnabled=" << (settings.enabled ? 1 : 0)
                     << "\nmode=" << settings.mode << "\n";
            }
        }
    }
'@
        $bot = $bot.Insert($lineEnd + 1, "`n" + $beat)
        Write-Host "  heartbeat inserted" -ForegroundColor Green
    }
}

if ($bot.Contains('Anti-aim is independent of targets')) {
    Write-Host "  early anti-aim already present"
} else {
    $anchor2 = 'g_occlusionReady.store(OcclusionReady(eye, local), std::memory_order_relaxed);'
    $idx2 = $bot.IndexOf($anchor2)
    if ($idx2 -lt 0) {
        Write-Host "  MISS: occlusion store line not found" -ForegroundColor Red
    } else {
        $lineEnd2 = $bot.IndexOf("`n", $idx2)
        $aa = @'

    // Anti-aim is independent of targets: apply it here, before any
    // entity-list gate, so it still works when the entity decode fails.
    // The later calls in Tick() handle aaActiveWhenFiring.
    if (settings.antiAim && !settings.aaActiveWhenFiring)
        ApplyAntiAim(*o, eye);
'@
        $bot = $bot.Insert($lineEnd2 + 1, $aa)
        Write-Host "  early anti-aim inserted" -ForegroundColor Green
    }
}

# ===========================================================================
# 5. write
# ===========================================================================
Write-Host "`n=== write ==="
if ($rt -eq $rtOrig -and $bot -eq $botOrig) {
    Write-Host "  nothing to change" -ForegroundColor DarkGray
} elseif (-not $Fix) {
    Write-Host "  dry run - re-run with -Fix" -ForegroundColor Yellow
} else {
    if ($rt -ne $rtOrig) {
        $out = if ($rtCrlf) { $rt.Replace("`n", "`r`n") } else { $rt }
        Write-Text $rtRel $out
        Write-Host ("  wrote {0} (backup: InternalRuntime.cpp.tickbak)" -f $rtRel) -ForegroundColor Green
    }
    if ($bot -ne $botOrig) {
        $out = if ($botCrlf) { $bot.Replace("`n", "`r`n") } else { $bot }
        Write-Text $botRel $out
        Write-Host ("  wrote {0} (backup: RageBot.hpp.tickbak)" -f $botRel) -ForegroundColor Green
    }
}

# ===========================================================================
# 6. verify
# ===========================================================================
$rtFinal  = if ($Fix) { (Read-Text $rtRel).Replace("`r`n","`n") } else { $rt }
$botFinal = if ($Fix) { (Read-Text $botRel).Replace("`r`n","`n") } else { $bot }

Write-Host "`n=== verify ==="
$rtLinesF = $rtFinal -split "`n"
$tickLines = @()
for ($i = 0; $i -lt $rtLinesF.Count; $i++) {
    if ($rtLinesF[$i] -match 'rage::Tick\(\);') {
        $tickLines += [pscustomobject]@{ Line = $i + 1; Indent = ([regex]::Match($rtLinesF[$i],'^\s*')).Value.Length }
    }
}
$setLines = @()
for ($i = 0; $i -lt $rtLinesF.Count; $i++) {
    if ($rtLinesF[$i] -match 'camera_runtime::SetOptions') {
        $setLines += [pscustomobject]@{ Line = $i + 1; Live = ($rtLinesF[$i] -match 'misc\.cameraFov') }
    }
}
$liveLine = ($setLines | Where-Object { $_.Live } | Select-Object -First 1).Line
$tickOk = $tickLines.Count -eq 1 -and $liveLine -and ($tickLines[0].Line -gt $liveLine) -and (($tickLines[0].Line - $liveLine) -lt 10)

$checks = [ordered]@{
    'single rage::Tick()'          = ($tickLines.Count -eq 1)
    'Tick after live SetOptions'   = [bool]$tickOk
    'RageBot.hpp included'         = ($rtFinal -match '#include\s+"src/rage/RageBot\.hpp"')
    'heartbeat present'            = $botFinal.Contains('rage-heartbeat.txt')
    'early anti-aim present'       = $botFinal.Contains('Anti-aim is independent of targets')
    'no duplicate occlusionOk'     = (([regex]::Matches($botFinal,'bool occlusionOk')).Count -eq 1)
}
foreach ($k in $checks.Keys) {
    Write-Host ("  {0} {1}" -f $(if ($checks[$k]) { '[x]' } else { '[ ]' }), $k)
}
foreach ($t in $tickLines) { Write-Host ("  Tick at L{0} (indent {1})" -f $t.Line, $t.Indent) }
foreach ($s in $setLines) { Write-Host ("  SetOptions at L{0}{1}" -f $s.Line, $(if ($s.Live) { ' [LIVE]' } else { '' })) }
$bad = @($checks.Keys | Where-Object { -not $checks[$_] })
if ($bad.Count -eq 0) { Write-Host "`nAll checks pass. Rebuild." -ForegroundColor Green }
else { Write-Host ("`nFAILED: {0}" -f ($bad -join ', ')) -ForegroundColor Red }
