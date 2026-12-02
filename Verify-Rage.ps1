#Requires -Version 5.1
[CmdletBinding()]
param([string]$Root = '')

$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($Root)) {
    if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) { $Root = $PSScriptRoot }
    elseif (-not [string]::IsNullOrWhiteSpace($MyInvocation.MyCommand.Path)) {
        $Root = Split-Path -Path $MyInvocation.MyCommand.Path -Parent
    } else { $Root = (Get-Location).Path }
}
$Root = (Resolve-Path -Path $Root).Path.TrimEnd('\', '/')
Write-Host "Root: $Root`n"

function Get-Text {
    param([string]$File)
    $p = Join-Path -Path $Root -ChildPath $File
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    return [System.IO.File]::ReadAllText($p)
}

$checks = New-Object System.Collections.Generic.List[object]
function Add-Check {
    param([string]$Name, [string]$File, [string]$Needle, [switch]$Absent)
    $checks.Add([pscustomobject]@{
        Name = $Name; File = $File; Needle = $Needle; Absent = [bool]$Absent; Status = 'PENDING'
    })
}

# --- src/rage exists ------------------------------------------------------
foreach ($f in 'src/rage/RageSettings.hpp', 'src/rage/RageBot.hpp', 'src/rage/RageMenu.hpp') {
    Add-Check ("file:" + (Split-Path $f -Leaf)) $f '' 
}

# --- Base_Menu.cpp: includes, clamps, heading ----------------------------
Add-Check 'include-ragemenu'    'src/menu/Base_Menu.cpp' '#include "src/rage/RageMenu.hpp"'
Add-Check 'clamp-category'      'src/menu/Base_Menu.cpp' 'sidebar.category(activeTab < 7 ? activeTab : 6)'
Add-Check 'clamp-child'         'src/menu/Base_Menu.cpp' 'activeTab < 7 ? sidebar.child(activeTab) : 0'
Add-Check 'heading-rage'        'src/menu/Base_Menu.cpp' 'activeTab == 7 ? "Rage"'
Add-Check 'adopt-dock-guard'    'src/menu/Base_Menu.cpp' 'if (i != 1 && activeTab < 7)'
Add-Check 'adopt-search-guard'  'src/menu/Base_Menu.cpp' 'if (result.tab < 7) sidebar.adopt(result.tab)'

# --- Base_Menu.cpp: page wiring -----------------------------------------
Add-Check 'tab-body'            'src/menu/Base_Menu.cpp' 'rage::RenderTab'
Add-Check 'panel-defaults'      'src/menu/Base_Menu.cpp' '{"##rageTargeting", "##rageAntiAim"}'
Add-Check 'search-entries'      'src/menu/Base_Menu.cpp' '{7, "Targeting", "Enable Ragebot"'
Add-Check 'descriptions-8'      'src/menu/Base_Menu.cpp' 'Aggressive targeting, resolver and anti-aim.'
Add-Check 'env-page-list'       'src/menu/Base_Menu.cpp' '"players", "rage"}'
Add-Check 'env-page-loop'       'src/menu/Base_Menu.cpp' 'for (int i = 0; i < 8; ++i)'
Add-Check 'dock-pages'          'src/menu/Base_Menu.cpp' 'pages[] = {0, 1, 2, 3, 6, 7, 4}'
Add-Check 'dock-glyphs'         'src/menu/Base_Menu.cpp' 'glyphs[] = {0, 1, 2, 3, 6, 8, 4}'
Add-Check 'dock-names'          'src/menu/Base_Menu.cpp' '"Player List", "Rage", "Settings"'
Add-Check 'dock-count-7'        'src/menu/Base_Menu.cpp' 'for (int i = 0; i < 7; ++i)'
Add-Check 'dock-icon-rage'      'src/menu/Base_Menu.cpp' 'index == 8'

# --- Menu_State.hpp: tabs[] has "Rage" ----------------------------------
Add-Check 'tabs-has-rage'       'src/menu/Menu_State.hpp' '"Rage"'

# --- Settings.cpp: persistence ------------------------------------------
Add-Check 'settings-include'    'src/settings/Settings.cpp' '#include "src/rage/RageSettings.hpp"'
Add-Check 'settings-visit'      'src/settings/Settings.cpp' 'rage::Visit(rage::settings, visit)'
Add-Check 'settings-defaults'   'src/settings/Settings.cpp' 'rage::Settings rageDefaults'
Add-Check 'settings-bounds'     'src/settings/Settings.cpp' 'rage::Bounds(key, low, high)'

# --- RageBot.hpp: real Tick body, not the placeholder -------------------
Add-Check 'tick-has-firing'     'src/rage/RageBot.hpp' 'Rage: firing'
Add-Check 'tick-has-collect'    'src/rage/RageBot.hpp' 'Collect(*o, local'

# --- evaluate ------------------------------------------------------------
foreach ($c in $checks) {
    if ([string]::IsNullOrEmpty($c.Needle)) {
        $p = Join-Path -Path $Root -ChildPath $c.File
        $c.Status = if ((Test-Path -LiteralPath $p) -and
                        (Get-Item -LiteralPath $p).Length -gt 200) { 'OK' } else { 'MISSING' }
        continue
    }
    $text = Get-Text $c.File
    if ($null -eq $text) { $c.Status = 'MISSING-FILE'; continue }
    $has = $text.Contains($c.Needle)
    if ($c.Absent) { $c.Status = if (-not $has) { 'OK' } else { 'PRESENT' } }
    else            { $c.Status = if ($has) { 'OK' } else { 'MISSING' } }
}

$checks | Format-Table -AutoSize Name, Status, File | Out-String | Write-Host

$bad = @($checks | Where-Object { $_.Status -ne 'OK' })
Write-Host ("passed {0}/{1}" -f ($checks.Count - $bad.Count), $checks.Count)

if ($bad.Count -eq 0) {
    Write-Host "`nEvery Rage edit is present. Safe to build." -ForegroundColor Green
} else {
    Write-Host "`nMissing:" -ForegroundColor Yellow
    foreach ($b in $bad) { Write-Host ("  {0}  ({1})" -f $b.Name, $b.File) }
}
