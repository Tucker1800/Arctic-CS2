param([switch]$DryRun, [string]$Anchor = 'GetBackgroundDrawList\(\)->AddRectFilled\(')

. (Join-Path $PSScriptRoot '00_common.ps1')

$rel = 'src\runtime\InternalRuntime.cpp'
$t = Read-Source $rel
$changed = $false

$r = Add-Include $t $rel 'src\visuals\esp\Spectator_esp.h'
if ($r.Changed) { $t = $r.Text; $changed = $true }

$block = @'
        // ARCTIC-SPECTATOR-BEGIN
        // Anchor below is the only line to hand-tune. Bind it to the speed
        // graph's rect once you know its variable names.
        if (spectator_esp::enabled()) {
            spectator_esp::tick();
            spectator_esp::draw(ImGui::GetBackgroundDrawList(),
                                ImVec2(ImGui::GetIO().DisplaySize.x - 260.f, 40.f), 1.f);
        }
        // ARCTIC-SPECTATOR-END
'@

$r = Insert-At $t $Anchor $block -Before
if ($r.Changed) { $t = $r.Text; $changed = $true }

if ($changed) {
    Set-Backup $rel
    Write-Source $rel $t -DryRun:$DryRun
    $m = [regex]::Match($t, '(?m)^.*ARCTIC-SPECTATOR-BEGIN.*$')
    $line = ($t.Substring(0, $m.Index) -split "`n").Count
    Write-Host ("[i] inserted at {0}:{1} - confirm the anchor is the speed box, not a different panel" -f $rel, $line) -ForegroundColor Cyan
} else {
    Write-Host '[skip] call site already patched' -ForegroundColor DarkGray
}
