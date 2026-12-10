<#
.SYNOPSIS  Rage v5: zero-punch no recoil, frame-path AA, model pitch clamp, no spread.
.DESCRIPTION
  * RageSettings.hpp: adds noSpread + visit.
  * RageMenu.hpp: adds a "Remove spread" row in Automation.
  * RageBot.hpp: removes every AA helper, emits one canonical block:
      - no recoil: zero punch on the pawn at render start (visual only)
      - AA computed in ApplyVisualFrame so it always runs
      - model eye-angle pitch clamped to +/-60 (stops the half-missing model)
      - command pitch stays full for other players
      - no spread: zero accuracy penalty on the active weapon
      - pointer-first command write, no blind offsets
      - NeedsFrameHook covers aaAlwaysOn and noSpread
.PARAMETER Root    Repo root (defaults to cwd).
.PARAMETER DryRun  Report only.
#>
[CmdletBinding()]
param(
    [string]$Root = (Get-Location).Path,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
function RFile([string]$rel) {
    $p = $rel
    if (-not [IO.Path]::IsPathRooted($p)) { $p = Join-Path $Root $rel }
    if (-not (Test-Path -LiteralPath $p)) { throw "Not found: $p" }
    return (Resolve-Path -LiteralPath $p).Path
}
function Get-Spans([string]$text, [string]$sig) {
    $out = New-Object System.Collections.ArrayList
    foreach ($m in [regex]::new($sig).Matches($text)) {
        $i = $text.IndexOf('{', $m.Index)
        if ($i -lt 0) { continue }
        $d = 0; $end = -1
        for ($k = $i; $k -lt $text.Length; $k++) {
            $c = $text[$k]
            if ($c -eq '{') { $d++ } elseif ($c -eq '}') { $d--; if ($d -eq 0) { $end = $k + 1; break } }
        }
        if ($end -gt 0) { [void]$out.Add([pscustomobject]@{ Start = $m.Index; End = $end }) }
    }
    return @($out)
}

$setPath  = RFile 'src\rage\RageSettings.hpp'
$menuPath = RFile 'src\rage\RageMenu.hpp'
$ragePath = RFile 'src\rage\RageBot.hpp'

# ---------- settings ----------
$s = [IO.File]::ReadAllText($setPath)
$sOrig = $s
if ($s -notmatch 'bool\s+noSpread\s*=') {
    $s = [regex]::Replace($s, '(?m)^([ \t]*bool[ \t]+noRecoil[ \t]*=[ \t]*false;[^\r\n]*)',
        ('$1' + "`n" + '    bool  noSpread   = false;   // zero the active weapon accuracy penalty'))
}
if ($s -notmatch 'visit\("rage\.noSpread"') {
    $s = [regex]::Replace($s, '(?m)^([ \t]*)visit\("rage\.noRecoil",\s*s\.noRecoil\);',
        ('$1visit("rage.noRecoil",           s.noRecoil);' + "`n" + '    visit("rage.noSpread",            s.noSpread);'))
}

# ---------- menu ----------
$m = [IO.File]::ReadAllText($menuPath)
$mOrig = $m
if ($m -notmatch 'rageNoSpread') {
    $anchor = 'api.check("rageAutofire", "Auto fire", settings.autofire, nullptr, true, true, nullptr, false);'
    if ($m.Contains($anchor)) {
        $m = $m.Replace($anchor, $anchor + "`n" +
            '            api.check("rageNoSpread", "Remove spread", settings.noSpread, nullptr, true, true, nullptr, false);')
    } else {
        Write-Host '  [!] Automation anchor missing in RageMenu.hpp; add the checkbox by hand.' -ForegroundColor Yellow
    }
}

# ---------- RageBot ----------
$t = [IO.File]::ReadAllText($ragePath)
$nl = if ($t.Contains("`r`n")) { "`r`n" } else { "`n" }
$sigs = @(
    'inline\s+bool\s+ReadPunch\s*\(',
    'inline\s+void\s+WriteZeroPunch\s*\(',
    'inline\s+void\s+NoSpreadWrite\s*\(',
    'inline\s+bool\s+AaActiveNow\s*\(',
    'inline\s+void\s+BeforeCommand\s*\(',
    'inline\s+void\s+ApplyPreCommandAngles\s*\(',
    'inline\s+void\s+RestoreLocalView\s*\(',
    'inline\s+void\s+ApplyVisualFrame\s*\(',
    'inline\s+uintptr_t\s+CmdAnglesPointer\s*\(',
    'inline\s+uintptr_t\s+CmdInlineAnglesOffset\s*\(',
    'inline\s+uintptr_t\s+CmdViewAnglesOffset\s*\(',
    'inline\s+void\s+ApplyCommandAngles\s*\('
)
$spans = @()
foreach ($sig in $sigs) { $spans += Get-Spans $t $sig }
Write-Host ("Removing {0} old definition(s)." -f $spans.Count) -ForegroundColor Cyan
foreach ($x in ($spans | Sort-Object Start -Descending)) {
    $t = $t.Substring(0, $x.Start) + $t.Substring($x.End)
}
foreach ($rx in @('(?m)^[ \t]*inline\s+float\s+g_savedPitch[^\r\n]*\r?\n',
                  '(?m)^[ \t]*inline\s+bool\s+g_savedValid[^\r\n]*\r?\n',
                  '(?m)^[ \t]*inline\s+float\s+g_recPunch[^\r\n]*\r?\n',
                  '(?m)^[ \t]*inline\s+bool\s+g_recInit[^\r\n]*\r?\n')) {
    $t = [regex]::Replace($t, $rx, '')
}
$lines = [System.Collections.Generic.List[string]](($t -split "`r?`n"))
$seen = $false
for ($i = $lines.Count - 1; $i -ge 0; $i--) {
    if ($lines[$i] -match 'inline\s+std::atomic<bool>\s+g_aimActive') {
        if ($seen) { $lines.RemoveAt($i) } else { $seen = $true }
    }
}
if (-not $seen) {
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match 'inline\s+std::atomic<bool>\s+g_holding') {
            $lines.Insert($i + 1, 'inline std::atomic<bool> g_aimActive{false};'); $seen = $true; break
        }
    }
}
$stores = @()
for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match 'g_aimActive\.store') { $stores += $i } }
if ($stores.Count -gt 1) { for ($j = $stores.Count - 1; $j -ge 1; $j--) { $lines.RemoveAt($stores[$j]) } }
if ($stores.Count -eq 0) {
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match 'const bool active = settings\.enabled') {
            $lines.Insert($i + 1, '    g_aimActive.store(active, std::memory_order_relaxed);'); break
        }
    }
}
$t = $lines -join $nl

