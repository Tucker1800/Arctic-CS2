#Requires -Version 5.1
<#
.SYNOPSIS
    Finds and strips a mangled UTF-8 BOM from the files the patcher touched.

.DESCRIPTION
    A UTF-8 BOM (EF BB BF) decoded as Windows-1252 and re-encoded as UTF-8
    becomes the literal text U+00EF U+00BB U+00BF ("ï»¿"). MSVC reports that as
    'U+bb / U+bf not allowed in an identifier', plus a cascade of preprocessor
    errors because the first #include no longer starts with '#'.

    Without -Fix this only reports: first bytes and the first three lines with
    non-ASCII escaped. With -Fix it strips the prefix and rewrites clean UTF-8
    (no BOM), keeping a .encbak backup.

.EXAMPLE
    .\Repair-Encoding.ps1
    .\Repair-Encoding.ps1 -Fix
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
Write-Host "Root: $Root"

$targets = @(
    'src/menu/Base_Menu.cpp',
    'src/settings/Settings.cpp',
    'src/menu/Menu_State.hpp',
    'src/menu/NestedSidebar.hpp',
    'src/menu/PanelLayouts.hpp',
    'src/rage/RageSettings.hpp',
    'src/rage/RageBot.hpp',
    'src/rage/RageMenu.hpp'
)

# Characters that make up a mangled BOM, plus NBSP.
$junk = @([char]0xFEFF, [char]0x00EF, [char]0x00BB, [char]0x00BF, [char]0x00A0)

function Show-Escaped {
    param([string]$Line)
    $sb = New-Object System.Text.StringBuilder
    foreach ($ch in $Line.ToCharArray()) {
        $code = [int]$ch
        if ($code -lt 32 -or $code -gt 126) {
            [void]$sb.Append(('\u{0:X4}' -f $code))
        } else {
            [void]$sb.Append($ch)
        }
    }
    return $sb.ToString()
}

foreach ($rel in $targets) {
    $path = Join-Path -Path $Root -ChildPath $rel
    if (-not (Test-Path -LiteralPath $path)) {
        Write-Host ("`nMISSING  {0}" -f $rel) -ForegroundColor Yellow
        continue
    }

    $bytes = [System.IO.File]::ReadAllBytes($path)
    $show = [Math]::Min(16, $bytes.Length)
    $hex = ($bytes[0..($show - 1)] | ForEach-Object { $_.ToString('X2') }) -join ' '

    # Decode honouring a UTF-16 BOM if one is present, otherwise UTF-8.
    $text = $null
    if ($bytes.Length -ge 2 -and $bytes[0] -eq 0xFF -and $bytes[1] -eq 0xFE) {
        $text = [System.Text.Encoding]::Unicode.GetString($bytes, 2, $bytes.Length - 2)
        $encoding = 'UTF-16LE'
    } elseif ($bytes.Length -ge 2 -and $bytes[0] -eq 0xFE -and $bytes[1] -eq 0xFF) {
        $text = [System.Text.Encoding]::BigEndianUnicode.GetString($bytes, 2, $bytes.Length - 2)
        $encoding = 'UTF-16BE'
    } else {
        $text = (New-Object System.Text.UTF8Encoding($false, $false)).GetString($bytes)
        $encoding = 'UTF-8'
    }

    Write-Host ("`n{0}  ({1}, {2} bytes)" -f $rel, $encoding, $bytes.Length)
    Write-Host ("  first bytes: {0}" -f $hex)

    $lines = $text -split "`r?`n"
    for ($i = 0; $i -lt [Math]::Min(3, $lines.Count); $i++) {
        Write-Host ("  L{0}: {1}" -f ($i + 1), (Show-Escaped $lines[$i]))
    }

    # Count the leading junk run.
    $cut = 0
    while ($cut -lt $text.Length -and $junk -contains $text[$cut]) { $cut++ }

    if ($cut -eq 0) {
        Write-Host "  prefix: clean" -ForegroundColor DarkGray
        continue
    }

    Write-Host ("  prefix: {0} junk character(s) {1}" -f $cut,
        (($text.Substring(0, $cut).ToCharArray() | ForEach-Object { 'U+{0:X4}' -f [int]$_ }) -join ' ')) `
        -ForegroundColor Yellow

    if (-not $Fix) { continue }

    $clean = $text.Substring($cut)
    Copy-Item -LiteralPath $path -Destination ($path + '.encbak') -Force
    [System.IO.File]::WriteAllText($path, $clean, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host ("  FIXED: stripped {0} character(s), rewrote as UTF-8 without BOM" -f $cut) -ForegroundColor Green
    Write-Host ("  first line now: {0}" -f (Show-Escaped (($clean -split "`r?`n")[0])))
}

Write-Host ""
if (-not $Fix) {
    Write-Host "Report only. Re-run with -Fix to strip the prefixes." -ForegroundColor Yellow
} else {
    Write-Host "Done. Backups are *.encbak." -ForegroundColor Green
}
