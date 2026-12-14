$ErrorActionPreference='Stop'
$root='C:\Users\Owner\Documents\Cheating\Arctic-CS2'
$bh  =Join-Path $root 'src\movement\BunnyHop.cpp'
$hpp =Join-Path $root 'src\movement\BunnyHop.hpp'
$mm  =Join-Path $root 'src\menu\Base_Menu.cpp'
foreach($p in $bh,$hpp,$mm){ if(-not(Test-Path -LiteralPath $p)){throw "missing $p"} }
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
foreach($p in $bh,$hpp,$mm){ Copy-Item -LiteralPath $p -Destination "$p.$stamp.bak" -Force }
"backups: .$stamp.bak"

function Once([string]$t,[string]$needle,[string]$repl,[string]$label){
  $n=([regex]::Matches($t,[regex]::Escape($needle))).Count
  if($n -ne 1){ throw "ANCHOR '$label' count=$n (expected 1) — aborted, nothing written" }
  Write-Host "OK  $label"
  return $t.Replace($needle,$repl)
}

$hppT=[System.IO.File]::ReadAllText($hpp)
$bhT =[System.IO.File]::ReadAllText($bh)
$mmT =[System.IO.File]::ReadAllText($mm)
$nl  = if($bhT.Contains("`r`n")){"`r`n"}else{"`n"}

$setter=@'
    std::atomic<bool> g_slowWalkRequested{ false };
    std::atomic<float> g_slowWalkRatio{ 0.40f };
    void SetSlowWalk(bool enabled, float ratio) {
        g_slowWalkRequested.store(enabled);
        if (ratio > 0.01f && ratio <= 1.0f) g_slowWalkRatio.store(ratio);
    }
'@

$func=@'
void ApplySlowWalk(uintptr_t input, const decltype(runtime_offsets::Current())& offsets) {
    const bool want = g_slowWalkRequested.load() && offsets;
    float ratio = g_slowWalkRatio.load();
    if (!(ratio > 0.01f) || ratio > 1.0f) ratio = 0.40f;
    const float kf = (GetAsyncKeyState('W') & 0x8000) ? 1.f : 0.f;
    const float kb = (GetAsyncKeyState('S') & 0x8000) ? 1.f : 0.f;
    const float kl = (GetAsyncKeyState('A') & 0x8000) ? 1.f : 0.f;
    const float kr = (GetAsyncKeyState('D') & 0x8000) ? 1.f : 0.f;
    const float fwd = kf - kb;
    const float left = kl - kr;
    static bool applied = false;
    if (!want) {
        if (applied) { movement_policy::Vec2 full{ fwd, left }; if (local_memory::Write(input + inputAxesOffset, &full, sizeof(full))) applied = false; }
        return;
    }
    uintptr_t pawn = 0; int health = 0; std::uint32_t flags = 0;
    if (!offsets->globals.count("dwLocalPlayerPawn")) return;
    const auto pawnOffset = offsets->Global("dwLocalPlayerPawn");
    const auto healthOffset = offsets->OptionalField("C_BaseEntity::m_iHealth");
    const auto flagsOffset = offsets->OptionalField("C_BaseEntity::m_fFlags");
    if (!pawnOffset || !healthOffset || !flagsOffset) return;
    if (!Read(offsets->client + pawnOffset, pawn) || !pawn) return;
    if (!Read(pawn + healthOffset, health) || health <= 0 || health > 100) return;
    const bool grounded = Read(pawn + flagsOffset, flags) && (flags & 1u);
    if (!grounded || (fwd == 0.f && left == 0.f)) {
        if (applied) { movement_policy::Vec2 full{ fwd, left }; if (local_memory::Write(input + inputAxesOffset, &full, sizeof(full))) applied = false; }
        return;
    }
    movement_policy::Vec2 out{ fwd * ratio, left * ratio };
    if (!std::isfinite(out.x) || !std::isfinite(out.y)) return;
    if (local_memory::Write(input + inputAxesOffset, &out, sizeof(out))) applied = true;
}
'@

