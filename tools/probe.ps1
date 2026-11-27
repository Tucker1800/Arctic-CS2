$ErrorActionPreference='Stop'
$dir='E:\SteamLibrary\steamapps\common\Counter-Strike Global Offensive\game\bin\win64'
$src='C:\Users\Owner\Documents\Cheating\Arctic-CS2\src\visuals\chams\Chams.cpp'

function Pe($n){
  $b=[IO.File]::ReadAllBytes((Join-Path $dir $n))
  $e=[BitConverter]::ToInt32($b,0x3C)
  $c=[BitConverter]::ToUInt16($b,$e+6)
  $s=[BitConverter]::ToUInt16($b,$e+20)
  $sec=@()
  for($i=0;$i -lt $c;$i++){
    $o=$e+24+$s+$i*40
    $sec+=[pscustomobject]@{
      V=[BitConverter]::ToUInt32($b,$o+12)
      R=[BitConverter]::ToUInt32($b,$o+20)
      L=[BitConverter]::ToUInt32($b,$o+16)
    }
  }
  [pscustomobject]@{
    B=$b
    T=[BitConverter]::ToUInt32($b,$e+8)
    I=[BitConverter]::ToUInt64($b,$e+48)
    Z=[BitConverter]::ToUInt32($b,$e+80)
    S=$sec
  }
}

function At($p,$rva,$len){
  foreach($x in $p.S){
    if($rva -lt $x.V){continue}
    if($rva -ge ($x.V+[Math]::Max($x.L,1))){continue}
    $o=$x.R+($rva-$x.V)
    if(($o+$len) -gt $p.B.Length){continue}
    $a=New-Object byte[] $len
    [Array]::Copy($p.B,$o,$a,0,$len)
    return $a
  }
  return $null
}

$sc=Pe 'scenesystem.dll'
$ma=Pe 'materialsystem2.dll'
$ti=Pe 'tier0.dll'
$tx=Get-Content -Raw $src

'--- actual stamps ---'
'scenesystem   : {0:x8}  size {1:x}' -f $sc.T,$sc.Z
'materialsystem2: {0:x8}' -f $ma.T
'tier0         : {0:x8}' -f $ti.T

'--- entry pair (must hold base+7d7c0) ---'
$q=At $sc 0x5e5cb0 8
if($q){
  $g=[BitConverter]::ToUInt64($q,0)
  'slot holds {0:x}  want {1:x}  {2}' -f $g,($sc.I+0x7d7c0),$(if($g -eq $sc.I+0x7d7c0){'PASS'}else{'FAIL'})
}else{'unreadable'}

'--- sort prefix at ed4c0 ---'
$want=[byte[]](0x45,0x85,0xc9,0x0f,0x84,0xb1,0x02,0x00,0x00,0x55,0x56,0x57,0x48,0x83,0xec,0x30)
$got=At $sc 0xed4c0 16
if($got){
  $ok=$true
  for($i=0;$i -lt 16;$i++){if($got[$i] -ne $want[$i]){$ok=$false}}
  if($ok){'PASS'}else{'FAIL -> bytes differ, RVA moved'}
}else{'FAIL -> unreadable'}

'--- source pins ---'
'scene stamp in src : ' + ([regex]::Match($tx,'scenesystem\.dll",(0x[0-9a-fA-F]+)').Groups[1].Value)
'tier  stamp in src : ' + ([regex]::Match($tx,'Tier0Dll\(\),(0x[0-9a-fA-F]+)').Groups[1].Value)
'pawn offset in src : ' + ([regex]::Match($tx,'player\.controller\+(\d+)').Groups[1].Value)
'health offset in src: ' + ([regex]::Match($tx,'player\.pawn\+(\d+)').Groups[1].Value)
'name tag in src    : ' + ([regex]::Match($tx,'chams_(\d+)_r(\d+)_').Value)