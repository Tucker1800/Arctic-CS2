# Arctic-CS2 cleanup + aimbot improvements. Idempotent: safe to re-run.
$ErrorActionPreference = 'Continue'
$doubleRcs = $false   # flip to $true to double recoil compensation
$rebuild   = $false   # flip to $true to rebuild automatically after edits

if (-not (Test-Path .\.git)) { Write-Host 'run this from the repo root (folder containing .git)' -ForegroundColor Red; return }

git add -A 2>&1 | Out-Null
git commit -m 'backup before aimbot improvements' --quiet 2>&1 | Out-Null
if ($LASTEXITCODE -eq 0) { Write-Host 'backup commit created' } else { Write-Host 'no changes to commit; skipping backup' }

# _patch/_backup hold pristine copies from your patch tool - exclude them so
# backups stay untouched and don't pollute the duplicate detection below.
$src = Get-ChildItem -Path . -Recurse -Include *.cpp,*.hpp,*.h -File |
    Where-Object { $_.FullName -notmatch 'third_party|build|extern|deps|_patch|_backup' }
Write-Host "scanning $($src.Count) source files"
$applied = 0

$literalEdits = @(
    @{ name='tremor: drop shared noise var'; old='const float w = r.Bell();'; new='' },
    @{ name='tremor: decorrelate slow';       old='slow  += (w - slow)';      new='slow  += (r.Bell() - slow)' },
    @{ name='tremor: decorrelate fast';       old='fast  += (w - fast)';      new='fast  += (r.Bell() - fast)' },
    @{ name='Gate: jitter field';             old='std::uint64_t target = 0, since = 0;'; new='std::uint64_t target = 0, since = 0, jitterMs = 0;' },
    @{ name='Gate: per-target jitter';        old='if (target != identity || now < since) { target = identity; since = now; }'; new='if (target != identity || now < since) { target = identity; since = now; jitterMs = 40 + (identity * 0x9E3779B97F4A7C15ull >> 33) % 160; }' },
    @{ name='Gate: apply jitter';              old='return now - since >= std::uint64_t(std::clamp(delayMs, 0, 500));'; new='return now - since >= std::uint64_t(std::clamp(delayMs, 0, 500)) + jitterMs;' },
    @{ name='skin seed uses LCG';             old='chosen.seed = (int)(ImGui::GetTime() * 997.0) % 1000;'; new='chosen.seed = int(arcticSeedState % 1000u);' },
    @{ name='remove seed marker comments';     old=' // ARCTIC-SEED // ARCTIC-SEED-RANDOM'; new='' }
)

$angOld = 'return std::acos(std::clamp(f.x*g.x + f.y*g.y + f.z*g.z, -1.f, 1.f)) * kDeg;'
$angNew = 'const float dot = std::clamp(f.x*g.x + f.y*g.y + f.z*g.z, -1.f, 1.f); const Vec3 c{ f.y*g.z - f.z*g.y, f.z*g.x - f.x*g.z, f.x*g.y - f.y*g.x }; return std::atan2(std::sqrt(c.x*c.x + c.y*c.y + c.z*c.z), dot) * kDeg;'

$velNew = (
    '    // Smooth per-tick velocity before feeding Lead; raw per-tick samples spike.',
    '    struct VelFilter {',
    '        Vec3 vel{};',
    '        void Update(Vec3 measured, float dt) {',
    '            const float a = 1.f - std::exp(-12.f * dt);',
    '            vel.x += (measured.x - vel.x) * a;',
    '            vel.y += (measured.y - vel.y) * a;',
    '            vel.z += (measured.z - vel.z) * a;',
    '        }',
    '    };',
    '',
    '    struct Rng {'
) -join "`r`n"