# --- BunnyHop.cpp ---
$bhT = Once $bhT 'namespace bunny_hop {' ("namespace bunny_hop {" + $nl + $setter) 'bhop ns+setter'
$bhT = Once $bhT 'void __fastcall OnGatherMovement(uintptr_t input, unsigned slot) {' ($func + $nl + '        ' + 'void __fastcall OnGatherMovement(uintptr_t input, unsigned slot) {') 'bhop insert ApplySlowWalk'
$bhT = Once $bhT 'ApplyInputJump(input);' ('ApplyInputJump(input);' + $nl + '            ApplySlowWalk(input, offsets);') 'bhop call ApplySlowWalk'
$bhT = Once $bhT '!airStrafeRequested.load() && !inputBhop && !rage::NeedsFrameHook()' '!airStrafeRequested.load() && !inputBhop && !g_slowWalkRequested.load() && !rage::NeedsFrameHook()' 'bhop MaintainStrafe guard'
$bhT = Once $bhT '(!airStrafeRequested.load() && !requested.load())' '(!airStrafeRequested.load() && !requested.load() && !g_slowWalkRequested.load())' 'bhop OnCurrentMove guard'

# --- BunnyHop.hpp ---
$hppT = Once $hppT 'void SetContext(HWND window, bool enabled, bool menuOpen, bool airStrafe = false);' ('void SetContext(HWND window, bool enabled, bool menuOpen, bool airStrafe = false);' + $nl + 'void SetSlowWalk(bool enabled, float ratio);') 'hpp decl'

# --- Base_Menu.cpp ---
if(-not $mmT.Contains('BunnyHop.hpp')){
  $i=$mmT.IndexOf('#include'); if($i -lt 0){throw "menu: no include line"}
  $e=$mmT.IndexOf($nl,$i); if($e -lt 0){throw "menu: no newline after include"}
  $mmT=$mmT.Substring(0,$e+$nl.Length) + '#include "src/movement/BunnyHop.hpp"' + $nl + $mmT.Substring($e+$nl.Length)
  Write-Host 'OK  menu include added'
} else { Write-Host 'OK  menu include present' }
$ui = '            check("airStrafe", "Air Strafe", miscMovement[1]);'
$mmT = Once $mmT $ui ($ui + $nl + '            static bool miscSlowWalk = false;' + $nl + '            check("slowWalk", "Slow walk", miscSlowWalk);' + $nl + '            bunny_hop::SetSlowWalk(miscSlowWalk, 0.40f);') 'menu card controls'

[System.IO.File]::WriteAllText($bh,$bhT)
[System.IO.File]::WriteAllText($hpp,$hppT)
[System.IO.File]::WriteAllText($mm,$mmT)
"`nverify: ApplySlowWalk=$(([regex]::Matches($bhT,'ApplySlowWalk')).Count) g_slow=$(([regex]::Matches($bhT,'g_slowWalkRequested')).Count) SetSlowWalk=$(([regex]::Matches($bhT,'SetSlowWalk')).Count)"
$ob=([regex]::Matches($bhT,'\{')).Count; $cb=([regex]::Matches($bhT,'\}')).Count
"braces bhop open=$ob close=$cb diff=$($ob-$cb)"
$om=([regex]::Matches($mmT,'\{')).Count; $cm=([regex]::Matches($mmT,'\}')).Count
"braces menu open=$om close=$cm diff=$($om-$cm)"

"`nbuilding..."
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if(-not(Test-Path -LiteralPath $vswhere)){throw "vswhere missing"}
$msbuild=(& $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1)
$sln=@(Get-ChildItem -LiteralPath $root -Filter '*.sln' -File | Select-Object -First 1)
if($sln.Count -eq 0){throw "no .sln"}
$log=Join-Path $root ("build-{0}.log" -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
$out=& $msbuild $sln[0].FullName /m /nologo /v:minimal /p:Configuration=Release /p:Platform=x64 *>&1
$code=$LASTEXITCODE
$out | Out-File -LiteralPath $log -Encoding utf8
"exit=$code"
$errs=@($out | Where-Object { $_ -match ':\s+error\s+[A-Z]+\d+' } | ForEach-Object { ($_ -replace '\s*\[C:.*$','').Trim() } | Sort-Object -Unique)
if($errs.Count -eq 0){ "errors: NONE" } else { "errors($($errs.Count)):"; $errs | Select-Object -First 12 }
"`nDLL:"
Get-ChildItem -LiteralPath $root -Recurse -Filter 'ArcticCS2Internal.dll' -File | Sort-Object LastWriteTime -Descending | Select-Object -First 2 | ForEach-Object { '  {0:HH:mm:ss}  {1}' -f $_.LastWriteTime,$_.FullName }
