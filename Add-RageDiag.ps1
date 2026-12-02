#Requires -Version 5.1
[CmdletBinding()]
param([string]$Root = '', [switch]$Fix)

$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($Root)) {
    if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) { $Root = $PSScriptRoot }
    elseif (-not [string]::IsNullOrWhiteSpace($MyInvocation.MyCommand.Path)) {
        $Root = Split-Path -Path $MyInvocation.MyCommand.Path -Parent
    } else { $Root = (Get-Location).Path }
}
$Root = (Resolve-Path -Path $Root).Path.TrimEnd('\', '/')
$rel  = 'src/rage/RageBot.hpp'
$path = Join-Path -Path $Root -ChildPath $rel
if (-not (Test-Path -LiteralPath $path)) { throw "missing $rel" }

$raw    = [System.Text.Encoding]::UTF8.GetString([System.IO.File]::ReadAllBytes($path))
$isCrlf = $raw.Contains("`r`n")
$text   = $raw.Replace("`r`n", "`n")
$orig   = $text
$lines  = $text -split "`n"

Write-Host ("{0}: {1} lines, {2}" -f $rel, $lines.Count, $(if ($isCrlf) { 'CRLF' } else { 'LF' }))
Write-Host ("  version: stride={0}  diagnose={1}" -f `
    $(if ($text.Contains('ResolveStride')) { 'yes' } else { 'NO' }), `
    $(if ($text.Contains('rage diagnostic')) { 'yes' } else { 'NO' }))

$log = New-Object System.Collections.Generic.List[string]

function Apply-Rx {
    param([string]$Name, [string]$Pattern, [string]$Replacement, [switch]$SkipIf)
    if ($SkipIf -and $script:text -match $SkipIf) { $script:log.Add("SKIP  $Name (already applied)"); return }
    $rx = [regex]::new($Pattern, [System.Text.RegularExpressions.RegexOptions]::Multiline)
    $n = $rx.Matches($script:text).Count
    if ($n -eq 0) { $script:log.Add("MISS  $Name (anchor not found)"); return }
    if ($n -gt 1) { $script:log.Add("MISS  $Name ($n matches)"); return }
    $lit = $Replacement
    $ev  = [System.Text.RegularExpressions.MatchEvaluator]{ param($m) $lit }.GetNewClosure()
    $script:text = $rx.Replace($script:text, $ev, 1)
    $script:log.Add("OK    $Name")
}

function Apply-RxFunc {
    param([string]$Name, [string]$Pattern, [scriptblock]$Builder, [switch]$SkipIf)
    if ($SkipIf -and $script:text -match $SkipIf) { $script:log.Add("SKIP  $Name (already applied)"); return }
    $rx = [regex]::new($Pattern, [System.Text.RegularExpressions.RegexOptions]::Multiline)
    $n = $rx.Matches($script:text).Count
    if ($n -eq 0) { $script:log.Add("MISS  $Name (anchor not found)"); return }
    if ($n -gt 1) { $script:log.Add("MISS  $Name ($n matches)"); return }
    $ev = [System.Text.RegularExpressions.MatchEvaluator]$Builder.GetNewClosure()
    $script:text = $rx.Replace($script:text, $ev, 1)
    $script:log.Add("OK    $Name")
}

# ---------------------------------------------------------------- includes
Apply-Rx 'includes' `
    '(?m)^#include <vector>$' `
    "#include <vector>`n#include <cstdio>`n#include <fstream>`n#include <string>" `
    -SkipIf '<fstream>'

# ---------------------------------------------------------------- g_stride
Apply-Rx 'g_stride global' `
    '(?m)^(inline std::atomic<bool>\s+g_occlusionReady\{true\};)$' `
    @'
inline std::atomic<bool>  g_occlusionReady{true};
inline std::atomic<std::uintptr_t> g_stride{0};

constexpr const char* kDiagPath =
    "C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\rage-diag.txt";
'@ -SkipIf 'g_stride'

# ------------------------------------------------- EntityFromIndex: stride
Apply-RxFunc 'EntityFromIndex stride' `
    '(?m)^(?<ind>[ \t]*)constexpr uintptr_t chunks = 0x10, chunkShift = 9, chunkMask = 0x1FF, stride = 0x70;$' `
    {
        param($m)
        $i = $m.Groups['ind'].Value
        $i + "constexpr uintptr_t chunks = 0x10, chunkShift = 9, chunkMask = 0x1FF;" + "`n" +
        $i + "// 0x70 was wrong on current builds; the entry size is detected at" + "`n" +
        $i + "// runtime by scoring candidates against real health/team values." + "`n" +
        $i + "const uintptr_t stride = g_stride.load(std::memory_order_relaxed);" + "`n" +
        $i + "if (!stride) return 0;"
    } -SkipIf 'g_stride\.load\(std::memory_order_relaxed\);'

