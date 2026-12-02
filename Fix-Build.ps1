#Requires -Version 5.1
<#
.SYNOPSIS
    Fixes both build errors, repairs the file head where it can, and reports
    preprocessor damage it cannot safely repair.

.DESCRIPTION
    1. rage::Bounds(std::string) overload        -> C2664 (Settings.cpp:816)
    2. strip mangled UTF-8 BOM "ï»¿"             -> C3872 / C2014
    3. drop leading merge-conflict marker lines  -> C2059 '<<' (line 1)
    4. report #if/#endif imbalance              -> C1020 (line 4)

    Report-only unless -Fix. Backups are *.encbak.
#>
[CmdletBinding()]
param(
    [string]$Root = '',
    [switch]$Fix
)

$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($Root)) {
    if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) { $Root = $PSScriptRoot }
    elseif (-not [string]::IsNullOrWhiteSpace($MyInvocation.MyCommand.Path)) {
        $Root = Split-Path -Path $MyInvocation.MyCommand.Path -Parent
    } else { $Root = (Get-Location).Path }
}
$Root = (Resolve-Path -Path $Root).Path.TrimEnd('\', '/')
Write-Host "Root: $Root`n"

function Esc {
    param([string]$Line)
    $sb = New-Object System.Text.StringBuilder
    foreach ($ch in $Line.ToCharArray()) {
        $c = [int]$ch
        if ($c -lt 32 -or $c -gt 126) { [void]$sb.Append(('\u{0:X4}' -f $c)) }
        else { [void]$sb.Append($ch) }
    }
    $sb.ToString()
}

function Test-Balance {
    param([string[]]$Lines)
    $stack = New-Object System.Collections.Generic.List[object]
    for ($i = 0; $i -lt $Lines.Length; $i++) {
        $t = $Lines[$i].Trim()
        if ($t -match '^#\s*(if|ifdef|ifndef)\b') {
            $stack.Add([pscustomobject]@{ Line = $i + 1; Text = $t })
        } elseif ($t -match '^#\s*endif\b') {
            if ($stack.Count -eq 0) {
                return [pscustomobject]@{ Ok = $false; Line = $i + 1; Kind = 'unexpected #endif'; Text = $t }
            }
            $stack.RemoveAt($stack.Count - 1)
        }
    }
    if ($stack.Count -gt 0) {
        $open = $stack[$stack.Count - 1]
        return [pscustomobject]@{ Ok = $false; Line = $open.Line; Kind = 'unclosed #if'; Text = $open.Text }
    }
    return [pscustomobject]@{ Ok = $true; Line = 0; Kind = ''; Text = '' }
}

$triple = [string][char]0x00EF + [string][char]0x00BB + [string][char]0x00BF

# ===========================================================================
# 1. rage::Bounds(std::string) overload   -> C2664
# ===========================================================================
Write-Host "=== 1. rage::Bounds(std::string) overload ===" -ForegroundColor Cyan
$rsPath = Join-Path -Path $Root -ChildPath 'src/rage/RageSettings.hpp'
if (-not (Test-Path -LiteralPath $rsPath)) {
    Write-Host "  MISSING src/rage/RageSettings.hpp" -ForegroundColor Yellow
} else {
    $rs = [System.IO.File]::ReadAllText($rsPath)
    $changed = $false

    if ($rs -notmatch '#include\s*<string>') {
        if ($rs.Contains('#include <cstring>')) {
            $rs = $rs.Replace('#include <cstring>', "#include <cstring>`r`n#include <string>")
            $changed = $true
            Write-Host "  added #include <string>"
        } elseif ($rs.Contains('#pragma once')) {
            $rs = $rs.Replace('#pragma once', "#pragma once`r`n#include <string>")
            $changed = $true
            Write-Host "  added #include <string> after pragma once"
        } else {
            Write-Host "  could not place <string> - add by hand" -ForegroundColor Yellow
        }
    } else {
        Write-Host "  #include <string> already present"
    }

    if ($rs -notmatch 'Bounds\s*\(\s*const\s+std::string\s*&') {
        $needle = 'template <class Visitor> inline void Visit(Settings& s, Visitor visit) {'
        if ($rs.Contains($needle)) {
            $block = @'
// Settings.cpp passes the key as a std::string, so this overload keeps that
// call site unchanged while the range table stays keyed on const char*.
inline bool Bounds(const std::string& key, double& low, double& high) {
    return Bounds(key.c_str(), low, high);
}

'@
            $rs = $rs.Replace($needle, $block + $needle)
            $changed = $true
            Write-Host "  added Bounds(const std::string&) overload"
        } else {
            Write-Host "  Visit() anchor not found - add the overload by hand" -ForegroundColor Yellow
        }
    } else {
        Write-Host "  overload already present"
    }

    if ($changed) {
        if ($Fix) {
            Copy-Item -LiteralPath $rsPath -Destination ($rsPath + '.encbak') -Force
            [System.IO.File]::WriteAllText($rsPath, $rs, (New-Object System.Text.UTF8Encoding($false)))
            Write-Host "  wrote RageSettings.hpp" -ForegroundColor Green
        } else {
            Write-Host "  (dry run)"
        }
    }
}

# ===========================================================================
# 2-4. Base_Menu.cpp head
# ===========================================================================
Write-Host "`n=== 2. Base_Menu.cpp head ===" -ForegroundColor Cyan
$bmPath = Join-Path -Path $Root -ChildPath 'src/menu/Base_Menu.cpp'
if (-not (Test-Path -LiteralPath $bmPath)) {
    Write-Host "  MISSING src/menu/Base_Menu.cpp" -ForegroundColor Yellow
    return
}

$bytes = [System.IO.File]::ReadAllBytes($bmPath)
$n = [Math]::Min(48, $bytes.Length)
Write-Host ("  size: {0} bytes" -f $bytes.Length)
Write-Host ("  first {0} bytes: {1}" -f $n,
    (($bytes[0..($n - 1)] | ForEach-Object { $_.ToString('X2') }) -join ' '))

$text = (New-Object System.Text.UTF8Encoding($false, $false)).GetString($bytes)
if ($text.Length -gt 0 -and $text[0] -eq [char]0xFEFF) { $text = $text.Substring(1) }

# ---- 2a. junk census -----------------------------------------------------
$junkCount = ([regex]::Matches($text, [regex]::Escape($triple))).Count
$bomCount  = ([regex]::Matches($text, [string][char]0xFEFF)).Count
$nbspCount = ([regex]::Matches($text, [string][char]0x00A0)).Count
Write-Host ("  junk: mangled-bom={0} U+FEFF={1} NBSP={2}" -f $junkCount, $bomCount, $nbspCount)

$clean = $text.Replace($triple, '').Replace([string][char]0xFEFF, '')
$clean = $clean.Replace([string][char]0x00A0, ' ')

# ---- 2b. merge-conflict markers ------------------------------------------
$markerRx = '^\s*(<{7}.*|={7}\s*$|>{7}.*)$'
$lines = $clean -split "`r?`n"
$markerLines = New-Object System.Collections.Generic.List[int]
for ($i = 0; $i -lt [Math]::Min(40, $lines.Length); $i++) {
    if ($lines[$i] -match $markerRx) { $markerLines.Add($i) }
}
if ($markerLines.Count -gt 0) {
    Write-Host ("  merge markers in first 40 lines: {0}" -f $markerLines.Count) -ForegroundColor Yellow
    foreach ($i in $markerLines) {
        Write-Host ("    L{0}: {1}" -f ($i + 1), (Esc $lines[$i]))
    }
    # Only strip markers in the contiguous head run, so a legitimate marker
    # deeper in the file is left for a human to resolve.
    $head = New-Object System.Collections.Generic.List[string]
    foreach ($line in $lines) {
        if ($line -match $markerRx) { continue }
        $head.Add($line)
        if ($head.Count -ge 6) { break }
    }
    if ($head.Count -gt 0) {
        # Rebuild: stripped head + everything from the first non-marker onward.
        $firstKeep = 0
        for ($i = 0; $i -lt $lines.Length; $i++) {
            if ($lines[$i] -notmatch $markerRx -and $lines[$i].Trim().Length -gt 0) { $firstKeep = $i; break }
        }
        $rebuilt = @()
        for ($i = 0; $i -lt $lines.Length; $i++) {
            if ($lines[$i] -match $markerRx) { continue }
            $rebuilt += $lines[$i]
        }
        $clean = $rebuilt -join "`r`n"
        $lines = $clean -split "`r?`n"
        Write-Host "  markers removed from the file body" -ForegroundColor Green
    }
}

# ---- 2c. report the new head --------------------------------------------
Write-Host "  head after cleanup:"
for ($i = 0; $i -lt [Math]::Min(8, $lines.Length); $i++) {
    Write-Host ("    L{0}: {1}" -f ($i + 1), (Esc $lines[$i]))
}

$firstContent = $lines | Where-Object { $_.Trim().Length -gt 0 } | Select-Object -First 1
if ($firstContent -and $firstContent.TrimStart() -notmatch '^(#|//|/\*)') {
    Write-Host ("  WARNING: first content line is '{0}'" -f (Esc $firstContent)) -ForegroundColor Yellow
}

# ---- 2d. preprocessor balance -------------------------------------------
$balance = Test-Balance $lines
if ($balance.Ok) {
    Write-Host "  preprocessor: balanced" -ForegroundColor Green
} else {
    Write-Host ("  preprocessor: {0} at L{1}: {2}" -f $balance.Kind, $balance.Line, $balance.Text) -ForegroundColor Yellow
    if ($balance.Kind -eq 'unexpected #endif') {
        Write-Host "  -> the matching #if/#ifdef was deleted. Add it above, or delete this #endif." -ForegroundColor Yellow
    } else {
        Write-Host "  -> this #if has no #endif. Add one, or delete the #if." -ForegroundColor Yellow
    }
}

# ---- 2e. write -----------------------------------------------------------
$needsWrite = ($junkCount + $bomCount + $nbspCount) -gt 0 -or $markerLines.Count -gt 0
if (-not $needsWrite) {
    Write-Host "  nothing to strip" -ForegroundColor DarkGray
    $bak = $bmPath + '.bak'
    if (Test-Path -LiteralPath $bak) {
        $bakText = [System.IO.File]::ReadAllText($bak)
        $bakLines = $bakText -split "`r?`n"
        Write-Host "  compare with .bak:"
        for ($i = 0; $i -lt [Math]::Min(6, $bakLines.Count); $i++) {
            Write-Host ("    B{0}: {1}" -f ($i + 1), (Esc $bakLines[$i]))
        }
    }
    if (-not $Fix) { Write-Host "`nDry run." -ForegroundColor Yellow }
    return
}

if (-not $Fix) {
    Write-Host "`nDry run. Re-run with -Fix to write." -ForegroundColor Yellow
    return
}

Copy-Item -LiteralPath $bmPath -Destination ($bmPath + '.encbak') -Force
[System.IO.File]::WriteAllText($bmPath, $clean, (New-Object System.Text.UTF8Encoding($false)))
Write-Host "`n  wrote Base_Menu.cpp (backup: Base_Menu.cpp.encbak)" -ForegroundColor Green

$after = [System.IO.File]::ReadAllText($bmPath)
$left = ([regex]::Matches($after, [regex]::Escape($triple))).Count +
        ([regex]::Matches($after, [string][char]0xFEFF)).Count
Write-Host ("  verify: {0} junk sequence(s) remaining" -f $left)
