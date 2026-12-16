param([switch]$DryRun)

. (Join-Path $PSScriptRoot '00_common.ps1')

$rel = 'src\memory\RuntimeOffsets.cpp'
$t = Read-Source $rel

$block = @'
            // ARCTIC-SPECTATOR: schema fields required by the spectator list
            wanted.insert("CBasePlayerController::m_hPlayerPawn");
            wanted.insert("CBasePlayerController::m_steamID");
            wanted.insert("CBasePlayerController::m_iszPlayerName");
            wanted.insert("C_BaseEntity::m_iTeamNum");
            wanted.insert("C_BasePlayerPawn::m_pObserverServices");
            wanted.insert("C_CSPlayerPawnBase::m_pObserverServices");
            wanted.insert("CPlayer_ObserverServices::m_hObserverTarget");
            wanted.insert("CPlayer_ObserverServices::m_iObserverMode");
'@

$r = Insert-At $t 'wanted\.insert\("CPlayer_MovementServices::m_flMaxspeed"\);' $block
if ($r.Changed) {
    Set-Backup $rel
    Write-Source $rel $r.Text -DryRun:$DryRun
} else {
    Write-Host '[skip] RuntimeOffsets already patched' -ForegroundColor DarkGray
}
