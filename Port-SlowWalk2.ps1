$ErrorActionPreference='Stop'
$root='C:\Users\Owner\Documents\Cheating\Arctic-CS2'
$bh=Join-Path $root 'src\movement\BunnyHop.cpp'
$hpp=Join-Path $root 'src\movement\BunnyHop.hpp'
$mm=Join-Path $root 'src\menu\Base_Menu.cpp'
foreach($f in $bh,$hpp,$mm){ if(-not(Test-Path -LiteralPath $f)){ throw "missing $f" } }
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
foreach($f in $bh,$hpp,$mm){ Copy-Item -LiteralPath $f -Destination ($f+'.'+$stamp+'.bak') -Force }
Write-Host "backups ok $stamp"
function Once([string]$t,[string]$needle,[string]$repl,[string]$label){ $n=([regex]::Matches($t,[regex]::Escape($needle))).Count; if($n -ne 1){ throw ("ANCHOR {0} count={1}" -f $label,$n) }; Write-Host ("OK {0}" -f $label); return $t.Replace($needle,$repl) }
$bhT=[System.IO.File]::ReadAllText($bh)
$hppT=[System.IO.File]::ReadAllText($hpp)
$mmT=[System.IO.File]::ReadAllText($mm)
$nl="`n"; if($bhT.Contains("`r`n")){ $nl="`r`n" }
$setter='    std::atomic<bool> g_slowWalkRequested{ false };'+$nl+'    std::atomic<float> g_slowWalkRatio{ 0.40f };'+$nl+'    void SetSlowWalk(bool enabled, float ratio) {'+$nl+'        g_slowWalkRequested.store(enabled);'+$nl+'        if (ratio > 0.01f && ratio <= 1.0f) g_slowWalkRatio.store(ratio);'+$nl+'    }'+$nl
$body='void ApplySlowWalk(uintptr_t input, const decltype(runtime_offsets::Current())& offsets) {'+$nl+'    const bool want = g_slowWalkRequested.load() && offsets;'+$nl+'    float ratio = g_slowWalkRatio.load();'+$nl+'    if (!(ratio > 0.01f) || ratio > 1.0f) ratio = 0.40f;'+$nl+'    const float fwd = ((GetAsyncKeyState(''W'') & 0x8000) ? 1.f : 0.f) - ((GetAsyncKeyState(''S'') & 0x8000) ? 1.f : 0.f);'+$nl+'    const float lft = ((GetAsyncKeyState(''A'') & 0x8000) ? 1.f : 0.f) - ((GetAsyncKeyState(''D'') & 0x8000) ? 1.f : 0.f);'+$nl+'    static bool applied = false;'+$nl+'    movement_policy::Vec2 full{ fwd, lft };'+$nl+'    if (!want || (fwd == 0.f && lft == 0.f)) { if (applied) { if (local_memory::Write(input + inputAxesOffset, &full, sizeof(full))) applied = false; } return; }'+$nl+'    if (!offsets->globals.count("dwLocalPlayerPawn")) return;'+$nl+'    uintptr_t pawn = 0; int hp = 0; std::uint32_t fl = 0;'+$nl+'    if (!Read(offsets->client + offsets->Global("dwLocalPlayerPawn"), pawn) || !pawn) return;'+$nl+'    const auto ho = offsets->OptionalField("C_BaseEntity::m_iHealth"); const auto fo = offsets->OptionalField("C_BaseEntity::m_fFlags");'+$nl+'    if (!ho || !fo) return;'+$nl+'    if (!Read(pawn + ho, hp) || hp <= 0 || hp > 100) return;'+$nl+'    if (!Read(pawn + fo, fl) || !(fl & 1u)) { if (applied) { if (local_memory::Write(input + inputAxesOffset, &full, sizeof(full))) applied = false; } return; }'+$nl+'    movement_policy::Vec2 out{ fwd * ratio, lft * ratio };'+$nl+'    if (!std::isfinite(out.x) || !std::isfinite(out.y)) return;'+$nl+'    if (local_memory::Write(input + inputAxesOffset, &out, sizeof(out))) applied = true;'+$nl+'}'+$nl
$bhT=Once $bhT 'namespace bunny_hop {' ('namespace bunny_hop {'+$nl+$setter) 'setter'
$bhT=Once $bhT 'void __fastcall OnGatherMovement(uintptr_t input, unsigned slot) {' ($body+'        void __fastcall OnGatherMovement(uintptr_t input, unsigned slot) {') 'func'
$bhT=Once $bhT 'ApplyInputJump(input);' ('ApplyInputJump(input);'+$nl+'            ApplySlowWalk(input, offsets);') 'call'
$bhT=Once $bhT '!airStrafeRequested.load() && !inputBhop && !rage::NeedsFrameHook()' '!airStrafeRequested.load() && !inputBhop && !g_slowWalkRequested.load() && !rage::NeedsFrameHook()' 'guard1'
$bhT=Once $bhT '(!airStrafeRequested.load() && !requested.load())' '(!airStrafeRequested.load() && !requested.load() && !g_slowWalkRequested.load())' 'guard2'
$hppT=Once $hppT 'void SetContext(HWND window, bool enabled, bool menuOpen, bool airStrafe = false);' ('void SetContext(HWND window, bool enabled, bool menuOpen, bool airStrafe = false);'+$nl+'void SetSlowWalk(bool enabled, float ratio);') 'hpp'
if(-not $mmT.Contains('BunnyHop.hpp')){ $i=$mmT.IndexOf('#include'); if($i -lt 0){ throw 'menu include anchor' }; $e=$mmT.IndexOf($nl,$i); if($e -lt 0){ throw 'menu include eol' }; $mmT=$mmT.Substring(0,$e+$nl.Length)+'#include "src/movement/BunnyHop.hpp"'+$nl+$mmT.Substring($e+$nl.Length); Write-Host 'OK include' } else { Write-Host 'OK include present' }
$ui='            check("airStrafe", "Air Strafe", miscMovement[1]);'
$add=$ui+$nl+'            static bool miscSlowWalk = false;'+$nl+'            check("slowWalk", "Slow walk", miscSlowWalk);'+$nl+'            bunny_hop::SetSlowWalk(miscSlowWalk, 0.40f);'
$mmT=Once $mmT $ui $add 'menu'
[System.IO.File]::WriteAllText($bh,$bhT)
[System.IO.File]::WriteAllText($hpp,$hppT)
[System.IO.File]::WriteAllText($mm,$mmT)
Write-Host ("verify ApplySlowWalk={0} g_slow={1}" -f ([regex]::Matches($bhT,'ApplySlowWalk')).Count,([regex]::Matches($bhT,'g_slowWalkRequested')).Count)
$ob=([regex]::Matches($bhT,'\{')).Count; $cb=([regex]::Matches($bhT,'\}')).Count; Write-Host ("bhop braces {0}/{1} diff={2}" -f $ob,$cb,($ob-$cb))
$om=([regex]::Matches($mmT,'\{')).Count; $cm=([regex]::Matches($mmT,'\}')).Count; Write-Host ("menu braces {0}/{1} diff={2}" -f $om,$cm,($om-$cm))
Write-Host 'building...'
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if(-not(Test-Path -LiteralPath $vswhere)){ throw 'vswhere missing' }
$msbuild=(& $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1)
$sln=@(Get-ChildItem -LiteralPath $root -Filter '*.sln' -File | Select-Object -First 1)
if($sln.Count -eq 0){ throw 'no sln' }
$log=Join-Path $root ('build-'+$stamp+'.log')
$out=& $msbuild $sln[0].FullName /m /nologo /v:minimal /p:Configuration=Release /p:Platform=x64 *>&1
$code=$LASTEXITCODE
$out | Out-File -LiteralPath $log -Encoding utf8
Write-Host ("exit={0}" -f $code)
$errs=@($out | Where-Object { $_ -match ':\s+error\s+[A-Z]+\d+' } | ForEach-Object { ($_ -replace '\s*\[C:.*$','').Trim() } | Sort-Object -Unique)
if($errs.Count -eq 0){ Write-Host 'errors: NONE' } else { Write-Host ("errors({0})" -f $errs.Count); $errs | Select-Object -First 12 }
Get-ChildItem -LiteralPath $root -Recurse -Filter 'ArcticCS2Internal.dll' -File | Sort-Object LastWriteTime -Descending | Select-Object -First 2 | ForEach-Object { Write-Host ("DLL {0:HH:mm:ss} {1}" -f $_.LastWriteTime,$_.FullName) }
