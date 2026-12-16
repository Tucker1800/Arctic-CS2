param([switch]$DryRun)

. (Join-Path $PSScriptRoot '00_common.ps1')

$hdr = 'src\visuals\esp\Spectator_esp.h'
$nl  = "`r`n"

function Patch-File([string]$rel, [scriptblock]$body) {
    $t = Read-Source $rel
    $r = & $body $t
    if ($r.Changed) {
        Set-Backup $rel
        Write-Source $rel $r.Text -DryRun:$DryRun
    } else {
        Write-Host ("[skip] {0} already patched" -f $rel) -ForegroundColor DarkGray
    }
}

# --- Settings.cpp: config visit + default ---
Patch-File 'src\settings\Settings.cpp' {
    param($t)
    $changed = $false
    $r = Add-Include $t 'src\settings\Settings.cpp' $hdr
    if ($r.Changed) { $t = $r.Text; $changed = $true }

    $r = Insert-At $t 'visit\("miscSpeedGraph",\s*miscSpeedGraph\);' @"
    // ARCTIC-SPECTATOR
    visit("miscSpectatorList", spectator_esp::enabled());
"@
    if ($r.Changed) { $t = $r.Text; $changed = $true }

    $r = Insert-At $t 'if\s*\(!values\.contains\("miscSpeedGraph"\)\)\s*\r?\n\s*values\["miscSpeedGraph"\]\s*=\s*false;' @"
    if (!values.contains("miscSpectatorList"))
        values["miscSpectatorList"] = false;
"@
    if ($r.Changed) { $t = $r.Text; $changed = $true }

    @{ Text = $t; Changed = $changed }
}

# --- Base_Menu.cpp: reset line + menu checkbox ---
Patch-File 'src\menu\Base_Menu.cpp' {
    param($t)
    $changed = $false
    $r = Add-Include $t 'src\menu\Base_Menu.cpp' $hdr
    if ($r.Changed) { $t = $r.Text; $changed = $true }

    $r = Insert-At $t 'miscSpeedCounter\s*=\s*miscSpeedGraph\s*=\s*false;' @"
    // ARCTIC-SPECTATOR
    spectator_esp::enabled() = false;
"@
    if ($r.Changed) { $t = $r.Text; $changed = $true }

    $r = Insert-At $t 'check\("speedHistory",\s*"Speed history",\s*miscSpeedGraph\);' @"
    // ARCTIC-SPECTATOR
    check("spectatorList", "Spectator list", spectator_esp::enabled());
"@
    if ($r.Changed) { $t = $r.Text; $changed = $true }

    @{ Text = $t; Changed = $changed }
}
