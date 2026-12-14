$ErrorActionPreference='Continue'
$root='C:\Users\Owner\Documents\Cheating\Arctic-CS2'
$mm=Join-Path $root 'src\menu\Base_Menu.cpp'
"=== 1. menu source ==="
Select-String -LiteralPath $mm -Pattern 'slowWalk|##miscMovement|bunnyHop|airStrafe' | ForEach-Object { 'L'+$_.LineNumber+': '+$_.Line.Trim() }
"menu mtime: " + (Get-Item $mm).LastWriteTime
"`n=== 2. card body ==="
$l=[System.IO.File]::ReadAllLines($mm)
for($i=4338;$i -lt 4352 -and $i -lt $l.Count;$i++){ '{0,5}: {1}' -f ($i+1),$l[$i] }
"`n=== 3. DLL freshness ==="
Get-ChildItem -LiteralPath $root -Recurse -Filter 'ArcticCS2Internal*.dll' -File | Sort-Object LastWriteTime -Descending | Select-Object -First 3 | ForEach-Object { '  '+$_.LastWriteTime+'  '+$_.FullName }
"`n=== 4. client.dll TimeDateStamp vs whitelist ==="
$cands=@('E:\SteamLibrary\steamapps\common\Counter-Strike Global Offensive\game\cs2\bin\win64\client.dll','E:\SteamLibrary\steamapps\common\Counter-Strike Global Offensive\game\bin\win64\client.dll','C:\Program Files (x86)\Steam\steamapps\common\Counter-Strike Global Offensive\game\cs2\bin\win64\client.dll','G:\Steam\steamapps\common\Counter-Strike Global Offensive\game\cs2\bin\win64\client.dll')
$dll=$null
foreach($c in $cands){ if(Test-Path -LiteralPath $c){ $dll=$c; break } }
if(-not $dll){ $g=Get-ChildItem -LiteralPath 'E:\SteamLibrary\steamapps\common\Counter-Strike Global Offensive' -Recurse -Filter 'client.dll' -ErrorAction SilentlyContinue | Select-Object -First 1; if($g){ $dll=$g.FullName } }
if($dll){ "client.dll: $dll"; try{ $fs=New-Object System.IO.FileStream($dll,[System.IO.FileMode]::Open,[System.IO.FileAccess]::Read,[System.IO.FileShare]::ReadWrite); $br=New-Object System.IO.BinaryReader($fs); $fs.Position=0x3C; $e=$br.ReadInt32(); $fs.Position=$e+8; $stamp=$br.ReadUInt32(); $br.Close(); $fs.Close(); ("TimeDateStamp = 0x{0:x8}" -f $stamp); $wl=@([uint32]0x6b171503,[uint32]0x6b04b843,[uint32]0x6afd14c1,[uint32]0x6af4a59c); if($wl -contains [uint32]$stamp){ "MATCH: stamp is in BunnyHop whitelist" } else { "NO MATCH: not in whitelist -> MaintainStrafe calls UninstallStrafe(), hooks never install" } } catch { "PE read failed: "+$_.Exception.Message } } else { "client.dll NOT FOUND" }
"`n=== 5. bhop_status.log ==="
$lg=Join-Path $env:TEMP 'bhop_status.log'
if(Test-Path -LiteralPath $lg){ "path: $lg"; Get-Content -LiteralPath $lg -Tail 40 } else { "no bhop_status.log (hook likely never installed / log never written)" }
"`n=== 6. movement gating in BuildCompatibility.hpp (42-90) ==="
$bc=Join-Path $root 'src\memory\BuildCompatibility.hpp'
$bl=[System.IO.File]::ReadAllLines($bc)
for($i=41;$i -lt 90 -and $i -lt $bl.Count;$i++){ '{0,4}: {1}' -f ($i+1),$bl[$i] }
"`n=== 7. newest build errors ==="
$blog=Get-ChildItem -LiteralPath $root -Filter 'build-*.log' -File | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if($blog){ $er=@(Get-Content -LiteralPath $blog.FullName | Where-Object {$_ -match ':\s+error\s+[A-Z]+\d+'} | ForEach-Object {($_ -replace '\s*\[C:.*$','').Trim()} | Sort-Object -Unique); "log: "+$blog.Name+"  errors="+$er.Count; $er | Select-Object -First 10 } else { "no build log" }
