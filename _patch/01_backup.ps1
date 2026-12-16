. (Join-Path $PSScriptRoot '00_common.ps1')

$root  = Get-RepoRoot
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$dest  = Join-Path $root "_patch\_backup\full-$stamp"

New-Item -ItemType Directory -Force -Path $dest | Out-Null
Copy-Item (Join-Path $root 'src') $dest -Recurse -Force
Get-ChildItem $root -Filter *.vcxproj -File | ForEach-Object { Copy-Item $_.FullName $dest -Force }
if (Test-Path (Join-Path $root 'CMakeLists.txt')) { Copy-Item (Join-Path $root 'CMakeLists.txt') $dest -Force }

Write-Host ("[ok] full snapshot -> {0}" -f $dest) -ForegroundColor Green