$canon = @'
inline float g_savedPitch = 0.f, g_savedYaw = 0.f;
inline bool g_savedValid = false;

inline bool ReadPunch(const runtime_offsets::Snapshot& o, uintptr_t local, float out[2]) {
    out[0] = out[1] = 0.f;
    if (!local) return false;
    const auto ok = [](float a, float b) {
        return std::isfinite(a) && std::isfinite(b) && std::fabs(a) < 45.f && std::fabs(b) < 60.f;
    };
    for (const char* n : {"C_CSPlayerPawn::m_pAimPunchServices", "C_CSPlayerPawnBase::m_pAimPunchServices"}) {
        const auto off = o.OptionalField(n);
        uintptr_t svc = 0;
        if (!off || !local_memory::Read(local + off, &svc, sizeof(svc)) || !Ptr(svc)) continue;
        float v[2]{};
        if (local_memory::Read(svc + 0x70, v, sizeof(v)) && ok(v[0], v[1])) { out[0] = v[0]; out[1] = v[1]; return true; }
    }
    for (const char* n : {"C_CSPlayerPawn::m_aimPunchAngle", "C_CSPlayerPawnBase::m_aimPunchAngle"}) {
        const auto off = o.OptionalField(n);
        if (!off) continue;
        float v[3]{};
        if (local_memory::Read(local + off, v, sizeof(v)) && ok(v[0], v[1])) { out[0] = v[0]; out[1] = v[1]; return true; }
    }
    return false;
}

inline void NoSpreadWrite(const runtime_offsets::Snapshot& o, uintptr_t local) {
    const Fields f(o);
    const int handle = ActiveWeaponEntity(f, local);
    if (handle <= 0) return;
    const uintptr_t list = EntityList(o);
    if (!list) return;
    const uintptr_t weapon = EntityFromIndex(list, handle);
    if (!weapon) return;
    const float zero = 0.f;
    for (const char* n : {"C_CSWeaponBase::m_fAccuracyPenalty",
                          "C_CSWeaponBaseGun::m_fAccuracyPenalty",
                          "C_BasePlayerWeapon::m_fAccuracyPenalty",
                          "C_CSWeaponBase::m_flSpread",
                          "C_CSWeaponBaseGun::m_flSpread"}) {
        const auto off = o.OptionalField(n);
        if (off) local_memory::Write(weapon + off, &zero, sizeof(zero));
    }
}

inline bool AaActiveNow() {
    if (!(settings.antiAim || settings.aaAlwaysOn)) return false;
    if (!g_fakeValid.load(std::memory_order_relaxed)) return false;
    if (g_aimActive.load(std::memory_order_relaxed)) return false;
    if (g_holding.load(std::memory_order_relaxed)) return false;
    if (g_pendingShot.pawn && (GetTickCount64() - g_pendingShot.firedAt) < 250) return false;
    return true;
}

