param([switch]$DryRun, [switch]$SkipBackup)

$ErrorActionPreference = 'Stop'
$steps = if ($SkipBackup) {
    '02_write_files','03_register_project','04_patch_settings_menu','05_patch_offsets','06_patch_callsite','07_verify'
} else {
    '01_backup','02_write_files','03_register_project','04_patch_settings_menu','05_patch_offsets','06_patch_callsite','07_verify'
}

foreach ($s in $steps) {
    $path = Join-Path $PSScriptRoot "$s.ps1"
    Write-Host ("`n=== {0} ===" -f $s) -ForegroundColor Magenta
    try {
        if ($DryRun) { & $path -DryRun } else { & $path }
    } catch {
        Write-Host ("[FAIL] {0}: {1}" -f $s, $_.Exception.Message) -ForegroundColor Red
        Write-Host 'Run 08_rollback.ps1 to back out.' -ForegroundColor Yellow
        exit 1
    }
}
Write-Host "`nAll steps completed. Build now." -ForegroundColor Green
