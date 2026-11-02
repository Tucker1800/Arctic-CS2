param(
    [Parameter(Mandatory=$true)][string]$Cli,
    [Parameter(Mandatory=$true)][string]$MapsDirectory,
    [Parameter(Mandatory=$true)][string]$ScratchDirectory,
    [Parameter(Mandatory=$true)][string]$OutputDirectory
)
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force $ScratchDirectory,$OutputDirectory | Out-Null
$results=@()
foreach($package in Get-ChildItem -LiteralPath $MapsDirectory -Filter '*.vpk' -File) {
    $map=$package.BaseName
    if($map -notmatch '^(de_|cs_|ar_|rush_)' -or $map -match '_vanity$') {continue}
    try {
        Write-Output "Preparing $map"
        & (Join-Path $PSScriptRoot 'Export-MapCollision.ps1') -Cli $Cli -Map $map -MapsDirectory $MapsDirectory -ScratchDirectory (Join-Path $ScratchDirectory $map) -OutputDirectory $OutputDirectory
        $results+=@{map=$map;status='ready'}
    } catch {
        $results+=@{map=$map;status='failed';error=$_.Exception.Message}
        Write-Output "FAILED $map : $($_.Exception.Message)"
    }
    $results | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $OutputDirectory 'map-export-results.json') -Encoding UTF8
}
$results | Format-Table -AutoSize
if($results | Where-Object {$_.status -eq 'failed'}) {exit 1}
$cacheBuilder=Join-Path $PSScriptRoot '..\tests\grenade-bin\installed_map_test.exe'
if(Test-Path -LiteralPath $cacheBuilder -PathType Leaf) {
    & $cacheBuilder $OutputDirectory $MapsDirectory
    if($LASTEXITCODE -ne 0) {exit $LASTEXITCODE}
} else {
    Write-Output 'OBJ assets are ready. Build tests/build-grenade-collision.cmd to enable fast BVH cache preparation.'
}