foreach ($f in $src) {
    $t = [IO.File]::ReadAllText($f.FullName)
    $orig = $t
    foreach ($e in $literalEdits) {
        if ($t.Contains($e.old)) { $t = $t.Replace($e.old, $e.new); Write-Host "  [OK] $($e.name) -> $($f.Name)"; $applied++ }
    }
    if ($t.Contains($angOld)) { $t = $t.Replace($angOld, $angNew); Write-Host "  [OK] AngularError atan2 -> $($f.Name)"; $applied++ }
    if ($t.Contains('    struct Rng {') -and -not $t.Contains('struct VelFilter')) {
        $t = $t.Replace('    struct Rng {', $velNew); Write-Host "  [OK] VelFilter inserted -> $($f.Name)"; $applied++
    }
    if ($doubleRcs) {
        $t = $t.Replace('punch.pitch * .01f * vertical', 'punch.pitch * .02f * vertical').Replace('punch.yaw * .01f * horizontal', 'punch.yaw * .02f * horizontal')
    }
    $t = [regex]::Replace($t, '\{?\s*if\s*$$\s*FILE\s*\*[^=]*=\s*(?:std::)?fopen$$[^)]*$$\s*$$\s*\{[^{}]*fclose$$[^)]*$$;?\s*\}\s*\}?', '')
    $t = [regex]::Replace($t, '(?s)const auto wstackProbe.*?};\s*', '')
    $t = [regex]::Replace($t, '(?m)^.*wstackProbe.*$', '')
    $t = [regex]::Replace($t, '(?m)^.*wstackBase.*$', '')
    $t = [regex]::Replace($t, '(?s)#if 0\s*beginCard$$"##soulCard".*?#endif\r?\n?', '')
    $t = [regex]::Replace($t, '(?s)if $$false$$ \{ // ARCTIC-REMOVED-LINEUPS.*\} // ARCTIC-REMOVED-LINEUPS\r?\n?', '')
    if ($t -ne $orig) { [IO.File]::WriteAllText($f.FullName, $t) }
}

foreach ($f in $src) {
    $lines = [IO.File]::ReadAllLines($f.FullName)
    $seen = $false; $dropped = 0
    $out = New-Object System.Collections.Generic.List[string]
    foreach ($l in $lines) {
        if ($l.Trim() -eq '#include "src/menu/Typography.hpp"') {
            if ($seen) { ++$dropped; continue }
            $seen = $true
        }
        $out.Add($l)
    }
    if ($dropped -gt 0) { [IO.File]::WriteAllLines($f.FullName, $out); Write-Host "  [OK] removed $dropped duplicate Typography includes -> $($f.Name)"; $applied++ }
}

Write-Host ''
Write-Host 'AimProfilesIO definitions found in:'
$dupes = @($src | Where-Object { [IO.File]::ReadAllText($_.FullName).Contains('inline nlohmann::json CaptureCategories') })
$dupes | ForEach-Object { Write-Host "  $($_.FullName)" }
if ($dupes.Count -gt 1) { Write-Host '  -> delete the copy whose Capture takes Profile by value; keep the const-ref version' -ForegroundColor Yellow }

Write-Host ''
$hits = $src | Select-String -Pattern 'Documents/Cheating','wstackProbe','ARCTIC-SEED-RANDOM','ARCTIC-REMOVED-LINEUPS','const float w = r.Bell'
if ($hits) { Write-Host 'leftovers:' -ForegroundColor Yellow; $hits | ForEach-Object { Write-Host "  $($_.Filename):$($_.LineNumber): $($_.Line.Trim())" } }
else { Write-Host 'source clean' -ForegroundColor Green }

Remove-Item "$env:USERPROFILE\Documents\Cheating\*.log" -Force -ErrorAction SilentlyContinue
Write-Host 'old debug logs deleted'
Write-Host "total edits applied this run: $applied"

if ($rebuild) { cmake --build build --config Release --clean-first 2>&1 | Select-Object -Last 40 }
else { Write-Host 'rebuild when ready:  cmake --build build --config Release --clean-first' }
