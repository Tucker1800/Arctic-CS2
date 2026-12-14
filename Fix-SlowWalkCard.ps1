$ErrorActionPreference='Stop'
$root='C:\Users\Owner\Documents\Cheating\Arctic-CS2'
$mm=Join-Path $root 'src\menu\Base_Menu.cpp'
if(-not(Test-Path -LiteralPath $mm)){ throw "missing $mm" }
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
Copy-Item -LiteralPath $mm -Destination ($mm+'.'+$stamp+'.bak') -Force
Write-Host "backup ok"
$t=[System.IO.File]::ReadAllText($mm)
$nl="`n"; if($t.Contains("`r`n")){ $nl="`r`n" }
function Once([string]$s,[string]$a,[string]$b,[string]$l){ $n=([regex]::Matches($s,[regex]::Escape($a))).Count; if($n -ne 1){ throw ("ANCHOR {0} count={1}" -f $l,$n) }; Write-Host ("OK {0}" -f $l); return $s.Replace($a,$b) }
$card='beginCard("##miscMovement", "Movement", 1, 0, 2);'
$card3='beginCard("##miscMovement", "Movement", 1, 0, 3);'
if($t.Contains($card)){ $t=Once $t $card $card3 'card rows 2->3' } else { Write-Host 'OK card already resized or different' }
$anchor='            check("untrustedMode", "Untrusted Mode", miscUntrustedMode);'
$insert=$anchor+$nl+'            static bool miscSlowWalk = false;'+$nl+'            check("slowWalk", "Slow walk", miscSlowWalk);'+$nl+'            bunny_hop::SetSlowWalk(miscSlowWalk, 0.40f);'
if($t.Contains('slowWalk')){ Write-Host 'OK slowWalk already present' } else { $t=Once $t $anchor $insert 'insert control' }
if(-not $t.Contains('BunnyHop.hpp')){ $i=$t.IndexOf('#include'); $e=$t.IndexOf($nl,$i); $t=$t.Substring(0,$e+$nl.Length)+'#include "src/movement/BunnyHop.hpp"'+$nl+$t.Substring($e+$nl.Length); Write-Host 'OK include added' } else { Write-Host 'OK include present' }
[System.IO.File]::WriteAllText($mm,$t)
$o=([regex]::Matches($t,'\{')).Count; $c=([regex]::Matches($t,'\}')).Count; Write-Host ("menu braces {0}/{1} diff={2}" -f $o,$c,($o-$c))
Write-Host 'building...'
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$msbuild=(& $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1)
$sln=@(Get-ChildItem -LiteralPath $root -Filter '*.sln' -File | Select-Object -First 1)
if($sln.Count -eq 0){ throw 'no sln' }
$log=Join-Path $root ('build-'+$stamp+'.log')
$out=& $msbuild $sln[0].FullName /m /nologo /v:minimal /p:Configuration=Release /p:Platform=x64 *>&1
$out | Out-File -LiteralPath $log -Encoding utf8
Write-Host ("exit={0}" -f $LASTEXITCODE)
$errs=@($out | Where-Object { $_ -match ':\s+error\s+[A-Z]+\d+' } | ForEach-Object { ($_ -replace '\s*\[C:.*$','').Trim() } | Sort-Object -Unique)
if($errs.Count -eq 0){ Write-Host 'errors: NONE' } else { Write-Host ("errors({0})" -f $errs.Count); $errs | Select-Object -First 10 }
Get-ChildItem -LiteralPath $root -Recurse -Filter 'ArcticCS2Internal.dll' -File | Sort-Object LastWriteTime -Descending | Select-Object -First 1 | ForEach-Object { Write-Host ("DLL {0:HH:mm:ss} {1}" -f $_.LastWriteTime,$_.FullName) }