# ------------------------------------- ScoreStride / ResolveStride helpers
Apply-RxFunc 'stride helpers' `
    '(?m)^inline uintptr_t EntityList\(const runtime_offsets::Snapshot& o\) \{' `
    {
        param($m)
        @'
// Score a candidate chunk-entry size by how many indices yield a live player.
inline int ScoreStride(uintptr_t list, uintptr_t stride, uintptr_t health, uintptr_t team) {
    if (!list || !stride || !health || !team) return 0;
    int score = 0;
    for (int index = 1; index <= 64; ++index) {
        uintptr_t chunk = 0;
        if (!local_memory::Read(list + 0x10 + sizeof(uintptr_t) * std::size_t(index >> 9),
                                &chunk, sizeof(chunk)) || !chunk) continue;
        uintptr_t pawn = 0;
        if (!local_memory::Read(chunk + stride * (index & 0x1FF), &pawn, sizeof(pawn))) continue;
        if (pawn < 0x10000 || pawn > 0x7FFFFFFFFFFFULL) continue;
        int hp = 0;
        if (!local_memory::Read(pawn + health, &hp, sizeof(hp)) || hp <= 0 || hp > 100) continue;
        std::uint8_t tm = 0;
        if (!local_memory::Read(pawn + team, &tm, sizeof(tm))) continue;
        if (tm < 2 || tm > 3) continue;
        ++score;
    }
    return score;
}

inline uintptr_t ResolveStride(uintptr_t list, uintptr_t health, uintptr_t team) {
    const uintptr_t cached = g_stride.load(std::memory_order_relaxed);
    if (cached) return cached;
    static const uintptr_t candidates[] = {0x78, 0x70, 0x80};
    uintptr_t best = 0;
    int bestScore = 0;
    for (uintptr_t stride : candidates) {
        const int score = ScoreStride(list, stride, health, team);
        if (score > bestScore) { bestScore = score; best = stride; }
    }
    if (best) g_stride.store(best, std::memory_order_relaxed);
    return best;
}

'@ + $m.Value
    } -SkipIf 'ResolveStride'

# ------------------------------- Collect: trigger stride detection once
Apply-Rx 'Collect stride call' `
    '(?m)^(?<ind>[ \t]*)if \(!health \|\| !team\) return;$' `
    '    if (!health || !team) return;
    ResolveStride(entityList, health, team);' `
    -SkipIf 'ResolveStride\(entityList'

# ------------------------------------------------------------ Diagnose()
Apply-Rx 'Diagnose()' `
    '(?m)^\} // namespace rage$' `
    @'
