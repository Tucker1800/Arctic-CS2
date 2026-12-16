. (Join-Path $PSScriptRoot '00_common.ps1')

$root = Get-RepoRoot
$ok = $true
function Check([string]$label, [bool]$pass, [string]$hint = '') {
    if ($pass) { Write-Host ("  PASS  {0}" -f $label) -ForegroundColor Green }
    else { Write-Host ("  FAIL  {0}  {1}" -f $label, $hint) -ForegroundColor Red; $script:ok = $false }
}

Write-Host "`nfiles" -ForegroundColor Cyan
Check 'Spectator_esp.h exists'  (Test-Path (Get-Path 'src\visuals\esp\Spectator_esp.h'))
Check 'Spectator_esp.cpp exists' (Test-Path (Get-Path 'src\visuals\esp\Spectator_esp.cpp'))

Write-Host "`nmarkers" -ForegroundColor Cyan
foreach ($f in 'src\settings\Settings.cpp', 'src\menu\Base_Menu.cpp', 'src\memory\RuntimeOffsets.cpp', 'src\runtime\InternalRuntime.cpp') {
    $hit = (Read-Source $f) -match 'ARCTIC-SPECTATOR'
    Check ("patched: {0}" -f $f) $hit 'run the matching script'
}

Write-Host "`nproject registration" -ForegroundColor Cyan
$projs = Get-ChildItem $root -Filter *.vcxproj -File -Recurse | Where-Object { $_.FullName -notmatch '\\_patch\\' }
if ($projs.Count -eq 0) { Write-Host '  no .vcxproj (CMake build)' -ForegroundColor DarkGray }
foreach ($p in $projs) {
    $t = [IO.File]::ReadAllText($p.FullName)
    Check ("ClCompile in {0}" -f $p.Name) ($t -match 'Spectator_esp\.cpp') 'run 03_register_project.ps1'
}

Write-Host "`navatar bridge" -ForegroundColor Cyan
$cpp = Read-Source 'src\visuals\esp\Spectator_esp.cpp'
$steam = $cpp -match '#define\s+ARCTIC_SPECTATOR_STEAM_AVATAR\s+1'
if ($steam) { Write-Host '  ARCTIC_SPECTATOR_STEAM_AVATAR = 1 (Steam avatars active)' -ForegroundColor Green }
else { Write-Host '  ARCTIC_SPECTATOR_STEAM_AVATAR = 0 (initial-letter fallback). Flip to 1 after matching steam::avatar::load.' -ForegroundColor Yellow }

Write-Host "`nnext steps" -ForegroundColor Cyan
Write-Host '  1. Build. Fix any include/signature error in Spectator_esp.cpp only.'
Write-Host '  2. Call spectator_esp::set_device(<your device>) once where Glow/Catalogue_Images_Dx11 gets it.'
Write-Host '  3. Call spectator_esp::release() on device reset, next to the other release hooks.'
Write-Host '  4. In game: toggle "Spectator list" in the HUD section.'
Write-Host '  5. Empty panel? break on spectator_esp::status() -> returns "missing schema fields" / "no spectators" / "ok".'
Write-Host ''

if (-not $ok) { exit 1 }
