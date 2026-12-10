<#
.SYNOPSIS  Rebuilds AA/no-recoil with verified, pointer-first command writes.
.DESCRIPTION
  * Removes every existing AA helper definition, then emits exactly one each.
  * No recoil: single incremental correction on dwViewAngles (BeforeCommand).
  * AA: fake goes on the input only for the span of original(), then the real
    camera is restored - first person never sees it, third person does.
  * Command write is pointer-first (QAngle* in the command), then a verified
    inline scan. No hard-coded offset, so a wrong layout cannot spin the camera.
  * AA suspends while aiming/firing so shots follow the aim.
.PARAMETER Root    Repo root (defaults to cwd).
.PARAMETER DryRun  Report only.
#>
[CmdletBinding()]
param(
    [string]$Root = (Get-Location).Path,
    [string]$RageFile = 'src\rage\RageBot.hpp',
    [string]$MoveFile = 'src\movement\BunnyHop.cpp',
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'

function Resolve-File([string]$rel) {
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
            if ($c -eq '{') { $d++ }
            elseif ($c -eq '}') { $d--; if ($d -eq 0) { $end = $k + 1; break } }
        }
        if ($end -gt 0) { [void]$out.Add([pscustomobject]@{ Start = $m.Index; End = $end }) }
    }
    return @($out)
}

$ragePath = Resolve-File $RageFile
$movePath = Resolve-File $MoveFile
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'

# ---------- RageBot: strip every existing AA helper ----------
$t = [IO.File]::ReadAllText($ragePath)
$nl = if ($t.Contains("`r`n")) { "`r`n" } else { "`n" }
$sigs = @(
    'inline\s+bool\s+ReadPunch\s*\(',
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
foreach ($s in $sigs) { $spans += Get-Spans $t $s }
Write-Host ("Found {0} AA definition(s) to replace." -f $spans.Count) -ForegroundColor Cyan
foreach ($s in ($spans | Sort-Object Start -Descending)) {
    $t = $t.Substring(0, $s.Start) + $t.Substring($s.End)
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
        if ($seen) { $lines.RemoveAt($i) }
        else { $seen = $true }
    }
}
if (-not $seen) {
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match 'inline\s+std::atomic<bool>\s+g_holding') {
            $lines.Insert($i + 1, 'inline std::atomic<bool> g_aimActive{false};')
            $seen = $true
            break
        }
    }
}
$stores = @()
for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match 'g_aimActive\.store') { $stores += $i }
}
if ($stores.Count -gt 1) {
    for ($j = $stores.Count - 1; $j -ge 1; $j--) { $lines.RemoveAt($stores[$j]) }
}
if ($stores.Count -eq 0) {
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match 'const bool active = settings\.enabled') {
            $lines.Insert($i + 1, '    g_aimActive.store(active, std::memory_order_relaxed);')
            break
        }
    }
}
$t = $lines -join $nl

