#Requires -Version 5.1
<#
.SYNOPSIS
    Adds CurrentFov() to RageBot.hpp without relying on line-ending-sensitive
    regex anchors, and reports the accessor block.

.DESCRIPTION
    The previous attempt used (?m)^...$ which cannot match a CRLF line in
    .NET (the \r sits between [^\r\n]* and $). This uses IndexOf, so it works
    with either line ending.

    Fallback chain if 'CurrentYaw' is absent:
        CurrentYaw()      -> insert alias after it
        g_currentYaw.load -> insert a full function before Release()
        neither           -> dump every 'inline ' line so the state is visible

    Backups: *.cfbak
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

$botRel  = 'src/rage/RageBot.hpp'
$menuRel = 'src/rage/RageMenu.hpp'
$botPath = Join-Path -Path $Root -ChildPath $botRel
$menuPath= Join-Path -Path $Root -ChildPath $menuRel

$botBytes = [System.IO.File]::ReadAllBytes($botPath)
$botRaw   = (New-Object System.Text.UTF8Encoding($false, $false)).GetString($botBytes)
$isCrlf   = $botRaw.Contains("`r`n")
$bot      = $botRaw.Replace("`r`n", "`n")
$orig     = $bot

Write-Host ("{0}: {1} bytes, {2} lines, {3}" -f $botRel, $botBytes.Length,
    ($bot -split "`n").Count, $(if ($isCrlf) { 'CRLF' } else { 'LF' }))

# ---------------------------------------------------------------------------
# what does the file actually contain?
# ---------------------------------------------------------------------------
Write-Host "`n=== accessor block ==="
$lineNo = 0
foreach ($line in ($bot -split "`n")) {
    $lineNo++
    $t = $line.Trim()
    if ($t -match '^inline\s+(void|bool|int|float|const char\*|unsigned)\s+(SetEnabled|SetHolding|Status|TargetCount|CurrentYaw|CurrentFov|OcclusionAvailable|Ticks|Release)\s*\(') {
        Write-Host ("  L{0}: {1}" -f $lineNo, $t)
    }
}

Write-Host "`n=== presence ==="
$hasYaw  = $bot.Contains('inline float CurrentYaw()')
$hasFov  = $bot.Contains('inline float CurrentFov()')
$hasGVar = $bot.Contains('g_currentYaw')
Write-Host ("  inline float CurrentYaw() : {0}" -f $(if ($hasYaw) { 'yes' } else { 'NO' }))
Write-Host ("  inline float CurrentFov() : {0}" -f $(if ($hasFov) { 'yes' } else { 'NO' }))
Write-Host ("  g_currentYaw present      : {0}" -f $(if ($hasGVar) { 'yes' } else { 'NO' }))

# ---------------------------------------------------------------------------
# insert the alias
# ---------------------------------------------------------------------------
$alias = 'inline float CurrentFov() { return g_currentYaw.load(std::memory_order_relaxed); }  // menu readout name'
$applied = $false
$method = ''

if ($hasFov) {
    Write-Host "`n  alias already present"
    $applied = $true
    $method = 'already'
} elseif ($hasYaw) {
    $idx = $bot.IndexOf('inline float CurrentYaw()')
    $lineEnd = $bot.IndexOf("`n", $idx)
    if ($lineEnd -lt 0) { $lineEnd = $bot.Length - 1 }
    $bot = $bot.Insert($lineEnd + 1, $alias + "`n")
    $applied = $true
    $method = 'inserted after CurrentYaw'
} elseif ($hasGVar) {
    $anchor = 'inline void Release()'
    $idx = $bot.IndexOf($anchor)
    if ($idx -ge 0) {
        $bot = $bot.Insert($idx, $alias + "`n")
        $applied = $true
        $method = 'inserted before Release()'
    } else {
        $close = $bot.LastIndexOf('} // namespace rage')
        if ($close -ge 0) {
            $bot = $bot.Insert($close, $alias + "`n")
            $applied = $true
            $method = 'inserted before namespace close'
        }
    }
} else {
    Write-Host "`n  no CurrentYaw and no g_currentYaw - file is an older version" -ForegroundColor Red
    Write-Host "  run Write-RageBot3.ps1 first, then this script." -ForegroundColor Yellow
}

if ($applied) { Write-Host ("`n  {0}" -f $method) -ForegroundColor Green }

# ---------------------------------------------------------------------------
# menu label: it prints a yaw, not a fov
# ---------------------------------------------------------------------------
$menuBytes = [System.IO.File]::ReadAllBytes($menuPath)
$menuRaw   = (New-Object System.Text.UTF8Encoding($false, $false)).GetString($menuBytes)
$menuCrlf  = $menuRaw.Contains("`r`n")
$menu      = $menuRaw.Replace("`r`n", "`n")
$menuOrig  = $menu

