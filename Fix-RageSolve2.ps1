#Requires -Version 5.1
<#
.SYNOPSIS
    Applies the Rage solve fixes with newline normalisation.

.DESCRIPTION
    RageBot.hpp is CRLF; here-string anchors are LF, so multi-line literal
    patches silently fail. This normalises to LF, patches with regexes that
    ignore indentation, converts back, then prints the patched regions so the
    result is verifiable.

    Patches:
      1. occlusion must adjust a shot, never veto it   (the reason nothing fires)
      2. toggle mode is edge-latched, not "always on"
      3. status distinguishes occlusion-off from no-target

    Backups: *.solvebak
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

$rel  = 'src/rage/RageBot.hpp'
$path = Join-Path -Path $Root -ChildPath $rel
if (-not (Test-Path -LiteralPath $path)) { throw "missing $rel under $Root" }

$bytes = [System.IO.File]::ReadAllBytes($path)
$raw   = [System.Text.Encoding]::UTF8.GetString($bytes)
$isCrlf = $raw.Contains("`r`n")
$text   = $raw.Replace("`r`n", "`n")
$orig   = $text

Write-Host ("{0}" -f $rel)
Write-Host ("  {0} bytes, newlines: {1}" -f $bytes.Length, $(if ($isCrlf) { 'CRLF' } else { 'LF' }))

# ---------------------------------------------------------------------------
# 1. occlusion gate
# ---------------------------------------------------------------------------
$gateRx = [regex]::new(
    '(?m)^(?<ind>[ \t]*)if \(occlusion::Visible\(\{eye\.x, eye\.y, eye\.z\}, \{sample\.x, sample\.y, sample\.z\}, enemy\.pawn\)\) \{',
    'Multiline')

if ($text -match 'g_occlusionReady\.load') {
    Write-Host "  SKIP  occlusion gate (already patched)"
} elseif ($gateRx.IsMatch($text)) {
    $text = $gateRx.Replace($text, {
        param($m)
        $i = $m.Groups['ind'].Value
        $i + "if (!g_occlusionReady.load(std::memory_order_relaxed) ||`n" +
        $i + "    occlusion::Visible({eye.x, eye.y, eye.z}, {sample.x, sample.y, sample.z}, enemy.pawn)) {"
    }, 1)
    Write-Host "  OK    occlusion gate" -ForegroundColor Green
} else {
    Write-Host "  MISS  occlusion gate" -ForegroundColor Red
}

# ---------------------------------------------------------------------------
# 2. toggle mode
# ---------------------------------------------------------------------------
$toggleRx = [regex]::new(
    '(?m)^(?<ind>[ \t]*)const bool active = settings\.enabled && \(settings\.mode == 1 \|\| held\);',
    'Multiline')

if ($text -match 'toggleLatched') {
    Write-Host "  SKIP  toggle mode (already patched)"
} elseif ($toggleRx.IsMatch($text)) {
    $text = $toggleRx.Replace($text, {
        param($m)
        $i = $m.Groups['ind'].Value
        $i + "// Mode 1 latches on the press edge. The old expression" + "`n" +
        $i + "// (mode == 1 || held) made toggle mode permanently on." + "`n" +
        $i + "static bool toggleLatched = false;" + "`n" +
        $i + "static bool keyWasDown = false;" + "`n" +
        $i + "if (settings.mode == 1) {" + "`n" +
        $i + "    if (held && !keyWasDown) toggleLatched = !toggleLatched;" + "`n" +
        $i + "    keyWasDown = held;" + "`n" +
        $i + "}" + "`n" +
        $i + "const bool active = settings.enabled && (settings.mode == 1 ? toggleLatched : held);"
    }, 1)
    Write-Host "  OK    toggle mode" -ForegroundColor Green
} else {
    Write-Host "  MISS  toggle mode" -ForegroundColor Red
}

# ---------------------------------------------------------------------------
# 3. status text
# ---------------------------------------------------------------------------
$statusRx = [regex]::new(
    '(?m)^(?<ind>[ \t]*)g_status = "Rage: no valid target";$',
    'Multiline')

