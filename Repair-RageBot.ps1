#Requires -Version 5.1
<#
.SYNOPSIS
    Removes patch artifacts from RageBot.hpp so it compiles.

.DESCRIPTION
    Two artifacts, both from earlier patcher bugs:

      1. a literal "${1}" prefix on a statement (invalid C++).
      2. duplicated occlusion-probe blocks, each declaring
         "bool occlusionOk = false;" in the same scope -> C2086.

    Keeps exactly one probe block, strips every "${1}", ensures the shared
    globals are marked inline, and prints verification counts.

    Backups: *.botbak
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

$raw    = [System.Text.Encoding]::UTF8.GetString([System.IO.File]::ReadAllBytes($path))
$isCrlf = $raw.Contains("`r`n")
$text   = $raw.Replace("`r`n", "`n")
$orig   = $text
$lines  = $text -split "`n"

Write-Host ("{0}  ({1} lines, {2})" -f $rel, $lines.Count, $(if ($isCrlf) { 'CRLF' } else { 'LF' }))
Write-Host ""

# ---------------------------------------------------------------------------
# 1. literal ${1} artifacts
# ---------------------------------------------------------------------------
$artifactCount = ([regex]::Matches($text, [regex]::Escape('${1}'))).Count
Write-Host ("1. literal `${1} artifacts : {0}" -f $artifactCount)
if ($artifactCount -gt 0) {
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i].Contains('${1}')) {
            Write-Host ("   L{0}: {1}" -f ($i + 1), $lines[$i].Trim())
        }
    }
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if (-not $lines[$i].Contains('${1}')) { continue }
        $fixed = $lines[$i].Replace('${1}', '')
        # A stripped line lost its captured indentation; restore 4 spaces since
        # every artifact sits inside a function body.
        if ($fixed.Length -gt 0 -and $fixed[0] -ne ' ' -and $fixed[0] -ne "`t") {
            $fixed = '    ' + $fixed
        }
        $lines[$i] = $fixed
        Write-Host ("   L{0} -> {1}" -f ($i + 1), $fixed.Trim())
    }
} else {
    Write-Host "   none"
}

# ---------------------------------------------------------------------------
# 2. duplicate occlusion probe blocks
# ---------------------------------------------------------------------------
$starts = @()
for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match '^\s*bool occlusionOk = false;') { $starts += $i }
}
Write-Host ("`n2. occlusion probe blocks : {0}" -f $starts.Count)

$drop = New-Object 'System.Collections.Generic.HashSet[int]'
if ($starts.Count -gt 1) {
    # Keep the first, delete the rest (including their comment header and the
    # blank line above them, so the result reads naturally).
    for ($k = 1; $k -lt $starts.Count; $k++) {
        $s = $starts[$k]
        $e = -1
        for ($j = $s; $j -lt [Math]::Min($s + 12, $lines.Count); $j++) {
            if ($lines[$j] -match 'g_occlusionReady\.store\(occlusionOk') { $e = $j; break }
        }
        if ($e -lt 0) { continue }
        $b = $s
        while ($b -gt 0 -and ($lines[$b - 1] -match '^\s*//' -or $lines[$b - 1].Trim().Length -eq 0)) {
            $b--
        }
        for ($j = $b; $j -le $e; $j++) { [void]$drop.Add($j) }
        Write-Host ("   dropping L{0}-L{1}" -f ($b + 1), ($e + 1))
    }
    if ($drop.Count -gt 0) {
        $kept = New-Object System.Collections.Generic.List[string]
        for ($i = 0; $i -lt $lines.Count; $i++) {
            if (-not $drop.Contains($i)) { $kept.Add($lines[$i]) }
        }
        $lines = $kept.ToArray()
        Write-Host ("   kept 1 probe, removed {0} duplicate(s)" -f ($starts.Count - 1))
    }
} else {
    Write-Host "   single block (or none)"
}

