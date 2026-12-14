$ErrorActionPreference='Stop'
$root='C:\Users\Owner\Documents\Cheating\Arctic-CS2'
$bh=Join-Path $root 'src\movement\BunnyHop.cpp'
$mm=Join-Path $root 'src\menu\Base_Menu.cpp'
foreach($f in @($bh,$mm)){ if(-not(Test-Path -LiteralPath $f)){ throw "missing $f" } }
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
foreach($f in @($bh,$mm)){ Copy-Item -LiteralPath $f -Destination ($f+'.'+$stamp+'.bak') -Force }
Write-Host "backups $stamp"

$ML=[System.Collections.Generic.List[string]]([System.IO.File]::ReadAllLines($mm))
$already=$false
foreach($l in $ML){ if($l -match 'ARCTIC-REMOVED-LINEUPS'){ $already=$true } }
if($already){ Write-Host 'lineups: already hidden' }
else {
  $idx=-1
  for($i=0;$i -lt $ML.Count;$i++){ if($ML[$i] -match 'beginCard\("##worldLineups"'){ $idx=$i; break } }
  if($idx -lt 0){ Write-Host 'lineups: card anchor not found (skipped)' }
  else {
    $open=0; $end=-1
    for($j=$idx;$j -lt $ML.Count;$j++){
      if($ML[$j] -match 'beginCard\('){ $open++ }
      if($ML[$j] -match 'endCard\(\)'){ $open-- }
      if($j -gt $idx -and $open -le 0){ $end=$j; break }
    }
    if($end -lt 0){ Write-Host 'lineups: matching endCard not found (skipped)' }
    else {
      $ML.Insert($end+1,'            } // ARCTIC-REMOVED-LINEUPS')
      $ML.Insert($idx,'            if (false) { // ARCTIC-REMOVED-LINEUPS')
      Write-Host ("lineups: hidden lines {0}..{1}" -f ($idx+1),($end+2))
    }
  }
}
[System.IO.File]::WriteAllLines($mm,$ML)

$BL=[System.Collections.Generic.List[string]]([System.IO.File]::ReadAllLines($bh))
$hit=-1
for($i=0;$i -lt $BL.Count;$i++){ if($BL[$i] -match 'frame->applied\s*=\s*\{\s*axes\.x\s*,\s*axes\.y\s*\}\s*;'){ $hit=$i; break } }
if($hit -lt 0){ Write-Host 'autostrafe: axes write anchor not found (skipped)' }
else {
  $ind='            '
  $BL[$hit]=$ind+'const float rawMag = std::sqrt(rawAxes.x * rawAxes.x + rawAxes.y * rawAxes.y);'
  $BL.Insert($hit+1,$ind+'const float axisScale = (rawMag > 1.f) ? rawMag : ((sample.maxSpeed > 1.f) ? sample.maxSpeed : 250.f);')
  $BL.Insert($hit+2,$ind+'frame->applied = { axes.x * axisScale, axes.y * axisScale };')
  Write-Host ("autostrafe: scaled axes at line {0}" -f ($hit+1))
}
[System.IO.File]::WriteAllLines($bh,$BL)

$mt=[System.IO.File]::ReadAllText($mm); $bt=[System.IO.File]::ReadAllText($bh)
$om=([regex]::Matches($mt,'\{')).Count; $cm=([regex]::Matches($mt,'\}')).Count; Write-Host ("menu braces {0}/{1} diff={2}" -f $om,$cm,($om-$cm))
$ob=([regex]::Matches($bt,'\{')).Count; $cb=([regex]::Matches($bt,'\}')).Count; Write-Host ("bhop braces {0}/{1} diff={2}" -f $ob,$cb,($ob-$cb))

Write-Host '--- auto-accept discovery ---'
Get-ChildItem -LiteralPath $root -Recurse -File -Include *.cpp,*.hpp -ErrorAction SilentlyContinue | Where-Object { $_.FullName -notmatch '\\x64\\|\\build\\UI-review|third_party|\.bak' } | Select-String -Pattern 'auto_accept::|miscAutoAccept|AutoAccept' | Select-Object -First 10 | ForEach-Object { (Split-Path $_.Path -Leaf)+':'+$_.LineNumber+': '+$_.Line.Trim() }
Write-Host '--- rage/aim menu + AA discovery ---'
Select-String -LiteralPath $mm -Pattern 'activeTab == 7|rage::RenderTab|Anti-aim|AntiAim|##rage' | Select-Object -First 10 | ForEach-Object { 'L'+$_.LineNumber+': '+$_.Line.Trim() }

$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$msbuild=(& $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1)
$sln=@(Get-ChildItem -LiteralPath $root -Filter '*.sln' -File | Select-Object -First 1)
$log=Join-Path $root ('build-'+$stamp+'.log')
$out=& $msbuild $sln[0].FullName /m /nologo /v:minimal /p:Configuration=Release /p:Platform=x64 *>&1
$out | Out-File -LiteralPath $log -Encoding utf8
Write-Host ("exit="+$LASTEXITCODE)
$errs=@($out | Where-Object { $_ -match ':\s+error\s+[A-Z]+\d+' } | ForEach-Object { ($_ -replace '\s*\[C:.*$','').Trim() } | Sort-Object -Unique)
if($errs.Count -eq 0){ Write-Host 'errors: NONE' } else { Write-Host ("errors("+$errs.Count+")"); $errs | Select-Object -First 10 }
Get-ChildItem -LiteralPath $root -Recurse -Filter 'ArcticCS2Internal.dll' -File | Sort-Object LastWriteTime -Descending | Select-Object -First 1 | ForEach-Object { Write-Host ("DLL {0:HH:mm:ss}" -f $_.LastWriteTime) }