// ---------------------------------------------------------------------------
// diagnostic dump: one call writes every stage so a failure names itself.
// No __try here - this frame owns std::string/std::ofstream and MSVC raises
// C2712 for mixed unwinding.
// ---------------------------------------------------------------------------
inline void Diagnose() {
    std::string out;
    char line[320];
    const auto o = runtime_offsets::Current();
    out += "=== rage diagnostic ===\n";
    if (!o || !o->client) {
        out += "no schema snapshot\n";
        std::ofstream f(kDiagPath, std::ios::trunc); f << out; return;
    }

    const uintptr_t client = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    std::snprintf(line, sizeof(line), "schema=0x%llX module=0x%llX match=%llu\n",
        (unsigned long long)o->client, (unsigned long long)client,
        (unsigned long long)(o->client == client));
    out += line;

    const uintptr_t fScene  = o->OptionalField("C_BaseEntity::m_pGameSceneNode");
    const uintptr_t fOrigin = o->OptionalField("CGameSceneNode::m_vecAbsOrigin");
    const uintptr_t fView   = o->OptionalField("C_BaseModelEntity::m_vecViewOffset");
    const uintptr_t fHp     = o->OptionalField("C_BaseEntity::m_iHealth");
    const uintptr_t fTeam   = o->OptionalField("C_BaseEntity::m_iTeamNum");
    std::snprintf(line, sizeof(line), "fields: scene=%llu origin=%llu view=%llu hp=%llu team=%llu\n",
        (unsigned long long)fScene, (unsigned long long)fOrigin, (unsigned long long)fView,
        (unsigned long long)fHp, (unsigned long long)fTeam);
    out += line;

    const auto lp = o->globals.find("dwLocalPlayerPawn");
    const auto le = o->globals.find("dwEntityList");
    const auto va = o->globals.find("dwViewAngles");
    const auto fa = o->globals.find("dwForceAttack");
    std::snprintf(line, sizeof(line),
        "globals: localpawn=%llu entitylist=%llu viewangles=%llu forceattack=%llu\n",
        (unsigned long long)(lp != o->globals.end() ? lp->second : 0),
        (unsigned long long)(le != o->globals.end() ? le->second : 0),
        (unsigned long long)(va != o->globals.end() ? va->second : 0),
        (unsigned long long)(fa != o->globals.end() ? fa->second : 0));
    out += line;

    const uintptr_t local = LocalPawn(*o);
    std::snprintf(line, sizeof(line), "local pawn=0x%llX\n", (unsigned long long)local);
    out += line;

    Vec3 eye{};
    const bool haveEye = local && EyePosition(*o, local, eye);
    std::snprintf(line, sizeof(line), "eye ok=%llu (%.1f, %.1f, %.1f)\n",
        (unsigned long long)haveEye, (double)eye.x, (double)eye.y, (double)eye.z);
    out += line;

    const uintptr_t list = EntityList(*o);
    std::snprintf(line, sizeof(line), "entity list=0x%llX\n", (unsigned long long)list);
    out += line;

    if (list) {
        static const uintptr_t candidates[] = {0x78, 0x70, 0x80};
        for (uintptr_t stride : candidates) {
            std::snprintf(line, sizeof(line), "stride 0x%llX -> %d valid pawns\n",
                (unsigned long long)stride, ScoreStride(list, stride, fHp, fTeam));
            out += line;
        }
        const uintptr_t chosen = ResolveStride(list, fHp, fTeam);
        std::snprintf(line, sizeof(line), "chosen stride=0x%llX\n", (unsigned long long)chosen);
        out += line;
        if (chosen) {
            for (int index = 1; index <= 32; ++index) {
                const uintptr_t pawn = EntityFromIndex(list, index);
                int hp = 0; std::uint8_t tm = 0;
                if (pawn) {
                    if (fHp) local_memory::Read(pawn + fHp, &hp, sizeof(hp));
                    if (fTeam) local_memory::Read(pawn + fTeam, &tm, sizeof(tm));
                }
                uintptr_t bones = 0; int count = 0;
                const bool haveBones = pawn && ReadArray(*o, pawn, bones, count);
                double hx = 0, hy = 0, hz = 0;
                if (haveBones) {
                    Vec3 h{};
                    if (BonePos(bones, count, BoneHead, h)) { hx = h.x; hy = h.y; hz = h.z; }
                }
                std::snprintf(line, sizeof(line),
                    "idx %2d pawn=0x%llX hp=%3d team=%d bones=%d head=(%.1f,%.1f,%.1f)\n",
                    index, (unsigned long long)pawn, hp, (int)tm, (int)haveBones, hx, hy, hz);
                out += line;
            }
        }
    }

    if (local && haveEye) {
        std::uint8_t localTeam = 0;
        if (fTeam) local_memory::Read(local + fTeam, &localTeam, sizeof(localTeam));
        Collect(*o, local, int(localTeam), eye, settings.fov, settings.maxDistance);
        std::snprintf(line, sizeof(line), "collected targets=%llu\n",
            (unsigned long long)g_enemies.size());
        out += line;

        const int weapon = ActiveWeaponIndex(*o, local);
        std::snprintf(line, sizeof(line), "weapon index=%d damage=%.0f\n",
            weapon, (double)WeaponDamage(weapon));
        out += line;

        const float savedHc  = settings.minHitchance;
        const float savedDmg = settings.minDamage;
        const bool  savedOcc = g_occlusionReady.load();
        settings.minHitchance = 0.f;
        settings.minDamage = 0.f;
        g_occlusionReady.store(false);
        Solution best{};
        const bool ok = Solve(eye, WeaponDamage(weapon), best);
        settings.minHitchance = savedHc;
        settings.minDamage = savedDmg;
        g_occlusionReady.store(savedOcc);
        std::snprintf(line, sizeof(line), "solve relaxed ok=%llu\n", (unsigned long long)ok);
        out += line;
        if (ok) {
            std::snprintf(line, sizeof(line), "  aim=(%.1f,%.1f,%.1f) dmg=%.0f hc=%.0f\n",
                (double)best.point.x, (double)best.point.y, (double)best.point.z,
                (double)best.damage, (double)best.hitchance);
            out += line;
        }
    }

    std::ofstream f(kDiagPath, std::ios::trunc);
    f << out;
}

} // namespace rage
'@ -SkipIf 'rage diagnostic'

