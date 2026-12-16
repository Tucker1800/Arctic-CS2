param([switch]$Force)

. (Join-Path $PSScriptRoot '00_common.ps1')

$root = Get-RepoRoot
$full = Get-ChildItem (Join-Path $root '_patch\_backup') -Directory -Filter 'full-*' -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending

if ($full.Count -gt 0) {
    $pick = $full[0]
    Write-Host ("Latest full snapshot: {0}" -f $pick.Name) -ForegroundColor Cyan
    if (-not $Force) {
        $ans = Read-Host 'Restore src\ from this snapshot? (y/N)'
        if ($ans -notmatch '^(y|Y)') { Write-Host 'aborted'; return }
    }
    Remove-Item (Join-Path $root 'src') -Recurse -Force
    Copy-Item (Join-Path $pick.FullName 'src') (Join-Path $root 'src') -Recurse -Force
    Write-Host '[ok] src restored' -ForegroundColor Green
    return
}

$files = Get-ChildItem (Join-Path $root '_patch\_backup') -File -ErrorAction SilentlyContinue |
         Sort-Object Name -Descending
if ($files.Count -eq 0) { Write-Host 'no backups found' -ForegroundColor Yellow; return }

Write-Host 'Per-file backups (newest first):' -ForegroundColor Cyan
for ($i = 0; $i -lt $files.Count; ++$i) { Write-Host ("  [{0}] {1}" -f $i, $files[$i].Name) }
$idx = Read-Host 'Restore which? (number, blank to abort)'
if (-not $idx) { return }
$f = $files[[int]$idx]
$target = ($f.Name -replace '^\d{8}-\d{6}__', '') -replace '__', '\'
Copy-Item $f.FullName (Get-Path $target) -Force
Write-Host ("[ok] restored {0}" -f $target) -ForegroundColor Green