inline void BeforeCommand() {
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    const auto va = o->globals.find("dwViewAngles");
    if (va == o->globals.end() || !va->second) return;
    float a[3]{};
    if (!local_memory::Read(o->client + va->second, a, sizeof(a))) return;
    if (!(a[0] > -91.f && a[0] < 91.f && a[1] > -361.f && a[1] < 361.f)) return;
    g_savedPitch = a[0];
    g_savedYaw = a[1];
    g_savedValid = true;
    if (settings.noSpread) {
        const uintptr_t local = LocalPawn(*o);
        if (local) NoSpreadWrite(*o, local);
    }
}

inline void ApplyPreCommandAngles() {
    if (!AaActiveNow() || !g_savedValid) return;
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    const auto va = o->globals.find("dwViewAngles");
    if (va == o->globals.end() || !va->second) return;
    const float fake[3] = {g_fakePitch.load(std::memory_order_relaxed),
                           g_fakeYaw.load(std::memory_order_relaxed), 0.f};
    local_memory::Write(o->client + va->second, fake, sizeof(fake));
}

inline void RestoreLocalView() {
    if (!g_savedValid || !(settings.antiAim || settings.aaAlwaysOn)) return;
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    const auto va = o->globals.find("dwViewAngles");
    if (va == o->globals.end() || !va->second) return;
    const float real[3] = {g_savedPitch, g_savedYaw, 0.f};
    local_memory::Write(o->client + va->second, real, sizeof(real));
}

inline void ApplyVisualFrame() {
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    const Fields f(*o);
    const uintptr_t local = LocalPawn(*o);
    if (!local) return;

    if (settings.noRecoil) {
        // Zero punch on the pawn. Visual only: the usercmd view angles are
        // untouched, so bullet direction is unchanged. No subtraction loop.
        for (const char* n : {"C_CSPlayerPawn::m_aimPunchAngle", "C_CSPlayerPawnBase::m_aimPunchAngle"}) {
            const auto off = o->OptionalField(n);
            if (!off) continue;
            const float z[3]{0.f, 0.f, 0.f};
            local_memory::Write(local + off, z, sizeof(z));
        }
        for (const char* n : {"C_CSPlayerPawn::m_pAimPunchServices", "C_CSPlayerPawnBase::m_pAimPunchServices"}) {
            const auto off = o->OptionalField(n);
            uintptr_t svc = 0;
            if (!off || !local_memory::Read(local + off, &svc, sizeof(svc)) || !Ptr(svc)) continue;
            const float z[2]{0.f, 0.f};
            local_memory::Write(svc + 0x70, z, sizeof(z));
        }
        for (const char* n : {"C_CSPlayerPawn::m_aimPunchCache", "C_CSPlayerPawnBase::m_aimPunchCache"}) {
            const auto off = o->OptionalField(n);
            if (!off) continue;
            uintptr_t data = 0; int count = 0;
            if (!local_memory::Read(local + off, &data, sizeof(data))) continue;
            if (!local_memory::Read(local + off + 8, &count, sizeof(count))) continue;
            if (!Ptr(data) || count <= 0 || count > 64) continue;
            std::vector<char> zeros(std::size_t(count) * sizeof(float) * 3, 0);
            local_memory::Write(data, zeros.data(), zeros.size());
        }
    }

    if (settings.antiAim || settings.aaAlwaysOn) {
        // Compute the fake here so it exists whenever AA is enabled, even if
        // Tick returned early. This is what makes AA work while idle.
        Vec3 eye{};
        if (EyeOf(f, local, eye)) ComputeAntiAim(*o, eye);
    }

    const bool aa = (settings.antiAim || settings.aaAlwaysOn) && g_fakeValid.load(std::memory_order_relaxed);
    if (aa && f.eyeAngles) {
        // Model/network eye angle. Yaw drives the fake; pitch is clamped so the
        // upper body does not fold into itself (the "half missing" model).
        float pitch = g_fakePitch.load(std::memory_order_relaxed);
        if (pitch > 60.f) pitch = 60.f;
        if (pitch < -60.f) pitch = -60.f;
        const float fake[3] = {pitch, g_fakeYaw.load(std::memory_order_relaxed), 0.f};
        local_memory::Write(local + f.eyeAngles, fake, sizeof(fake));
    }
}

inline uintptr_t CmdAnglesPointer(uintptr_t command, float pitch, float yaw) {
    const auto point = [&](uintptr_t p) {
        float v[2]{};
        if (!local_memory::Read(p, v, sizeof(v))) return false;
        return std::isfinite(v[0]) && std::isfinite(v[1]) &&
               std::fabs(v[0] - pitch) < 1.f && std::fabs(Wrap180(v[1] - yaw)) < 1.f;
    };
    for (uintptr_t off = 0; off + sizeof(uintptr_t) <= 0x200; off += 8) {
        uintptr_t p = 0;
        if (!local_memory::Read(command + off, &p, sizeof(p)) || !Ptr(p)) continue;
        if (point(p)) return p;
    }
    return 0;
}