# ---------------------------------------------------------------- report
$log | ForEach-Object { Write-Host "  $_" }
$miss = @($log | Where-Object { $_ -like 'MISS*' })

if ($text -eq $orig) {
    Write-Host "`nNo textual change." -ForegroundColor Yellow
} elseif ($Fix) {
    $outText = if ($isCrlf) { $text.Replace("`n", "`r`n") } else { $text }
    Copy-Item -LiteralPath $path -Destination ($path + '.diagbak') -Force
    [System.IO.File]::WriteAllText($path, $outText, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host "`nWrote $rel (backup: RageBot.hpp.diagbak)" -ForegroundColor Green
} else {
    Write-Host "`nDry run. Re-run with -Fix." -ForegroundColor Yellow
}

# ---------------------------------------------------------------- verify
$final = if ($Fix) { [System.IO.File]::ReadAllText($path) } else { $text }
Write-Host "`n=== verify ==="
$checks = [ordered]@{
    'g_stride declared'        = $final.Contains('inline std::atomic<std::uintptr_t> g_stride')
    'stride no longer 0x70'    = (-not $final.Contains('stride = 0x70;'))
    'ScoreStride present'      = $final.Contains('inline int ScoreStride')
    'ResolveStride present'    = $final.Contains('inline uintptr_t ResolveStride')
    'Collect calls Resolve'    = $final.Contains('ResolveStride(entityList')
    'Diagnose present'         = $final.Contains('inline void Diagnose()')
    'kDiagPath present'        = $final.Contains('rage-diag.txt')
}
foreach ($k in $checks.Keys) {
    Write-Host ("  {0} {1}" -f $(if ($checks[$k]) { '[x]' } else { '[ ]' }), $k)
}
$bad = @($checks.Keys | Where-Object { -not $checks[$_] })
if ($bad.Count -eq 0) { Write-Host "`nAll checks pass. Rebuild." -ForegroundColor Green }
else { Write-Host ("`nFailed: {0}" -f ($bad -join ', ')) -ForegroundColor Yellow }

if ($miss.Count -gt 0) {
    Write-Host "`nAnchors that missed:" -ForegroundColor Yellow
    $miss | ForEach-Object { Write-Host ("  {0}" -f $_) }
    Write-Host "  Open $rel and add those pieces by hand, or re-run Write-RageBot2.ps1."
}