# ---------------------------------------------------------------------------
# 3. shared globals must be inline (single definition across TUs)
# ---------------------------------------------------------------------------
Write-Host "`n3. shared globals"
$globalRx = '^\s*(?:inline\s+)?(std::vector\s*<[^>]*>|ShotRecord|std::atomic\s*<[^>]*>)\s+(g_[A-Za-z0-9_]+)'
for ($i = 0; $i -lt $lines.Count; $i++) {
    $m = [regex]::Match($lines[$i], $globalRx)
    if (-not $m.Success) { continue }
    $name = $m.Groups[2].Value
    $hasInline = $lines[$i] -match '^\s*inline\s+'
    if (-not $hasInline) {
        $lines[$i] = [regex]::Replace($lines[$i], '^(\s*)', '${1}inline ', 1)
        Write-Host ("   L{0}: added inline to {1}" -f ($i + 1), $name) -ForegroundColor Yellow
    } else {
        Write-Host ("   {0}: inline ok" -f $name)
    }
}

# ---------------------------------------------------------------------------
# 4. write
# ---------------------------------------------------------------------------
$text = $lines -join "`n"
if ($text -eq $orig) {
    Write-Host "`nNo changes needed." -ForegroundColor Green
} elseif ($Fix) {
    $out = if ($isCrlf) { $text.Replace("`n", "`r`n") } else { $text }
    Copy-Item -LiteralPath $path -Destination ($path + '.botbak') -Force
    [System.IO.File]::WriteAllText($path, $out, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host ("`nWrote {0} (backup: RageBot.hpp.botbak)" -f $rel) -ForegroundColor Green
} else {
    Write-Host "`nDry run. Re-run with -Fix." -ForegroundColor Yellow
}

# ---------------------------------------------------------------------------
# 5. verify against the written file
# ---------------------------------------------------------------------------
$finalText  = if ($Fix) { [System.IO.File]::ReadAllText($path).Replace("`r`n", "`n") } else { $text }
$finalLines = $finalText -split "`n"

Write-Host "`n=== verify ==="
$checks = [ordered]@{
    'no ${1} artifacts'            = (([regex]::Matches($finalText, [regex]::Escape('${1}'))).Count -eq 0)
    'one bool occlusionOk'         = (([regex]::Matches($finalText, 'bool occlusionOk = false;')).Count -eq 1)
    'one g_occlusionReady.store'   = (([regex]::Matches($finalText, 'g_occlusionReady\.store\(')).Count -eq 1)
    'occlusion gate present'       = $finalText.Contains('g_occlusionReady.load(std::memory_order_relaxed) ||')
    'toggle latch present'         = $finalText.Contains('toggleLatched')
    'key poll present'             = $finalText.Contains('KeyDownNow(settings.key)')
    'windows.h included'           = $finalText.Contains('#include <windows.h>')
    'no anonymous namespace'       = (-not $finalText.Contains('namespace rage {' + "`n" + 'namespace {'))
}
foreach ($k in $checks.Keys) {
    $mark = if ($checks[$k]) { '[x]' } else { '[ ]' }
    Write-Host ("  {0} {1}" -f $mark, $k)
}

Write-Host "`n=== key lines ==="
for ($i = 0; $i -lt $finalLines.Count; $i++) {
    if ($finalLines[$i] -match 'bool occlusionOk|g_occlusionReady\.(store|load)|toggleLatched|const bool active|const bool held|KeyDownNow\(int') {
        Write-Host ("  L{0}: {1}" -f ($i + 1), $finalLines[$i].TrimEnd())
    }
}

$fail = @($checks.Keys | Where-Object { -not $checks[$_] })
if ($fail.Count -eq 0) {
    Write-Host "`nAll checks pass. Rebuild." -ForegroundColor Green
} else {
    Write-Host ("`nFailed: {0}" -f ($fail -join ', ')) -ForegroundColor Yellow
}
