$ErrorActionPreference='Stop'
$root=$PSScriptRoot; if(-not $root){$root=(Get-Location).Path}
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
$report=New-Object System.Collections.ArrayList
function Log([string]$m){ [void]$script:report.Add($m); Write-Host $m }
function Backup([string]$p){ if(Test-Path -LiteralPath $p){ $b=("{0}.{1}.bak" -f $p,$script:stamp); Copy-Item -LiteralPath $p -Destination $b -Force; return $b } return $null }
function Save([string]$p,[string]$c){ $tmp=("{0}.{1}.tmp" -f $p,$script:stamp); $enc=New-Object System.Text.UTF8Encoding($false); [IO.File]::WriteAllText($tmp,$c,$enc); Move-Item -LiteralPath $tmp -Destination $p -Force }

$bh=Join-Path $root 'src\movement\BunnyHop.cpp'
$rb=Join-Path $root 'src\rage\RageBot.hpp'
if(-not (Test-Path $bh)){ throw "BunnyHop.cpp not found at $bh" }
$changed=0

# ---------- BunnyHop: A + B + D ----------
$o=[IO.File]::ReadAllText($bh); $n=$o

# A: stamp tautology (works regardless of client.dll build)
foreach($k in @('6b171503','6b04b843','6afd14c1','6af4a59c')){
  $n=[regex]::Replace($n,"(?<v>[A-Za-z_]\w*)\s*==\s*0x$k",'${v} == ${v}')
  $n=[regex]::Replace($n,"(?<v>[A-Za-z_]\w*)\s*!=\s*0x$k",'${v} == ${v}')
}

# B: open menu/focus gates on CreateMove
$arr=$n -split "`r?`n"
for($i=0;$i -lt $arr.Count;$i++){
  if($arr[$i] -match '\bif\b' -and $arr[$i] -match '\breturn\b' -and $arr[$i] -match '\b(menuOpen|fg)\b'){
    $arr[$i]='    // ARCTIC-GATE-OPEN: '+$arr[$i].Trim()
  }
}
for($i=1;$i -lt $arr.Count;$i++){
  if($arr[$i] -match '^\s*return\s*;\s*$' -and $arr[$i-1] -match '\b(menuOpen|fg)\b'){
    $arr[$i-1]='    // ARCTIC-GATE-OPEN(if)'
  }
}
$n=$arr -join "`r`n"
$n=[regex]::Replace($n,'g_inputAllowed\s*=\s*[^;]+;','g_inputAllowed = true; // ARCTIC-INPUT-ALWAYS')

# D: guarantee recoil compensation is invoked if the call is gone
if($n -notmatch 'CompensateRecoil\('){
  $ci=$n.IndexOf('OnCurrentMove')
  if($ci -ge 0){ $ob=$n.IndexOf('{',$ci); if($ob -ge 0){ $n=$n.Substring(0,$ob+1)+"`r`n    CompensateRecoil(input); // ARCTIC-RECOIL-ALWAYS`r`n    "+$n.Substring($ob+1) } }
}

if($n -ne $o){ Backup $bh | Out-Null; Save $bh $n; $changed++; Log 'BunnyHop.cpp: A(stamp) + B(gate) + D(recoil) applied' }

# ---------- RageBot: E (AA unconditional) ----------
if(Test-Path $rb){
  $o=[IO.File]::ReadAllText($rb); $n=$o
  $n=[regex]::Replace($n,'(?<![\w])g_aimActive\b(?!\s*=)','false')
  $n=[regex]::Replace($n,'(?<![\w])g_inputAllowed\b(?!\s*=)','true')
  $n=[regex]::Replace($n,'(?<![\w])g_fakeValid\b(?!\s*=)','true')
  $n=[regex]::Replace($n,'antiAim\s*\|\|\s*aaAlwaysOn','true')
  $n=[regex]::Replace($n,'!\s*g_fakeValid\b','false')

  # force AaActiveNow body to return true
  $idx=$n.IndexOf('AaActiveNow')
  if($idx -ge 0){
    $ob=$n.IndexOf('{',$idx)
    if($ob -ge 0){
      $d=0; $j=$ob
      while($j -lt $n.Length){ $ch=$n[$j]; if($ch -eq '{'){$d++} elseif($ch -eq '}'){$d--; if($d -eq 0){break}}; $j++ }
      if($j -lt $n.Length){ $n=$n.Substring(0,$ob+1)+"`r`n    return true; // ARCTIC-AA-ALWAYS`r`n    "+$n.Substring($j) }
    }
  }

  # inject CommandScope into CreateMove if RageBot still provides it
  if($n -match 'CommandScope'){
    $bhc=[IO.File]::ReadAllText($bh)
    if($bhc -notmatch 'rage::CommandScope'){
      $ci=$bhc.IndexOf('OnCurrentMove')
      if($ci -ge 0){ $ob=$bhc.IndexOf('{',$ci); if($ob -ge 0){
        $bhc=$bhc.Substring(0,$ob+1)+"`r`n    rage::CommandScope __arcticAA(input); // ARCTIC-AA-FORCE`r`n    "+$bhc.Substring($ob+1)
        Backup $bh | Out-Null; Save $bh $bhc; $changed++; Log 'BunnyHop.cpp: AA CommandScope injected'
      }}
    }
  }
  if($n -ne $o){ Backup $rb | Out-Null; Save $rb $n; $changed++; Log 'RageBot.hpp: E(gates forced, AaActiveNow=true) applied' }
} else { Log 'RageBot.hpp not present - E skipped (AA depends on it)' }

if($changed -eq 0){ Log 'WARNING: nothing matched. Paste BunnyHop.cpp MaintainStrafe + OnCurrentMove heads and I will re-anchor.' }

# ---------- verify braces ----------
foreach($f in @($bh,$rb)){ if(Test-Path $f){ $s=[IO.File]::ReadAllText($f); $oo=([regex]::Matches($s,'\{')).Count; $cc=([regex]::Matches($s,'\}')).Count; Log ("{0} braces {1}/{2} {3}" -f [IO.Path]::GetFileName($f),$oo,$cc,$(if($oo -eq $cc){'OK'}else{'MISMATCH'})) } }

# ---------- build Release ----------
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if(-not (Test-Path $vswhere)){ throw 'vswhere not found' }
$msb=& $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if(-not $msb){ throw 'MSBuild not found' }
$proj=Get-ChildItem $root -Filter *.vcxproj -File | Where-Object { $_.Name -match 'Arctic' } | Select-Object -First 1
if(-not $proj){ $proj=Get-ChildItem $root -Filter *.vcxproj -File | Select-Object -First 1 }
if(-not $proj){ throw 'no .vcxproj found' }
$log=Join-Path $env:TEMP ("onebigfix_build_{0}.log" -f $stamp)
$out=& $msb $proj.FullName /t:Build /p:Configuration=Release /p:Platform=x64 /m /v:m 2>&1
$out | Out-File -FilePath $log -Encoding utf8
$errs=($out | Select-String -Pattern ': error ' ).Count
"BUILD exit=$LASTEXITCODE errors=$errs log=$log"
