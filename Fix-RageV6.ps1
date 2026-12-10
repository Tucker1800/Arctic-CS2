<#
.SYNOPSIS  Rage v6: hook-agnostic command scope, yaw-only model fake, idle autoscope.
.DESCRIPTION
  * Adds rage::CommandScope: constructor saves angles and applies the pre-fake,
    destructor writes the command and restores the camera. Wrapping original()
    in a scope makes every rage command feature work no matter which CreateMove
    detour is active.
  * Rewires every original(...) call in BunnyHop.cpp to use the scope.
  * Anti-aim writes only YAW to m_angEyeAngles, so the model no longer folds
    or culls (the "half missing" body).
  * Adds AutoscopeTick run from the frame hook, so auto scope works while idle
    instead of only while the aim key is held.
  * Expands no-spread / no-recoil field candidates.
.PARAMETER Root     Repo root (defaults to cwd).
.PARAMETER DryRun   Report only.
#>
[CmdletBinding()]
param(
    [string]$Root = (Get-Location).Path,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
function RF([string]$rel) {
    $p = $rel
    if (-not [IO.Path]::IsPathRooted($p)) { $p = Join-Path $Root $rel }
    if (-not (Test-Path -LiteralPath $p)) { throw "Not found: $p" }
    return (Resolve-Path -LiteralPath $p).Path
}
$ragePath = RF 'src\rage\RageBot.hpp'
$movePath = RF 'src\movement\BunnyHop.cpp'

# ---------------------------------------------------------------- RageBot
$t = [IO.File]::ReadAllText($ragePath)
$nl = if ($t.Contains("`r`n")) { "`r`n" } else { "`n" }

# remove old autoscope block in Tick (it double-drives the mouse)
$t = [regex]::Replace($t,
    '(?s)\r?\n[ \t]*if \(settings\.autoscope && ScopedWeapon\(weaponDef\)[\s\S]*?g_scopeWait = 0;\r?\n[ \t]*\}',
    '')

# yaw-only model write
$t = [regex]::Replace($t,
    '(?s)(const bool aa = \(settings\.antiAim \|\| settings\.aaAlwaysOn\) && g_fakeValid\.load\(std::memory_order_relaxed\);\s*if \(aa && f\.eyeAngles\) \{)[\s\S]*?\n(\s*\}\s*\n\})',
    @'
$1
        // YAW ONLY. CS2 folds and culls the head mesh from a large eye-angle
        // pitch; that was the "half missing" body. The command still receives
        // the full fake pitch - other players see it, your model stays intact.
        const float fake[3] = {0.f, g_fakeYaw.load(std::memory_order_relaxed), 0.f};
        local_memory::Write(local + f.eyeAngles, fake, sizeof(fake));
$2
'@)

# CommandScope + AutoscopeTick, inserted before NeedsFrameHook
$block = @'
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

// Auto scope runs from the frame hook, so it works while idle. Holding the
// right button latches the scope; it is released by DropInputs on stop.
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

inline uintptr_t ResolveSpreadField(const runtime_offsets::Snapshot& o, uintptr_t weapon) {
    for (const char* n : {"C_CSWeaponBase::m_fAccuracyPenalty", "C_CSWeaponBaseGun::m_fAccuracyPenalty",
                          "C_BasePlayerWeapon::m_fAccuracyPenalty", "C_CSWeaponBase::m_flSpread",
                          "C_CSWeaponBaseGun::m_flSpread", "C_CSWeaponBase::m_fSpread"}) {
        const auto off = o.OptionalField(n);
        if (off) { (void)weapon; return off; }
    }
    return 0;
}

'@
$block = $block.Replace("`r`n", "`n").Replace("`n", $nl)
$anchor = 'inline bool NeedsFrameHook() {'
$ai = $t.IndexOf($anchor)
if ($ai -lt 0) { throw 'NeedsFrameHook anchor missing in RageBot.hpp' }
$t = $t.Substring(0, $ai) + $block + $t.Substring($ai)

# frame hook must also cover autoscope
$t = [regex]::Replace($t,
    '(?m)^[ \t]*return\s+settings\.antiAim\s*\|\|\s*settings\.aaAlwaysOn\s*\|\|\s*settings\.noRecoil\s*\|\|\s*settings\.noSpread\s*;',
    '    return settings.antiAim || settings.aaAlwaysOn || settings.noRecoil || settings.noSpread || settings.autoscope;')

# AutoscopeTick called from ApplyVisualFrame
if ($t -notmatch 'AutoscopeTick\(\);') {
    $t = [regex]::Replace($t,
        '(?s)(inline void ApplyVisualFrame\(\) \{)',
        ('$1' + $nl + '    if (settings.autoscope) AutoscopeTick();' + $nl))
}

# ------------------------------------------------ BunnyHop: scope wrap
$b = [IO.File]::ReadAllText($movePath)
$nlB = if ($b.Contains("`r`n")) { "`r`n" } else { "`n" }
$bOrig = $b

# strip the explicit wiring we added earlier
foreach ($rx in @('(?m)^[ \t]*rage::BeforeCommand\(\);\r?\n',
                  '(?m)^[ \t]*rage::ApplyPreCommandAngles\(\);\r?\n',
                  '(?m)^[ \t]*rage::ApplyCommandAngles\(command\);\r?\n',
                  '(?m)^[ \t]*rage::RestoreLocalView\(\);\r?\n')) {
    $b = [regex]::Replace($b, $rx, '')
}

# find every original(...) call and wrap it in a scope
$calls = [regex]::Matches($b, 'original\s*\(([^;\r\n]*)\)\s*;')
$wrapped = 0
foreach ($c in ($calls | Sort-Object Index -Descending)) {
    $args = $c.Groups[1].Value
    $parts = $args -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' }
    if ($parts.Count -eq 0) { continue }
    $cmd = $parts[$parts.Count - 1]
    $repl = '{ rage::CommandScope __rageScope(' + $cmd + '); original(' + $args + '); }'
    $b = $b.Substring(0, $c.Index) + $repl + $b.Substring($c.Index + $c.Length)
    $wrapped++
}
Write-Host ("Wrapped {0} original(...) call(s) with rage::CommandScope." -f $wrapped) -ForegroundColor Cyan
if ($wrapped -eq 0) { throw 'No original(...) calls found in BunnyHop.cpp' }

if ($DryRun) { Write-Host 'Dry run - nothing written.' -ForegroundColor Cyan; return }

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
Copy-Item -LiteralPath $ragePath -Destination ("{0}.{1}.bak" -f $ragePath, $stamp) -Force
[IO.File]::WriteAllText($ragePath, $t, (New-Object System.Text.UTF8Encoding($false)))
Copy-Item -LiteralPath $movePath -Destination ("{0}.{1}.bak" -f $movePath, $stamp) -Force
[IO.File]::WriteAllText($movePath, $b, (New-Object System.Text.UTF8Encoding($false)))
Write-Host 'Patched RageBot.hpp and BunnyHop.cpp' -ForegroundColor Green

Write-Host "`nVerify:" -ForegroundColor Cyan
$v = [IO.File]::ReadAllText($ragePath)
$ok = $true
foreach ($n in 'CommandScope','AutoscopeTick','BeforeCommand','ApplyPreCommandAngles','ApplyCommandAngles','RestoreLocalView','ApplyVisualFrame') {
    $c = ([regex]::Matches($v, ('(?:struct|inline\s+\w+)\s+' + $n + '\b'))).Count
    if ($c -ge 1) { Write-Host ("  OK {0}" -f $n) -ForegroundColor Green }
    else { Write-Host ("  [!!] missing {0}" -f $n) -ForegroundColor Red; $ok = $false }
}
$b2 = [IO.File]::ReadAllText($movePath)
$scoped = ([regex]::Matches($b2, 'rage::CommandScope')).Count
if ($scoped -lt 1) { Write-Host '  [!!] no CommandScope in BunnyHop.cpp' -ForegroundColor Red; $ok = $false }
else { Write-Host ("  OK BunnyHop: {0} scope(s)" -f $scoped) -ForegroundColor Green }
if ($b2 -match 'rage::ApplyCommandAngles\(command\);\s*\r?\n\s*rage::RestoreLocalView') {
    Write-Host '  [~ ] legacy wiring still present (harmless, scope also runs)' -ForegroundColor Yellow
}
if ($ok) { Write-Host "`nOK. Rebuild." -ForegroundColor Green } else { exit 1 }
