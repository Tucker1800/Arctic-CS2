param(
    [Parameter(Mandatory=$true)][string]$Cli,
    [Parameter(Mandatory=$true)][string]$Map,
    [Parameter(Mandatory=$true)][string]$MapsDirectory,
    [Parameter(Mandatory=$true)][string]$ScratchDirectory,
    [Parameter(Mandatory=$true)][string]$OutputDirectory
)
$ErrorActionPreference='Stop'
if($Map -notmatch '^[a-zA-Z0-9_-]{1,96}$') { throw 'Unsupported map name' }
$vpk=Join-Path $MapsDirectory "$Map.vpk"
if(!(Test-Path -LiteralPath $vpk -PathType Leaf)) { throw 'Installed map VPK missing' }
New-Item -ItemType Directory -Force $ScratchDirectory,$OutputDirectory | Out-Null
$gltf=Join-Path $ScratchDirectory 'world.gltf'
function SourceHash {
    $algorithm=[Security.Cryptography.SHA256]::Create()
    $stream=[IO.File]::OpenRead($vpk)
    try { return [BitConverter]::ToString($algorithm.ComputeHash($stream)) }
    finally { $stream.Dispose(); $algorithm.Dispose() }
}
$before=SourceHash
$started=[DateTime]::UtcNow
& $Cli -i $vpk -f "maps/$Map/world_physics.vmdl_c" -o $gltf -d --gltf_export_format gltf --gltf_export_extras
if($LASTEXITCODE -ne 0) { throw 'Source 2 Viewer export failed' }
if((SourceHash) -ne $before) { throw 'Installed VPK changed during export' }
$physics=Join-Path $ScratchDirectory 'world_physics.gltf'
if(!(Test-Path -LiteralPath $physics) -or (Get-Item -LiteralPath $physics).LastWriteTimeUtc -lt $started) {
    throw 'Expected a fresh physics export; resource missing or unsupported'
}
& node (Join-Path $PSScriptRoot 'physics-gltf-to-obj.cjs') (Join-Path $ScratchDirectory 'world_physics.gltf') $vpk $Map (Join-Path $OutputDirectory "$Map.obj")
if($LASTEXITCODE -ne 0) { throw 'Physics conversion failed' }