inline uintptr_t CmdInlineAnglesOffset(uintptr_t command, float pitch, float yaw) {
    static uintptr_t cached = 0;
    const auto match = [&](uintptr_t off) {
        float v[2]{};
        if (!local_memory::Read(command + off, v, sizeof(v))) return false;
        if (!std::isfinite(v[0]) || !std::isfinite(v[1])) return false;
        return std::fabs(v[0] - pitch) < 1.f && std::fabs(Wrap180(v[1] - yaw)) < 1.f;
    };
    if (cached && match(cached)) return cached;
    for (uintptr_t off = 0x40; off + 8 <= 0x1000; off += 4) {
        if (match(off)) { cached = off; return cached; }
    }
    cached = 0;
    return 0;
}

inline void ApplyCommandAngles(uintptr_t command) {
    try {
        if (!AaActiveNow() || !g_savedValid) return;
        const float fake[3] = {g_fakePitch.load(std::memory_order_relaxed),
                               g_fakeYaw.load(std::memory_order_relaxed), 0.f};
        const uintptr_t ptr = CmdAnglesPointer(command, g_savedPitch, g_savedYaw);
        if (ptr) { local_memory::Write(ptr, fake, sizeof(float) * 2); return; }
        const uintptr_t off = CmdInlineAnglesOffset(command, g_savedPitch, g_savedYaw);
        if (off) local_memory::Write(command + off, fake, sizeof(float) * 2);
    } catch (...) {}
}

'@
$canon = $canon.Replace("`r`n", "`n").Replace("`n", $nl)
$anchor = 'inline bool NeedsFrameHook() {'
$ai = $t.IndexOf($anchor)
if ($ai -lt 0) { throw 'NeedsFrameHook anchor missing in RageBot.hpp' }
$t = $t.Substring(0, $ai) + $canon + $t.Substring($ai)

$t = [regex]::Replace($t, '(?m)^[ \t]*return\s+settings\.antiAim\s*\|\|\s*settings\.noRecoil\s*;',
    '    return settings.antiAim || settings.aaAlwaysOn || settings.noRecoil || settings.noSpread;')

$ob = ([regex]::Matches($canon, '\{')).Count
$cb = ([regex]::Matches($canon, '\}')).Count
if ($ob -ne $cb) { throw "canonical block unbalanced: $ob { vs $cb }" }
Write-Host ("canonical braces {0}/{1}" -f $ob, $cb) -ForegroundColor Cyan

if ($DryRun) { Write-Host 'Dry run - nothing written.' -ForegroundColor Cyan; return }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($pair in @(@($setPath, $sOrig, $s), @($menuPath, $mOrig, $m))) {
    if ($pair[2] -cne $pair[1]) {
        Copy-Item -LiteralPath $pair[0] -Destination ("{0}.{1}.bak" -f $pair[0], $stamp) -Force
        [IO.File]::WriteAllText($pair[0], $pair[2], (New-Object System.Text.UTF8Encoding($false)))
        Write-Host ("Patched {0}" -f $pair[0]) -ForegroundColor Green
    }
}
Copy-Item -LiteralPath $ragePath -Destination ("{0}.{1}.bak" -f $ragePath, $stamp) -Force
[IO.File]::WriteAllText($ragePath, $t, (New-Object System.Text.UTF8Encoding($false)))
Write-Host ("Patched {0}" -f $ragePath) -ForegroundColor Green

Write-Host "`nVerify:" -ForegroundColor Cyan
$v = [IO.File]::ReadAllText($ragePath)
$ok = $true
foreach ($n in 'ReadPunch','NoSpreadWrite','AaActiveNow','BeforeCommand','ApplyPreCommandAngles','RestoreLocalView','ApplyVisualFrame','CmdAnglesPointer','CmdInlineAnglesOffset','ApplyCommandAngles') {
    $c = ([regex]::Matches($v, ('inline\s+\w+\s+' + $n + '\s*\('))).Count
    if ($c -eq 1) { Write-Host ("  OK {0}" -f $n) -ForegroundColor Green }
    else { Write-Host ("  [!!] {0}: {1}" -f $n, $c) -ForegroundColor Red; $ok = $false }
}
if ([IO.File]::ReadAllText($setPath) -notmatch 'noSpread') { Write-Host '  [!!] noSpread setting missing' -ForegroundColor Red; $ok = $false }
if ($ok) { Write-Host "`nOK. Rebuild." -ForegroundColor Green } else { exit 1 }
