<#
.SYNOPSIS  Clean rebuild of the rage AA / recoil / spread region.
.DESCRIPTION
  * Loops until every old AA helper is gone (handles N duplicate copies).
  * Strips prior rage::CommandScope wrappers from BunnyHop.cpp and re-wraps each
    original(...) once, with unique scope names.
  * Emits ONE canonical block in dependency order: AutoscopeTick is defined
    before ApplyVisualFrame so the call resolves.
  * ApplyVisualFrame computes the fake every frame (no Tick dependency), zeroes
    punch visually, writes YAW only to m_angEyeAngles.
  * NeedsFrameHook covers AA / recoil / spread / autoscope.
.PARAMETER Root    Repo root (defaults to cwd).
.PARAMETER DryRun  Report only.
#>
[CmdletBinding()]
param([string]$Root = (Get-Location).Path, [switch]$DryRun)
$ErrorActionPreference = 'Stop'

function RF([string]$rel) {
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

$ragePath = RF 'src\rage\RageBot.hpp'
$movePath = RF 'src\movement\BunnyHop.cpp'

# ==================== 1) strip every old AA definition ====================
$t = [IO.File]::ReadAllText($ragePath)
$nl = if ($t.Contains("`r`n")) { "`r`n" } else { "`n" }

$names = @(
    'ReadPunch','WriteZeroPunch','ResolveSpreadField','NoSpreadWrite','AaActiveNow',
    'BeforeCommand','ApplyPreCommandAngles','RestoreLocalView','AutoscopeTick',
    'ApplyVisualFrame','CmdAnglesPointer','CmdInlineAnglesOffset','CmdViewAnglesOffset',
    'ApplyCommandAngles','NeedsFrameHook'
)
$sigList = @()
foreach ($n in $names) {
    $sigList += ('inline\s+(?:bool|void|uintptr_t|float|int)\s+' + $n + '\s*\(')
}
$sigList += 'struct\s+CommandScope\b'

$totalRemoved = 0
foreach ($sig in $sigList) {
    $guard = 0
    while ($guard -lt 12) {
        $sp = Get-Spans $t $sig
        if ($sp.Count -eq 0) { break }
        foreach ($s in ($sp | Sort-Object Start -Descending)) {
            $t = $t.Substring(0, $s.Start) + $t.Substring($s.End)
            $totalRemoved++
        }
        $guard++
    }
}
Write-Host ("Removed {0} old definition(s)." -f $totalRemoved) -ForegroundColor Cyan

# strip state declarations (re-added once below)
foreach ($rx in @(
    '(?m)^[ \t]*inline\s+float\s+g_savedPitch[^\r\n]*\r?\n',
    '(?m)^[ \t]*inline\s+bool\s+g_savedValid[^\r\n]*\r?\n',
    '(?m)^[ \t]*inline\s+float\s+g_recPunch[^\r\n]*\r?\n',
    '(?m)^[ \t]*inline\s+bool\s+g_recInit[^\r\n]*\r?\n',
    '(?m)^[ \t]*if\s*\(settings\.autoscope\)\s*AutoscopeTick\(\);[^\r\n]*\r?\n'
)) { $t = [regex]::Replace($t, $rx, '') }

# dedupe g_aimActive declaration
$lines = [System.Collections.Generic.List[string]](($t -split "\r?\n"))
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
$t = $lines -join $nl

# ==================== 2) canonical block ====================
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
    for (const char* n : {"C_CSWeaponBase::m_fAccuracyPenalty", "C_CSWeaponBaseGun::m_fAccuracyPenalty",
                          "C_BasePlayerWeapon::m_fAccuracyPenalty", "C_CSWeaponBase::m_flSpread",
                          "C_CSWeaponBaseGun::m_flSpread", "C_CSWeaponBase::m_fSpread"}) {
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

// Defined BEFORE ApplyVisualFrame so the call inside it resolves.
inline void AutoscopeTick() {
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    if (!settings.autoscope) {
        if (g_scopeHeld) { SendMouse(MOUSEEVENTF_RIGHTUP); g_scopeHeld = false; }
        return;
    }
    if (!g_inputAllowed.load(std::memory_order_relaxed) || !GameFocused()) return;
    const Fields f(*o);
    const uintptr_t local = LocalPawn(*o);
    if (!local) return;
    const int weapon = WeaponIndex(*o, f, local);
    if (!ScopedWeapon(weapon)) {
        if (g_scopeHeld) { SendMouse(MOUSEEVENTF_RIGHTUP); g_scopeHeld = false; }
        return;
    }
    if (!g_scopeHeld) {
        SendMouse(MOUSEEVENTF_RIGHTDOWN);
        g_scopeHeld = true;
    }
}

inline void ApplyVisualFrame() {
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    const Fields f(*o);
    const uintptr_t local = LocalPawn(*o);
    if (!local) return;

    // Build the fake here every frame. Tick can early-return before
    // ComputeAntiAim, which left aaValid=0 and made AA look dead.
    if (settings.antiAim || settings.aaAlwaysOn) {
        float cp = 0.f, cy = 0.f;
        bool have = ReadViewAngles(*o, cp, cy);
        if (!have && g_haveReal) { cp = g_realPitch; cy = g_realYaw; have = true; }
        if (have) {
            Vec3 eye{};
            if (!EyeOf(f, local, eye)) eye = Vec3{0.f, 0.f, 0.f};
            float fp = cp;
            switch (settings.pitchMode) {
            case PitchDown: fp = settings.pitchValue; break;
            case PitchUp: fp = -settings.pitchValue; break;
            case PitchZero: fp = 0.f; break;
            case PitchFake: fp = 89.f; break;
            default: break;
            }
            g_fakePitch.store(fp, std::memory_order_relaxed);
            g_fakeYaw.store(AntiAimYaw(cy, eye), std::memory_order_relaxed);
            g_fakeValid.store(true, std::memory_order_relaxed);
        }
    }

    // Visual no recoil: zero the punch on the pawn. The usercmd view angles are
    // untouched, so bullet direction is unchanged.
    if (settings.noRecoil) {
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
    }

    // YAW ONLY on the model. A large eye-angle pitch folds and culls the head
    // mesh, which was the "half missing" body. The command still carries the
    // full fake pitch for other players.
    const bool aa = (settings.antiAim || settings.aaAlwaysOn) && g_fakeValid.load(std::memory_order_relaxed);
    if (aa && f.eyeAngles) {
        const float fake[3] = {0.f, g_fakeYaw.load(std::memory_order_relaxed), 0.f};
        local_memory::Write(local + f.eyeAngles, fake, sizeof(fake));
    }

    if (settings.autoscope) AutoscopeTick();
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

// RAII: saves angles + applies the pre-fake, then writes the command and
// restores the camera. Wrapping original() makes this work on any detour.
struct CommandScope {
    uintptr_t command;
    explicit CommandScope(uintptr_t c) : command(c) {
        BeforeCommand();
        ApplyPreCommandAngles();
    }
    ~CommandScope() {
        ApplyCommandAngles(command);
        RestoreLocalView();
    }
    CommandScope(const CommandScope&) = delete;
    CommandScope& operator=(const CommandScope&) = delete;
};

inline bool NeedsFrameHook() {
    return settings.antiAim || settings.aaAlwaysOn || settings.noRecoil || settings.noSpread || settings.autoscope;
}

'@
$canon = $canon.Replace("`r`n", "`n").Replace("`n", $nl)

# insert before shot bookkeeping (stable, defined once)
$anchor = 'inline void TrackShotResult('
$ai = $t.IndexOf($anchor)
if ($ai -lt 0) {
    $anchor = 'inline void SetEnabled('
    $ai = $t.IndexOf($anchor)
}
if ($ai -lt 0) { throw 'No stable insertion anchor found in RageBot.hpp' }
$t = $t.Substring(0, $ai) + $canon + $t.Substring($ai)

$ob = ([regex]::Matches($canon, '\{')).Count
$cb = ([regex]::Matches($canon, '\}')).Count
if ($ob -ne $cb) { throw "Canonical block unbalanced: $ob { vs $cb }" }

# ==================== 3) BunnyHop: unwrap, then re-wrap once ====================
$b = [IO.File]::ReadAllText($movePath)
$nlB = if ($b.Contains("`r`n")) { "`r`n" } else { "`n" }

if ($b -notmatch 'RageBot\.hpp') {
    $b = '#include "src/rage/RageBot.hpp"' + $nlB + $b
    Write-Host 'Added RageBot.hpp include to BunnyHop.cpp' -ForegroundColor Yellow
}

# remove prior wrappers
$unwrap = [regex]::new('\{\s*rage::CommandScope\s+__rageScope\w*\s*\([^)]*\)\s*;\s*original\s*\([^;]*\)\s*;\s*\}')
while ($unwrap.IsMatch($b)) { $b = $unwrap.Replace($b, { param($m) ($m.Value -replace '^\{\s*rage::CommandScope\s+__rageScope\w*\s*\([^)]*\)\s*;\s*', '') -replace '\s*\}$', '' }, 1) }

# remove explicit wiring left by earlier scripts
foreach ($rx in @(
    '(?m)^[ \t]*rage::BeforeCommand\(\);[ \t]*\r?\n',
    '(?m)^[ \t]*rage::ApplyPreCommandAngles\(\);[ \t]*\r?\n',
    '(?m)^[ \t]*rage::ApplyCommandAngles\([^)]*\);[ \t]*\r?\n',
    '(?m)^[ \t]*rage::RestoreLocalView\(\);[ \t]*\r?\n'
)) { $b = [regex]::Replace($b, $rx, '') }

# wrap each original(...) once
$calls = [regex]::Matches($b, 'original\s*\(([^;]*)\)\s*;')
$n = 0
foreach ($c in ($calls | Sort-Object Index -Descending)) {
    $n++
    $args = $c.Groups[1].Value
    $parts = $args -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' }
    if ($parts.Count -eq 0) { continue }
    $cmdArg = $parts[$parts.Count - 1]
    $name = '__rageScope' + $n
    $repl = '{ rage::CommandScope ' + $name + '(' + $cmdArg + '); original(' + $args + '); }'
    $b = $b.Substring(0, $c.Index) + $repl + $b.Substring($c.Index + $c.Length)
}
Write-Host ("Wrapped {0} original(...) call(s)." -f $n) -ForegroundColor Cyan
if ($n -eq 0) { throw 'No original(...) calls found in BunnyHop.cpp - restore a .bak first' }

if ($DryRun) {
    Write-Host ("Dry run OK. canonical braces {0}/{1}, wraps {2}." -f $ob, $cb, $n) -ForegroundColor Cyan
    return
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
Copy-Item -LiteralPath $ragePath -Destination ("{0}.{1}.bak" -f $ragePath, $stamp) -Force
[IO.File]::WriteAllText($ragePath, $t, (New-Object System.Text.UTF8Encoding($false)))
Copy-Item -LiteralPath $movePath -Destination ("{0}.{1}.bak" -f $movePath, $stamp) -Force
[IO.File]::WriteAllText($movePath, $b, (New-Object System.Text.UTF8Encoding($false)))
Write-Host 'Patched RageBot.hpp and BunnyHop.cpp' -ForegroundColor Green

# ==================== 4) verify counts ====================
Write-Host "`nVerify (each must be exactly 1):" -ForegroundColor Cyan
$ok = $true
$v = [IO.File]::ReadAllText($ragePath)
foreach ($nm in $names) {
    if ($nm -eq 'NeedsFrameHook') { continue }
    $c = ([regex]::Matches($v, ('inline\s+(?:bool|void|uintptr_t|float|int)\s+' + $nm + '\s*\('))).Count
    if ($c -eq 1) { Write-Host ("  OK {0}" -f $nm) -ForegroundColor Green }
    else { Write-Host ("  [!!] {0}: {1}" -f $nm, $c) -ForegroundColor Red; $ok = $false }
}
$cs = ([regex]::Matches($v, 'struct\s+CommandScope\b')).Count
if ($cs -eq 1) { Write-Host '  OK CommandScope' -ForegroundColor Green }
else { Write-Host ("  [!!] CommandScope: {0}" -f $cs) -ForegroundColor Red; $ok = $false }
$nf = ([regex]::Matches($v, 'inline\s+bool\s+NeedsFrameHook\s*\(')).Count
if ($nf -eq 1) { Write-Host '  OK NeedsFrameHook' -ForegroundColor Green }
else { Write-Host ("  [!!] NeedsFrameHook: {0}" -f $nf) -ForegroundColor Red; $ok = $false }

$vb = [IO.File]::ReadAllText($movePath)
$scopes = ([regex]::Matches($vb, 'rage::CommandScope')).Count
$origs  = ([regex]::Matches($vb, 'original\s*\(')).Count
Write-Host ("`nBunnyHop: original(={0} CommandScope={1}" -f $origs, $scopes) -ForegroundColor Cyan
if ($scopes -ne $origs) { Write-Host '  [!!] wrap count does not match original( count' -ForegroundColor Red; $ok = $false }
if ($ok) { Write-Host "`nOK. Clear x64 and rebuild." -ForegroundColor Green } else { exit 1 }
