#Requires -Version 5.1
<#
.SYNOPSIS
    Resolves the CurrentFov / CurrentYaw mismatch and audits RageMenu.hpp
    against RageBot.hpp for any other undefined identifier.

.DESCRIPTION
    1. adds CurrentFov() to RageBot.hpp as an alias of CurrentYaw()
    2. relabels the menu readout from "fov" to "yaw" (it prints a yaw)
    3. scans RageMenu.hpp for capitalized function calls and reports every
       name that is not defined in RageBot.hpp / RageSettings.hpp / RageMenu.hpp

    Report-only unless -Fix. Backups: *.idbak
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

function Get-Text {
    param([string]$File)
    $p = Join-Path -Path $Root -ChildPath $File
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    return [System.Text.Encoding]::UTF8.GetString([System.IO.File]::ReadAllBytes($p))
}
function Save-Text {
    param([string]$File, [string]$Text)
    $p = Join-Path -Path $Root -ChildPath $File
    Copy-Item -LiteralPath $p -Destination ($p + '.idbak') -Force
    [System.IO.File]::WriteAllText($p, $Text, (New-Object System.Text.UTF8Encoding($false)))
}

$botRel  = 'src/rage/RageBot.hpp'
$menuRel = 'src/rage/RageMenu.hpp'
$setRel  = 'src/rage/RageSettings.hpp'

foreach ($r in @($botRel, $menuRel, $setRel)) {
    $p = Join-Path -Path $Root -ChildPath $r
    if (-not (Test-Path -LiteralPath $p)) { throw "missing $r under $Root" }
}

# ===========================================================================
# 1. CurrentFov() alias
# ===========================================================================
Write-Host "=== 1. CurrentFov() alias ===" -ForegroundColor Cyan
$bot = Get-Text $botRel
$botOrig = $bot

if ($bot -match 'inline\s+float\s+CurrentFov\s*\(') {
    Write-Host "  already present"
} else {
    $rx = [regex]::new('(?m)^(inline float CurrentYaw\(\)[^\r\n]*)$')
    $m = $rx.Match($bot)
    if ($m.Success) {
        $nl = if ($bot.Contains("`r`n")) { "`r`n" } else { "`n" }
        $insert = $m.Value + $nl +
            'inline float CurrentFov() { return g_currentYaw.load(std::memory_order_relaxed); }  // menu readout name'
        $bot = $bot.Remove($m.Index, $m.Length).Insert($m.Index, $insert)
        Write-Host "  inserted after CurrentYaw()" -ForegroundColor Green
    } else {
        Write-Host "  ANCHOR MISSED: no 'inline float CurrentYaw()' line" -ForegroundColor Red
        Write-Host "  add this by hand, next to the other accessors:"
        Write-Host '    inline float CurrentFov() { return g_currentYaw.load(std::memory_order_relaxed); }'
    }
}

if ($bot -ne $botOrig) {
    if ($Fix) { Save-Text $botRel $bot; Write-Host "  wrote $botRel" -ForegroundColor Green }
    else { Write-Host "  (dry run)" }
}

# ===========================================================================
# 2. menu readout label
# ===========================================================================
Write-Host "`n=== 2. readout label ===" -ForegroundColor Cyan
$menu = Get-Text $menuRel
$menuOrig = $menu

if ($menu.Contains('fov %.0f')) {
    $menu = $menu.Replace('fov %.0f', 'yaw %.0f')
    Write-Host "  'fov %.0f' -> 'yaw %.0f'"
} elseif ($menu.Contains('yaw %.0f')) {
    Write-Host "  already 'yaw %.0f'"
} else {
    Write-Host "  no 'fov %.0f' in the readout (already changed, or different text)"
}

if ($menu -ne $menuOrig) {
    if ($Fix) { Save-Text $menuRel $menu; Write-Host "  wrote $menuRel" -ForegroundColor Green }
    else { Write-Host "  (dry run)" }
}

# ===========================================================================
# 3. identifier audit
# ===========================================================================
Write-Host "`n=== 3. identifier audit ===" -ForegroundColor Cyan

$callRx = [regex]::new('(?<![:\w.])([A-Z][A-Za-z0-9_]*)\s*\(')
$defRx  = [regex]::new('(?m)^\s*(?:inline\s+)?(?:[\w:]+(?:<[^;{}()]*>)?[\s\*&]+)+([A-Z][A-Za-z0-9_]*)\s*\(')

$whitelist = @('IM_ARRAYSIZE', 'ImVec2', 'ImVec4', 'FLT_MAX', 'UINT_MAX')

$defined = New-Object 'System.Collections.Generic.HashSet[string]'
foreach ($src in @((Get-Text $botRel), (Get-Text $setRel), (Get-Text $menuRel))) {
    if ($null -eq $src) { continue }
    foreach ($m in $defRx.Matches($src)) { [void]$defined.Add($m.Groups[1].Value) }
}
foreach ($name in $whitelist) { [void]$defined.Add($name) }

$report = @{}
$currentMenu = if ($Fix) { Get-Text $menuRel } else { $menu }
foreach ($m in $callRx.Matches($currentMenu)) {
    $name = $m.Groups[1].Value
    if ($defined.Contains($name)) { continue }
    if (-not $report.ContainsKey($name)) {
        $lineNo = ($currentMenu.Substring(0, $m.Index) -split "`n").Count
        $report[$name] = $lineNo
    }
}

if ($report.Count -eq 0) {
    Write-Host "  every capitalized call in RageMenu.hpp resolves" -ForegroundColor Green
} else {
    Write-Host "  unresolved names:" -ForegroundColor Yellow
    foreach ($name in ($report.Keys | Sort-Object)) {
        Write-Host ("    {0}  (first use: L{1})" -f $name, $report[$name])
    }
}

# ===========================================================================
# 4. summary
# ===========================================================================
Write-Host "`n=== summary ==="
$botFinal  = if ($Fix) { Get-Text $botRel } else { $bot }
$menuFinal = if ($Fix) { Get-Text $menuRel } else { $menu }
$checks = [ordered]@{
    'RageBot defines CurrentFov'  = ($botFinal -match 'inline\s+float\s+CurrentFov\s*\(')
    'RageBot defines CurrentYaw'  = ($botFinal -match 'inline\s+float\s+CurrentYaw\s*\(')
    'RageBot defines Status'      = ($botFinal -match 'inline\s+const char\*\s+Status\s*\(')
    'RageBot defines TargetCount' = ($botFinal -match 'inline\s+int\s+TargetCount\s*\(')
    'RageMenu calls exist'        = ($report.Count -eq 0)
}
foreach ($k in $checks.Keys) {
    Write-Host ("  {0} {1}" -f $(if ($checks[$k]) { '[x]' } else { '[ ]' }), $k)
}

if (-not $Fix) { Write-Host "`nDry run. Re-run with -Fix." -ForegroundColor Yellow }
else { Write-Host "`nBackups: *.idbak" -ForegroundColor Green }