# ---------- canonical block ----------
$canon = @'
inline float g_savedPitch = 0.f, g_savedYaw = 0.f;
inline bool g_savedValid = false;
inline float g_recPunch[2]{};
inline bool g_recInit = false;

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
        if (local_memory::Read(svc + 0x70, v, sizeof(v)) && ok(v[0], v[1])) {
            out[0] = v[0]; out[1] = v[1]; return true;
        }
    }
    for (const char* n : {"C_CSPlayerPawn::m_aimPunchAngle", "C_CSPlayerPawnBase::m_aimPunchAngle"}) {
        const auto off = o.OptionalField(n);
        if (!off) continue;
        float v[3]{};
        if (local_memory::Read(local + off, v, sizeof(v)) && ok(v[0], v[1])) {
            out[0] = v[0]; out[1] = v[1]; return true;
        }
    }
    for (const char* n : {"C_CSPlayerPawn::m_aimPunchCache", "C_CSPlayerPawnBase::m_aimPunchCache"}) {
        const auto off = o.OptionalField(n);
        if (!off) continue;
        uintptr_t data = 0; int count = 0;
        if (!local_memory::Read(local + off, &data, sizeof(data))) continue;
        if (!local_memory::Read(local + off + 8, &count, sizeof(count))) continue;
        if (!Ptr(data) || count <= 0 || count > 256) continue;
        float v[3]{};
        if (local_memory::Read(data + std::size_t(count - 1) * sizeof(float) * 3, v, sizeof(v)) && ok(v[0], v[1])) {
            out[0] = v[0]; out[1] = v[1]; return true;
        }
    }
    return false;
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
    if (settings.noRecoil) {
        const uintptr_t local = LocalPawn(*o);
        float punch[2]{};
        if (local && ReadPunch(*o, local, punch)) {
            if (!g_recInit) { g_recPunch[0] = punch[0]; g_recPunch[1] = punch[1]; g_recInit = true; }
            const float d0 = punch[0] - g_recPunch[0], d1 = punch[1] - g_recPunch[1];
            g_recPunch[0] = punch[0]; g_recPunch[1] = punch[1];
            if (d0 != 0.f || d1 != 0.f) {
                a[0] = std::clamp(a[0] - d0, -89.f, 89.f);
                a[1] -= d1;
                local_memory::Write(o->client + va->second, a, sizeof(a));
            }
        }
    } else {
        g_recInit = false;
    }
    g_savedPitch = a[0]; g_savedYaw = a[1]; g_savedValid = true;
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
    if (AaActiveNow() && f.eyeAngles) {
        const float fake[3] = {g_fakePitch.load(std::memory_order_relaxed),
                               g_fakeYaw.load(std::memory_order_relaxed), 0.f};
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
        if (ptr) {
            local_memory::Write(ptr, fake, sizeof(float) * 2);
            return;
        }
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

$ob = ([regex]::Matches($canon, '\{')).Count
$cb = ([regex]::Matches($canon, '\}')).Count
if ($ob -ne $cb) { throw "Canonical block unbalanced: $ob { vs $cb }" }

# ---------- BunnyHop: rewire OnCreateMove ----------
$b = [IO.File]::ReadAllText($movePath)
$nlB = if ($b.Contains("`r`n")) { "`r`n" } else { "`n" }
$mv = Get-Spans $b 'void\s+__fastcall\s+OnCreateMove\s*\('
if ($mv.Count -eq 0) {
    Write-Host 'OnCreateMove not matched. Lines found:' -ForegroundColor Red
    Select-String -Path $movePath -Pattern 'OnCreateMove' | Select-Object LineNumber, Line | Format-Table -AutoSize
    throw 'Edit OnCreateMove by hand using the body in the answer.'
}
$s0 = $mv[0]
$body = @'
void __fastcall OnCreateMove(uintptr_t self, unsigned slot, uintptr_t command) {
            if (slot == 0) {
                std::lock_guard<std::mutex> lock(stateMutex);
                const auto action = PreCreateMove(command);
                if (action != Action::None) WriteJump(sampledOffsets, action);
            }
            if (slot == 0) {
                rage::BeforeCommand();
                rage::ApplyPreCommandAngles();
            }
            original(self, slot, command);
            if (slot == 0) {
                rage::ApplyCommandAngles(command);
                rage::RestoreLocalView();
            }
        }
'@
$body = $body.Replace("`r`n", "`n").Replace("`n", $nlB)
$b = $b.Substring(0, $s0.Start) + $body + $b.Substring($s0.End)

if ($DryRun) {
    Write-Host ("Dry run OK. Braces {0}/{1}. OnCreateMove span {2}-{3}." -f $ob, $cb, $s0.Start, $s0.End) -ForegroundColor Cyan
    return
}

Copy-Item -LiteralPath $ragePath -Destination "$ragePath.$stamp.bak" -Force
[IO.File]::WriteAllText($ragePath, $t, (New-Object System.Text.UTF8Encoding($false)))
Copy-Item -LiteralPath $movePath -Destination "$movePath.$stamp.bak" -Force
[IO.File]::WriteAllText($movePath, $b, (New-Object System.Text.UTF8Encoding($false)))
Write-Host 'Patched both files.' -ForegroundColor Green

# ---------- verify ----------
Write-Host "`nVerify:" -ForegroundColor Cyan
$v = [IO.File]::ReadAllText($ragePath)
$ok = $true
foreach ($n in 'ReadPunch','AaActiveNow','BeforeCommand','ApplyPreCommandAngles','RestoreLocalView','ApplyVisualFrame','CmdAnglesPointer','CmdInlineAnglesOffset','ApplyCommandAngles') {
    $c = ([regex]::Matches($v, ('inline\s+\w+\s+' + $n + '\s*\('))).Count
    if ($c -eq 1) { Write-Host ("  OK {0}" -f $n) -ForegroundColor Green }
    else { Write-Host ("  [!!] {0}: {1}" -f $n, $c) -ForegroundColor Red; $ok = $false }
}
$vb = [IO.File]::ReadAllText($movePath)
foreach ($call in 'rage::BeforeCommand','rage::ApplyPreCommandAngles','rage::ApplyCommandAngles','rage::RestoreLocalView') {
    if ($vb -notmatch [regex]::Escape($call)) {
        Write-Host ("  [!!] OnCreateMove missing {0}" -f $call) -ForegroundColor Red
        $ok = $false
    }
}
if ($ok) { Write-Host "`nOK. Rebuild." -ForegroundColor Green } else { exit 1 }