if ($menu.Contains('fov %.0f')) {
    $menu = $menu.Replace('fov %.0f', 'yaw %.0f')
    Write-Host "  menu: 'fov %.0f' -> 'yaw %.0f'"
} elseif ($menu.Contains('yaw %.0f')) {
    Write-Host "  menu: already 'yaw %.0f'"
} else {
    Write-Host "  menu: no 'fov %.0f' found"
}

# ---------------------------------------------------------------------------
# identifier audit
# ---------------------------------------------------------------------------
Write-Host "`n=== identifier audit ==="
$defs = New-Object 'System.Collections.Generic.HashSet[string]'
$defRx = [regex]::new('(?:inline\s+)?(?:const\s+)?(?:void|bool|int|float|unsigned|std::uintptr_t|const char\s*\*|Vec3|Enemy\s*\*|PlayerState\s*&|Solution\s*&)\s+([A-Z][A-Za-z0-9_]*)\s*\(')
foreach ($src in @($bot, $menu, (Get-Content -Raw (Join-Path $Root 'src/rage/RageSettings.hpp')))) {
    if ($null -eq $src) { continue }
    foreach ($m in $defRx.Matches($src)) { [void]$defs.Add($m.Groups[1].Value) }
}
foreach ($n in @('IM_ARRAYSIZE','ImVec2','ImVec4','FLT_MAX')) { [void]$defs.Add($n) }

$callRx = [regex]::new('(?<![:\w.])([A-Z][A-Za-z0-9_]*)\s*\(')
$missing = @{}
foreach ($m in $callRx.Matches($menu)) {
    $n = $m.Groups[1].Value
    if ($defs.Contains($n)) { continue }
    if (-not $missing.ContainsKey($n)) {
        $ln = ($menu.Substring(0, $m.Index) -split "`n").Count
        $missing[$n] = $ln
    }
}
if ($missing.Count -eq 0) {
    Write-Host "  every capitalized call in RageMenu.hpp resolves" -ForegroundColor Green
} else {
    foreach ($n in ($missing.Keys | Sort-Object)) {
        Write-Host ("  UNRESOLVED {0} (first use L{1})" -f $n, $missing[$n]) -ForegroundColor Yellow
    }
}

# ---------------------------------------------------------------------------
# write
# ---------------------------------------------------------------------------
Write-Host "`n=== write ==="
if ($bot -eq $orig -and $menu -eq $menuOrig) {
    Write-Host "  nothing to change"
} elseif (-not $Fix) {
    Write-Host "  dry run - re-run with -Fix"
} else {
    if ($bot -ne $orig) {
        $outB = if ($isCrlf) { $bot.Replace("`n", "`r`n") } else { $bot }
        Copy-Item -LiteralPath $botPath -Destination ($botPath + '.cfbak') -Force
        [System.IO.File]::WriteAllText($botPath, $outB, (New-Object System.Text.UTF8Encoding($false)))
        Write-Host ("  wrote {0} (backup: RageBot.hpp.cfbak)" -f $botRel) -ForegroundColor Green
    }
    if ($menu -ne $menuOrig) {
        $outM = if ($menuCrlf) { $menu.Replace("`n", "`r`n") } else { $menu }
        Copy-Item -LiteralPath $menuPath -Destination ($menuPath + '.cfbak') -Force
        [System.IO.File]::WriteAllText($menuPath, $outM, (New-Object System.Text.UTF8Encoding($false)))
        Write-Host ("  wrote {0} (backup: RageMenu.hpp.cfbak)" -f $menuRel) -ForegroundColor Green
    }
}

# ---------------------------------------------------------------------------
# verify
# ---------------------------------------------------------------------------
$final = if ($Fix) {
    (New-Object System.Text.UTF8Encoding($false, $false)).GetString([System.IO.File]::ReadAllBytes($botPath))
} else { $bot }
Write-Host "`n=== verify ==="
Write-Host ("  {0} CurrentFov defined" -f $(if ($final -match 'inline\s+float\s+CurrentFov\s*\(') { '[x]' } else { '[ ]' }))
Write-Host ("  {0} CurrentYaw defined" -f $(if ($final -match 'inline\s+float\s+CurrentYaw\s*\(') { '[x]' } else { '[ ]' }))
Write-Host ("  {0} g_currentYaw present" -f $(if ($final.Contains('g_currentYaw')) { '[x]' } else { '[ ]' }))
