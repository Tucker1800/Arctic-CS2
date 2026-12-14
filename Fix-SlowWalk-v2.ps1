$ErrorActionPreference='Stop'
$root='C:\Users\Owner\Documents\Cheating\Arctic-CS2'
$bh=Join-Path $root 'src\movement\BunnyHop.cpp'
if(-not(Test-Path -LiteralPath $bh)){ throw "missing $bh" }
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
Copy-Item -LiteralPath $bh -Destination ($bh+'.'+$stamp+'.bak') -Force
$t=[System.IO.File]::ReadAllText($bh)
$nl="`n"; if($t.Contains("`r`n")){ $nl="`r`n" }
$startMark='void ApplySlowWalk(uintptr_t input'
$endMark='void __fastcall OnGatherMovement(uintptr_t input, unsigned slot) {'
$si=$t.IndexOf($startMark)
$ei=$t.IndexOf($endMark)
if($si -lt 0){ throw 'ApplySlowWalk not found' }
if($ei -lt 0 -or $ei -le $si){ throw 'OnGatherMovement anchor not found after ApplySlowWalk' }
$newFn='void ApplySlowWalk(uintptr_t input, const decltype(runtime_offsets::Current())& offsets) {'+$nl
$newFn+='    float ratio = g_slowWalkRatio.load();'+$nl
$newFn+='    if (!(ratio > 0.01f) || ratio > 1.0f) ratio = 0.40f;'+$nl
$newFn+='    static float baseF = 0.f, baseL = 0.f;'+$nl
$newFn+='    static int lastKeys = -1;'+$nl
$newFn+='    static bool applied = false;'+$nl
$newFn+='    const bool kW = (GetAsyncKeyState(''W'') & 0x8000) != 0;'+$nl
$newFn+='    const bool kS = (GetAsyncKeyState(''S'') & 0x8000) != 0;'+$nl
$newFn+='    const bool kA = (GetAsyncKeyState(''A'') & 0x8000) != 0;'+$nl
$newFn+='    const bool kD = (GetAsyncKeyState(''D'') & 0x8000) != 0;'+$nl
$newFn+='    const int keys = (kW?1:0)|(kS?2:0)|(kA?4:0)|(kD?8:0);'+$nl
$newFn+='    movement_policy::Vec2 raw{ 0.f, 0.f };'+$nl
$newFn+='    if (!local_memory::Read(input + inputAxesOffset, &raw, sizeof(raw))) return;'+$nl
$newFn+='    if (keys != lastKeys) { baseF = raw.x; baseL = raw.y; lastKeys = keys; }'+$nl
$newFn+='    const bool want = g_slowWalkRequested.load() && offsets;'+$nl
$newFn+='    if (!want) { if (applied) { movement_policy::Vec2 full{ baseF, baseL }; if (local_memory::Write(input + inputAxesOffset, &full, sizeof(full))) applied = false; } return; }'+$nl
$newFn+='    if (!offsets->globals.count("dwLocalPlayerPawn")) return;'+$nl
$newFn+='    uintptr_t pawn = 0; int hp = 0; std::uint32_t fl = 0;'+$nl
$newFn+='    if (!Read(offsets->client + offsets->Global("dwLocalPlayerPawn"), pawn) || !pawn) return;'+$nl
$newFn+='    const auto ho = offsets->OptionalField("C_BaseEntity::m_iHealth");'+$nl
$newFn+='    const auto fo = offsets->OptionalField("C_BaseEntity::m_fFlags");'+$nl
$newFn+='    if (!ho || !fo) return;'+$nl
$newFn+='    if (!Read(pawn + ho, hp) || hp <= 0 || hp > 100) return;'+$nl
$newFn+='    const bool grounded = Read(pawn + fo, fl) && (fl & 1u);'+$nl
$newFn+='    if (!grounded || keys == 0 || (baseF == 0.f && baseL == 0.f)) {'+$nl
$newFn+='        if (applied) { movement_policy::Vec2 full{ baseF, baseL }; if (local_memory::Write(input + inputAxesOffset, &full, sizeof(full))) applied = false; }'+$nl
$newFn+='        return;'+$nl
$newFn+='    }'+$nl
$newFn+='    movement_policy::Vec2 out{ baseF * ratio, baseL * ratio };'+$nl
$newFn+='    if (!std::isfinite(out.x) || !std::isfinite(out.y)) return;'+$nl
$newFn+='    if (local_memory::Write(input + inputAxesOffset, &out, sizeof(out))) applied = true;'+$nl
$newFn+='}'+$nl
$t=$t.Substring(0,$si)+$newFn+$t.Substring($ei)
[System.IO.File]::WriteAllText($bh,$t)
Write-Host 'replaced ApplySlowWalk'
$ob=([regex]::Matches($t,'\{')).Count; $cb=([regex]::Matches($t,'\}')).Count; Write-Host ("bhop braces {0}/{1} diff={2}" -f $ob,$cb,($ob-$cb))
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$msbuild=(& $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1)
$sln=@(Get-ChildItem -LiteralPath $root -Filter '*.sln' -File | Select-Object -First 1)
$log=Join-Path $root ('build-'+$stamp+'.log')
$out=& $msbuild $sln[0].FullName /m /nologo /v:minimal /p:Configuration=Release /p:Platform=x64 *>&1
$out | Out-File -LiteralPath $log -Encoding utf8
Write-Host ("exit="+$LASTEXITCODE)
$errs=@($out | Where-Object { $_ -match ':\s+error\s+[A-Z]+\d+' } | ForEach-Object { ($_ -replace '\s*\[C:.*$','').Trim() } | Sort-Object -Unique)
if($errs.Count -eq 0){ Write-Host 'errors: NONE' } else { Write-Host ("errors("+$errs.Count+")"); $errs | Select-Object -First 8 }
Get-ChildItem -LiteralPath $root -Recurse -Filter 'ArcticCS2Internal.dll' -File | Sort-Object LastWriteTime -Descending | Select-Object -First 1 | ForEach-Object { Write-Host ("DLL {0:HH:mm:ss} {1}" -f $_.LastWriteTime,$_.FullName) }
