$ErrorActionPreference='Stop'
$root='C:\Users\Owner\Documents\Cheating\Arctic-CS2'
$aa=Join-Path $root 'src\misc\AutoAcceptCore.cpp'
$bh=Join-Path $root 'src\movement\BunnyHop.cpp'
$rb=Join-Path $root 'src\rage\RageBot.hpp'
foreach($f in $aa,$bh,$rb){ if(-not(Test-Path -LiteralPath $f)){ throw "missing $f" } }
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
foreach($f in $aa,$bh,$rb){ Copy-Item -LiteralPath $f -Destination ($f+'.'+$stamp+'.bak') -Force }
Write-Host "backups $stamp"

# ================= AutoAcceptCore.cpp =================
$a=[System.IO.File]::ReadAllText($aa)
$g1='if(offsets->build!=build_compatibility::schemaLayoutBuild) {'
if($a.Contains($g1)){ $a=$a.Replace($g1,'if(offsets->build<=0) { // ARCTIC-ANYBUILD'); Write-Host 'AA: build gate relaxed' } else { Write-Host 'AA: build gate anchor NOT FOUND' }
$rx='if\(reinterpret_cast<uintptr_t>\(acceptAddress\)!=offsets->client\+0xff8cd0\s*\|\|\s*reinterpret_cast<uintptr_t>\(eventAddress\)!=offsets->client\+0xd5b970\)\s*\{'
$m=[regex]::Match($a,$rx)
if($m.Success){ $a=$a.Remove($m.Index,$m.Length).Insert($m.Index,'if(!acceptAddress || !eventAddress) { // ARCTIC-SOFTBIND'); Write-Host 'AA: hard RVA equality -> presence check' } else { Write-Host 'AA: RVA equality anchor NOT FOUND' }
$before=([regex]::Matches($a,'"Auto-accept:')).Count
$a=$a.Replace('"Auto-accept:','"Arctic - auto-accept:')
[System.IO.File]::WriteAllText($aa,$a)
Write-Host ("AA status strings branded: $before")

# ================= BunnyHop.cpp : dedupe recoil + wrap command =================
$b=[System.IO.File]::ReadAllText($bh)
$nl="`n"; if($b.Contains("`r`n")){ $nl="`r`n" }
$pair='rage::CompensateRecoil\(input\);\s*\r?\n\s*rage::CompensateRecoil\(input\);'
$cnt=([regex]::Matches($b,$pair)).Count
Write-Host ("bhop: doubled CompensateRecoil pairs = $cnt")
if($cnt -ge 1){
  $b=[regex]::Replace($b,$pair, ('rage::CompensateRecoil(input);'+$nl+'            rage::CommandScope aaScope(input);'))
  Write-Host 'bhop: single recoil + CommandScope inserted'
}
[System.IO.File]::WriteAllText($bh,$b)

# ================= RageBot.hpp : enable command apply + gate AA on input =================
$r=[System.IO.File]::ReadAllText($rb)
$rn="`n"; if($r.Contains("`r`n")){ $rn="`r`n" }
$dr='~CommandScope\(\)\s*\{[^}]*?RestoreLocalView\(\);\s*\}'
$m2=[regex]::Match($r,$dr)
if($m2.Success){
  $new=('~CommandScope() {'+$rn+'        ApplyCommandAngles(command);'+$rn+'        RestoreLocalView();'+$rn+'    }')
  $r=$r.Remove($m2.Index,$m2.Length).Insert($m2.Index,$new)
  Write-Host 'rage: CommandScope dtor now applies command angles'
} else { Write-Host 'rage: CommandScope dtor anchor NOT FOUND' }
$ag='if (!(settings.antiAim || settings.aaAlwaysOn)) return false;'
if($r.Contains($ag)){
  $r=$r.Replace($ag, $ag+$rn+'    if (!g_inputAllowed.load(std::memory_order_relaxed)) return false;')
  Write-Host 'rage: AA suppressed when menu open / unfocused'
} else { Write-Host 'rage: AaActiveNow anchor NOT FOUND' }
[System.IO.File]::WriteAllText($rb,$r)

# ================= verify =================
foreach($pairf in @(@('aa',$aa),@('bhop',$bh),@('rage',$rb))){
  $t=[System.IO.File]::ReadAllText($pairf[1])
  $o=([regex]::Matches($t,'\{')).Count; $c=([regex]::Matches($t,'\}')).Count
  Write-Host ("braces {0} {1}/{2} diff={3}" -f $pairf[0],$o,$c,($o-$c))
}
Write-Host '--- AutoAcceptCore checks ---'
Select-String -LiteralPath $aa -Pattern 'offsets->build<=0|ARCTIC-SOFTBIND|Arctic - auto-accept' | Select-Object -First 6 | ForEach-Object { 'L'+$_.LineNumber+': '+$_.Line.Trim() }
Write-Host '--- BunnyHop OnCurrentMove recoil ---'
Select-String -LiteralPath $bh -Pattern 'CompensateRecoil|CommandScope' | ForEach-Object { 'L'+$_.LineNumber+': '+$_.Line.Trim() }
Write-Host '--- RageBot CommandScope ---'
Select-String -LiteralPath $rb -Pattern 'ApplyCommandAngles\(command\)|g_inputAllowed' | Select-Object -First 6 | ForEach-Object { 'L'+$_.LineNumber+': '+$_.Line.Trim() }

# ================= discovery =================
Write-Host '--- ApplyVisualFrame call sites ---'
Get-ChildItem -LiteralPath $root -Recurse -File -Include *.cpp,*.hpp -ErrorAction SilentlyContinue | Where-Object { $_.FullName -notmatch '\\x64\\|\\build\\|UI-review|third_party|\.bak' } | Select-String -Pattern 'ApplyVisualFrame' | Select-Object -First 12 | ForEach-Object { (Split-Path $_.Path -Leaf)+':'+$_.LineNumber+': '+$_.Line.Trim() }
Write-Host '--- auto_accept menu binding ---'
Get-ChildItem -LiteralPath $root -Recurse -File -Include *.cpp,*.hpp -ErrorAction SilentlyContinue | Where-Object { $_.FullName -notmatch '\\x64\\|\\build\\|UI-review|third_party|\.bak' } | Select-String -Pattern 'auto_accept::Configure|auto_accept::Status|miscAutoAccept' | Select-Object -First 10 | ForEach-Object { (Split-Path $_.Path -Leaf)+':'+$_.LineNumber+': '+$_.Line.Trim() }

# ================= build =================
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
