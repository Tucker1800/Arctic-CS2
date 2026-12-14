$ErrorActionPreference='Stop'
$root='C:\Users\Owner\Documents\Cheating\Arctic-CS2'
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
$T=Join-Path $env:TEMP ("batchABDEF_{0}" -f $stamp); New-Item -ItemType Directory -Path $T -Force|Out-Null
$logf=Join-Path $T 'report.txt'
function Log([string]$m){ Write-Host $m; Add-Content -LiteralPath $logf -Value $m -Encoding UTF8 }
function BK([string]$p){ Copy-Item -LiteralPath $p -Destination ("{0}.{1}.bak" -f $p,$stamp) -Force }
function SV([string]$p,[string]$c){ [IO.File]::WriteAllText($p,$c,(New-Object System.Text.UTF8Encoding($false))) }
function CloseBrace([string]$s,[int]$open){ $d=0; for($i=$open;$i -lt $s.Length;$i++){ $ch=$s[$i]; if($ch -eq '{'){$d++} elseif($ch -eq '}'){$d--; if($d -eq 0){return $i}} } return -1 }
$all=Get-ChildItem $root -Recurse -File -Include *.cpp,*.hpp,*.h | Where-Object { $_.FullName -notmatch '\\x64\\|\\\.vs\\' }
function GetFile([string]$n){ $all | Where-Object { $_.Name -eq $n } | Select-Object -First 1 }
$changed=@()

# ============ A + B on BunnyHop.cpp ============
try{
  $bh=GetFile 'BunnyHop.cpp'
  if(-not $bh){ throw 'BunnyHop.cpp missing' }
  $s=[IO.File]::ReadAllText($bh.FullName); $orig=$s
  # ensure <cmath> for sqrtf
  if($s -notmatch '#include\s*<cmath>'){
    $im=[regex]::Match($s,'(?m)^[ \t]*#include[^\r\n]*$')
    if($im.Success){ $s=$s.Insert($im.Index+$im.Length,"`r`n#include <cmath>") }
  }
  # --- A: magnitude scaling ---
  $m=[regex]::Match($s,'ApplyAirStrafe\s*\(([^)]*)\)\s*\{')
  if($m.Success){
    $ob=$s.IndexOf('{',$m.Index); $j=CloseBrace $s $ob
    $body=$s.Substring($ob,$j-$ob+1)
    [IO.File]::WriteAllText((Join-Path $T 'applyair_before.txt'),$body)
    if(($body -match 'rawAxes|__am|magnitude') -or ($body -match '__af')){
      Log 'A) auto-strafe: already magnitude-corrected'
    } else {
      $pm=[regex]::Match($body,'(\w+)\s*\+\s*0x270')
      if($pm.Success){
        $ptr=$pm.Groups[1].Value
        $ins='float __am = sqrtf(*reinterpret_cast<float*>(reinterpret_cast<uintptr_t>('+$ptr+')+0x270)* *reinterpret_cast<float*>(reinterpret_cast<uintptr_t>('+$ptr+')+0x270) + *reinterpret_cast<float*>(reinterpret_cast<uintptr_t>('+$ptr+')+0x274)* *reinterpret_cast<float*>(reinterpret_cast<uintptr_t>('+$ptr+')+0x274));'
        $tail=@(
          '{ float* __af = reinterpret_cast<float*>(reinterpret_cast<uintptr_t>(' + $ptr + ')+0x270);'
          '  float* __as = reinterpret_cast<float*>(reinterpret_cast<uintptr_t>(' + $ptr + ')+0x274);'
          '  if (__am > 1.01f && __am < 1024.f && *__af < 1.5f && *__af > -1.5f && *__as < 1.5f && *__as > -1.5f) { *__af *= __am; *__as *= __am; } }'
        ) -join "`r`n"
        $newBody='{'+ "`r`n    " + $ins + "`r`n" + $body.Substring(1,$body.Length-2) + "`r`n    " + $tail + "`r`n}"
        $s=$s.Substring(0,$ob)+$newBody+$s.Substring($j+1)
        Log ("A) auto-strafe: magnitude scaling inserted (ptr=$ptr)")
      } else { Log 'A) MISS: no 0x270/0x274 in ApplyAirStrafe - see applyair_before.txt' }
    }
  } else { Log 'A) MISS: ApplyAirStrafe signature not found' }
  # --- B: gates ---
  $g0=$s
  $s=[regex]::Replace($s,'\s*\|\|\s*menuOpen\.load\(\)','')
  $s=[regex]::Replace($s,'\s*\|\|\s*GetForegroundWindow\(\)\s*!=\s*window','')
  $s=[regex]::Replace($s,'\s*\|\|\s*!\s*window\b','')
  $s=[regex]::Replace($s,'\s*\|\|\s*\(\s*!\s*airStrafeRequested\.load\(\)\s*&&\s*!\s*requested\.load\(\)\s*&&\s*!\s*g_slowWalkRequested\.load\(\)\s*\)','')
  if($s -ne $g0){ Log 'B) bhop: menuOpen/fg/window/request gates removed' } else { Log 'B) MISS: gate pattern not found' }
  if($s -ne $orig){ BK $bh.FullName; SV $bh.FullName $s; $changed+=$bh.Name; Log 'BunnyHop.cpp written' }
} catch { Log ("A/B ERR: {0}" -f $_.Exception.Message) }

