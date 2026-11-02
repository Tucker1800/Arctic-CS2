$ErrorActionPreference = 'Stop'
$dir = Join-Path $PSScriptRoot 'grenade-bin\fixtures'
New-Item -ItemType Directory -Force $dir | Out-Null
$obj = Join-Path $dir 'verified.obj'
$source = Join-Path $dir 'source.vpk'
Set-Content -LiteralPath $obj -Encoding ASCII -Value "v 0 0 0`nv 10 0 0`nv 0 10 0`nf 1 2 3"
Set-Content -LiteralPath $source -Encoding ASCII -Value 'synthetic test package (not Source 2 geometry)'
function Hash($path) {
    $algorithm = [System.Security.Cryptography.SHA256]::Create()
    try { return ([BitConverter]::ToString($algorithm.ComputeHash([IO.File]::ReadAllBytes($path)))).Replace('-', '').ToLowerInvariant() }
    finally { $algorithm.Dispose() }
}
@{
    version=1; map='de_test'; geometry='source2_physics'; exporter='synthetic unit test only'
    resource='maps/de_test/world_physics.vmdl_c'
    obj_sha256=(Hash $obj)
    source_vpk_sha256=(Hash $source)
    world_from_obj=@(1,0,0,0,0,1,0,0,0,0,1,0)
} | ConvertTo-Json | Set-Content -LiteralPath "$obj.json" -Encoding ASCII