if ($text -match 'Rage: no valid target \(occlusion off\)') {
    Write-Host "  SKIP  status text (already patched)"
} elseif ($statusRx.IsMatch($text)) {
    $text = $statusRx.Replace($text, {
        param($m)
        $i = $m.Groups['ind'].Value
        $i + "g_status = g_occlusionReady.load(std::memory_order_relaxed)" + "`n" +
        $i + "               ? `"Rage: no valid target`"" + "`n" +
        $i + "               : `"Rage: no valid target (occlusion off)`";"
    }, 1)
    Write-Host "  OK    status text" -ForegroundColor Green
} else {
    Write-Host "  MISS  status text" -ForegroundColor Red
}

# ---------------------------------------------------------------------------
# 4. ensure the readiness probe exists (single-line anchor, but verify)
# ---------------------------------------------------------------------------
if ($text -match 'g_occlusionReady\.store') {
    Write-Host "  SKIP  occlusion probe (already present)"
} else {
    $collectRx = [regex]::new(
        '(?m)^(?<ind>[ \t]*)Collect\(\*o, local, int\(localTeam\), eye, settings\.fov, settings\.maxDistance\);$',
        'Multiline')
    if ($collectRx.IsMatch($text)) {
        $text = $collectRx.Replace($text, {
            param($m)
            $i = $m.Groups['ind'].Value
            $m.Value + "`n`n" +
            $i + "// A point is trivially visible from itself, so a degenerate ray is the" + "`n" +
            $i + "// readiness test. If it fails, the BSP is unloaded and occlusion is off." + "`n" +
            $i + "bool occlusionOk = false;" + "`n" +
            $i + "__try { occlusionOk = occlusion::Visible({eye.x, eye.y, eye.z}, {eye.x, eye.y, eye.z}, local); }" + "`n" +
            $i + "__except (local_memory::Filter(GetExceptionCode())) { occlusionOk = false; }" + "`n" +
            $i + "g_occlusionReady.store(occlusionOk, std::memory_order_relaxed);"
        }, 1)
        Write-Host "  OK    occlusion probe" -ForegroundColor Green
    } else {
        Write-Host "  MISS  occlusion probe" -ForegroundColor Red
    }
}

# ---------------------------------------------------------------------------
# write + report
# ---------------------------------------------------------------------------
if ($text -eq $orig) {
    Write-Host "`nNo textual change." -ForegroundColor Yellow
} elseif ($Fix) {
    $out = if ($isCrlf) { $text.Replace("`n", "`r`n") } else { $text }
    Copy-Item -LiteralPath $path -Destination ($path + '.solvebak') -Force
    [System.IO.File]::WriteAllText($path, $out, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host ("`nWrote {0} (backup: RageBot.hpp.solvebak)" -f $rel) -ForegroundColor Green
} else {
    Write-Host "`nDry run. Re-run with -Fix." -ForegroundColor Yellow
}

# ---------------------------------------------------------------------------
# state report: show the actual patched regions
# ---------------------------------------------------------------------------
$final = if ($Fix -and $text -ne $orig) {
    if ($isCrlf) { $text.Replace("`n", "`r`n") } else { $text }
} else { $raw }
$lines = $final.Replace("`r`n", "`n") -split "`n"

Write-Host "`n=== state ==="
$markers = @{
    'occlusion gate patched' = 'g_occlusionReady.load'
    'occlusion probe'        = 'g_occlusionReady.store'
    'toggle latch'           = 'toggleLatched'
    'key poll (KeyDownNow)'  = 'KeyDownNow'
    'self-key poll defined'  = 'GetAsyncKeyState'
    'status variant'         = 'occlusion off'
}
foreach ($k in $markers.Keys) {
    $hit = $final.Contains($markers[$k])
    Write-Host ("  [{0}] {1}" -f $(if ($hit) { 'x' } else { ' ' }), $k)
}

Write-Host "`n=== relevant lines ==="
for ($i = 0; $i -lt $lines.Length; $i++) {
    if ($lines[$i] -match 'g_occlusionReady|toggleLatched|const bool active|no valid target|wallbang = false') {
        Write-Host ("  L{0}: {1}" -f ($i + 1), $lines[$i].TrimEnd())
    }
}