# ============ D: skin changer guards ============
try{
  $sk=GetFile 'SkinRuntime.cpp'
  if(-not $sk){ throw 'SkinRuntime.cpp missing' }
  $s=[IO.File]::ReadAllText($sk.FullName); $orig=$s
  $atCount=([regex]::Matches($s,'\.at\s*\(')).Count
  $findCount=([regex]::Matches($s,'->second')).Count
  Log ("D) skin: .at(={0} ->second={1}" -f $atCount,$findCount)
  $m=[regex]::Match($s,'([\w:<>\*&\s]+?)\bSelectOffsets\s*\(([^)]*)\)\s*\{')
  if($m.Success){
    $ret=$m.Groups[1].Value.Trim(); $isVoid=$ret -match '\bvoid\b'
    $ob=$s.IndexOf('{',$m.Index); $j=CloseBrace $s $ob
    $inner=$s.Substring($ob+1,$j-$ob-1)
    if($inner -match 'ARCTIC-SKIN-GUARD'){ Log 'D) skin: guard already present' }
    else{
      $c = if($isVoid){'catch(...){ /* ARCTIC-SKIN-GUARD */ }'} else {'catch(...){ /* ARCTIC-SKIN-GUARD */ return {}; }'}
      $newInner="`r`n  try { // ARCTIC-SKIN-GUARD"+$inner+"`r`n  } "+$c+"`r`n"
      $s=$s.Substring(0,$ob+1)+$newInner+$s.Substring($j)
      BK $sk.FullName; SV $sk.FullName $s; $changed+=$sk.Name
      Log ("D) skin: SelectOffsets wrapped try/catch (ret='{0}')" -f $ret)
    }
  } else { Log 'D) MISS: SelectOffsets not found' }
} catch { Log ("D ERR: {0}" -f $_.Exception.Message) }

# ============ E/F: auto-accept wiring + discovery ============
try{
  $ac=GetFile 'AutoAcceptCore.cpp'; $menu=GetFile 'Base_Menu.cpp'
  if($ac){
    $a=[IO.File]::ReadAllText($ac.FullName)
    Log ("E) auto-accept: CreateMove-less core present, ANYBUILD={0} SOFTBIND={1}" -f ($a -match 'ARCTIC-ANYBUILD'),($a -match 'ARCTIC-SOFTBIND'))
    $cfg=([regex]::Matches($a,'Configure\s*\(')).Count
    Log ("E) Configure( hits in core = {0}" -f $cfg)
  } else { Log 'E) MISS: AutoAcceptCore.cpp' }
  if($menu){
    $ms=[IO.File]::ReadAllText($menu.FullName); $mo=$ms
    $line=($ms -split "`r?`n") | Where-Object { $_ -match 'miscAutoAccept' -and $_ -match 'Checkbox' } | Select-Object -First 1
    if($line -and $line -notmatch 'Configure'){
      $var=[regex]::Match($line,'&\s*([\w:\.]+)\s*\)').Groups[1].Value
      if($var){
        $idx=$ms.IndexOf($line)
        if($idx -ge 0){ $ms=$ms.Insert($idx+$line.Length,"`r`n            auto_accept::Configure("+$var+"); // ARCTIC-ACCEPT") }
        # ensure header visible
        $ach=Get-ChildItem $root -Recurse -Filter 'AutoAccept*.hpp' | Select-Object -First 1
        if($ach){
          $inc='#include "'+$ach.Name+'"'
          if($ms -notmatch ('#include\s*"' + [regex]::Escape($ach.Name) + '"')){
            $im=[regex]::Match($ms,'(?m)^[ \t]*#include[^\r\n]*$')
            if($im.Success){ $ms=$ms.Insert($im.Index+$im.Length,"`r`n"+$inc+" // ARCTIC-ACCEPT") }
          }
        }
        BK $menu.FullName; SV $menu.FullName $ms; $changed+=$menu.Name
        Log ("E/F) auto-accept: checkbox wired -> Configure({0})" -f $var)
      } else { Log 'E/F) MISS: could not parse checkbox variable' }
    } elseif($line){ Log 'E/F) auto-accept: checkbox already calls Configure' }
    else { Log 'E/F) MISS: no miscAutoAccept Checkbox line in Base_Menu.cpp' }
  }
} catch { Log ("E/F ERR: {0}" -f $_.Exception.Message) }

# ============ grenade probe (no code change) ============
try{
  foreach($pat in 'TraceShape','CGameTrace','Ray_t','VPhysX','PhysMesh','CMesh'){
    $h=$all | Select-String -Pattern $pat -SimpleMatch | Select-Object -First 1
    Log ("G) {0,-12} n={1} {2}" -f $pat,($all|Select-String -Pattern $pat -SimpleMatch).Count,$(if($h){(Split-Path $h.Path -Leaf)+':'+$h.LineNumber}else{'-'}))
  }
} catch { Log ("G ERR: {0}" -f $_.Exception.Message) }

# ============ build ============
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$msb=& $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe'|Select-Object -First 1
$proj=Get-ChildItem $root -Filter *.vcxproj -File|Select-Object -First 1
$blog=Join-Path $T 'build.log'
$out=& $msb $proj.FullName /t:Build /p:Configuration=Release /p:Platform=x64 /m /v:m 2>&1
$out|Out-File $blog -Encoding utf8
$e=($out|Select-String ': error ').Count
"changed: " + ($changed -join ', ')
"BUILD exit=$LASTEXITCODE errors=$e log=$blog"
if($e){ $out|Select-String ': error '|Select-Object -First 5|%{$_.Line.Trim()} }
