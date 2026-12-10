<#
.SYNOPSIS
    Applies the glove-skin fixes to the Arctic CS2 skin changer sources.

.DESCRIPTION
    1. Adds skin_core::WriteItemView() to SkinApplyCore.hpp (item-view-only
       writer, no C_EconEntity fallback block writes for gloves).
    2. Replaces the inline glove block in ApplyOwnedWeapons with a call to a
       new ApplyGloves() helper.
    3. Adds ApplyGloves(): covers live/equipped/team-0 selections, uses schema
       m_EconGloves with a scan fallback, writes the correct attribute list
       (no shifted +520/+640 writes), and verifies via itemPaintKit.
    4. Fixes the unbraced `if (chosen)` in the weapon loop.
    5. Removes duplicate declarations (CurrentVersion, ArcticRegisterHook).

.PARAMETER Root
    Repository root (defaults to current directory). Files are expected at
    src/skins/SkinApplyCore.hpp, src/skins/SkinRuntime.cpp, SkinRuntime.hpp.

.PARAMETER DryRun
    Report what would change without writing anything.

.PARAMETER PatchDiagnostics
    Also increment the PaintKitHook hit counter (cosmetic logging fix).
#>
[CmdletBinding()]
param(
    [string]$Root = (Get-Location).Path,
    [string]$CorePath,
    [string]$RuntimePath,
    [string]$HeaderPath,
    [switch]$PatchDiagnostics,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'

function Resolve-Target {
    param([string]$Explicit, [string]$Relative)
    if ($Explicit) {
        if (-not (Test-Path -LiteralPath $Explicit)) { throw "File not found: $Explicit" }
        return (Resolve-Path -LiteralPath $Explicit).Path
    }
    $candidate = Join-Path $Root $Relative
    if (Test-Path -LiteralPath $candidate) { return (Resolve-Path -LiteralPath $candidate).Path }
    throw "Could not find '$Relative' under '$Root'. Pass -Root or an explicit path."
}

function Get-Newline([string]$t) {
    if ($t.Contains("`r`n")) { "`r`n" } else { "`n" }
}
function ConvertTo-Newline([string]$s, [string]$nl) {
    (($s -replace "`r`n", "`n") -replace "`n", $nl)
}
function Save-Changed([string]$path, [string]$orig, [string]$new, [string]$stamp) {
    if ($orig -ceq $new) { return $false }
    $bytes  = [System.IO.File]::ReadAllBytes($path)
    $hasBom = ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)
    $enc    = New-Object System.Text.UTF8Encoding($hasBom)
    $backup = "$path.$stamp.bak"
    Copy-Item -LiteralPath $path -Destination $backup -Force
    [System.IO.File]::WriteAllText($path, $new, $enc)
    Write-Host ("Patched {0}  (backup: {1})" -f $path, $backup) -ForegroundColor Green
    return $true
}

$corePath    = Resolve-Target $CorePath    'src/skins/SkinApplyCore.hpp'
$runtimePath = Resolve-Target $RuntimePath 'src/skins/SkinRuntime.cpp'
$headerPath  = Resolve-Target $HeaderPath  'src/skins/SkinRuntime.hpp'

$core    = [System.IO.File]::ReadAllText($corePath)
$runtime = [System.IO.File]::ReadAllText($runtimePath)
$header  = [System.IO.File]::ReadAllText($headerPath)
$coreOrig = $core; $runtimeOrig = $runtime; $headerOrig = $header

$nlCore = Get-Newline $core
$nlRt   = Get-Newline $runtime
$nlHdr  = Get-Newline $header

$changes = New-Object System.Collections.Generic.List[string]

# ---------------------------------------------------------------------------
# 1. SkinApplyCore.hpp : add WriteItemView()
# ---------------------------------------------------------------------------
if ($core -notmatch '\bWriteItemView\b') {
    $anchor = '} // namespace skin_core'
    $idx = $core.IndexOf($anchor)
    if ($idx -lt 0) { throw "Anchor '$anchor' not found in $corePath" }

    $block = @'
    // Item-view fields only. Used for gloves, which are an embedded
    // C_EconItemView on the pawn and have no C_EconEntity fallback block.
    template<class Write>
    bool WriteItemView(uintptr_t item, const Finish& finish, Write write) {
        return write(item + 456, finish.id) && write(item + 468, std::uint32_t(finish.id)) &&
            write(item + 472, finish.account) && write(item + 489, false) &&
            write(item + 442, finish.definition) && write(item + 444, finish.quality) &&
            write(item + 528, finish.attributes) && write(item + 648, AttributeVector{}) &&
            write(item + 488, true) && write(item + 440, true) &&
            write(item + 760, finish.name) && write(item + 512, uintptr_t(0)) &&
            write(item + 464, std::uint32_t(0xffffffff));
    }
'@
    $block = (ConvertTo-Newline $block $nlCore).TrimEnd() + $nlCore
    $core = $core.Substring(0, $idx) + $block + $core.Substring($idx)
    $changes.Add("SkinApplyCore.hpp: added WriteItemView()")
}

# ---------------------------------------------------------------------------
# 2. SkinRuntime.cpp : replace the inline glove block with a call
# ---------------------------------------------------------------------------
$startMarker = '// Gloves live on the pawn''s econ glove view'
if ($runtime.Contains($startMarker)) {
    $glovePattern = "(?s)\r?\n    // Gloves live on the pawn's econ glove view.*?ArcticDiagStr\(`"skin: glove block done`"\);[^\r\n]*"
    $replaced = [regex]::Replace($runtime, $glovePattern, ($nlRt + '    ApplyGloves(pawn, team);'))
    if ($replaced -ceq $runtime) {
        throw "Glove block start found but the end marker ('skin: glove block done') did not match. Inspect $runtimePath manually."
    }
    $runtime = $replaced
    $changes.Add("SkinRuntime.cpp: replaced inline glove block with ApplyGloves()")
}

# ---------------------------------------------------------------------------
# 3. SkinRuntime.cpp : add ApplyGloves() helper before ApplyOwnedWeapons
# ---------------------------------------------------------------------------
if ($runtime -notmatch '\bvoid ApplyGloves\(') {
    $anchor = 'void ApplyOwnedWeapons(int stage = 0) {'
    $idx = $runtime.IndexOf($anchor)
    if ($idx -lt 0) { throw "Anchor '$anchor' not found in $runtimePath" }

    $helper = @'
void ApplyGloves(uintptr_t pawn, int team) {
    static std::uint64_t appliedId = 0;
    static ULONGLONG appliedAt = 0;

    const GameInv::NewItem* glove = nullptr;
    std::uint16_t gloveDef = 0;

    auto fromLive = [&](int want) {
        for (const auto& e : liveSelections) {
            const auto d = static_cast<std::uint16_t>(e.first.second);
            if (skin_core::IsGlove(d) && e.first.first == want) {
                glove = &e.second;
                gloveDef = d;
                return true;
            }
        }
        return false;
    };
    // Exact team first, then generic; then equipped local items so gloves
    // added via Add or restored from disk still apply.
    if (!fromLive(team) && !fromLive(0)) {
        for (const auto& e : localItems) {
            if (!e.second.equip)
                continue;
            if (e.second.team != team && e.second.team != 0)
                continue;
            const auto d = e.second.data.definition;
            if (!skin_core::IsGlove(d))
                continue;
            glove = &e.second.data;
            gloveDef = d;
            break;
        }
    }

    // m_EconGloves: schema first, scanned offset as fallback.
    uintptr_t gloveOffset = 0;
    if (const auto snap = runtime_offsets::Current()) {
        const auto it = snap->fields.find("C_CSPlayerPawn::m_EconGloves");
        if (it != snap->fields.end())
            gloveOffset = it->second;
    }
    if (!gloveOffset) {
        for (uintptr_t off = 0x1000; off < 0x2400; off += 8) {
            std::uint16_t d = 0;
            if (Read(pawn + off + 0x1BA, d) && skin_core::IsGlove(d)) {
                gloveOffset = off;
                break;
            }
        }
    }

    if (!glove || !gloveOffset || !EnsureTier0()) {
        gloveView.store(0, std::memory_order_relaxed);
        glovePaint.store(0, std::memory_order_relaxed);
        appliedId = 0;
        return;
    }
    if (appliedId == glove->id && GetTickCount64() - appliedAt < 1500)
        return;

    const auto view = pawn + gloveOffset;

    static uintptr_t memory = 0;
    if (!memory)
        memory = reinterpret_cast<uintptr_t>(tier0.alloc(16 * sizeof(Attribute)));
    if (!memory)
        return;

    Attribute attributes[16]{};
    int count = 0;
    auto attribute = [&](std::uint16_t index, float value) {
        auto& a = attributes[count++];
        a.definition = index;
        a.value = a.initial = value;
    };
    if (glove->paintKit > 0) {
        attribute(6, float(glove->paintKit));
        attribute(7, float(glove->seed));
        attribute(8, glove->wear);
    }
    if (!local_memory::Write(memory, attributes, sizeof(attributes)))
        return;

    skin_core::Finish finish;
    finish.id = glove->id;
    finish.account = GameInv::AccountId();
    finish.definition = gloveDef;
    finish.quality = 3;
    finish.paint = glove->paintKit;
    finish.seed = glove->seed;
    finish.wear = glove->wear;
    finish.kills = -1;
    finish.attributes = AttributeVector{count, 0, memory, 16, 0x40000000};
    std::memcpy(finish.name, glove->customName.data(),
                std::min(glove->customName.size(), sizeof(finish.name) - 1));

    const bool ok =
        skin_core::WriteItemView(view, finish, [](uintptr_t address, const auto& value) {
            return local_memory::Write(address, &value, sizeof(value));
        });
    if (!ok)
        return;

    static std::uint8_t bump = 0;
    Write(pawn + 0x1D50, std::uint8_t(++bump));

    InvalidateFinish(view);
    CallBuild(view, pawn);
    CallSubclass(pawn);

    if (const auto kit = CallPaintKit(view)) {
        int id = 0;
        if (Read(kit, id))
            ArcticDiag("skin: glove kit=%d want=%d def=%d", id, glove->paintKit, gloveDef);
    }

    appliedAt = GetTickCount64();
    appliedId = glove->id;
    SetStatus(Lit(kStApplied));
}

'@
    $helper = ConvertTo-Newline $helper $nlRt
    $runtime = $runtime.Substring(0, $idx) + $helper + $runtime.Substring($idx)
    $changes.Add("SkinRuntime.cpp: added ApplyGloves() helper")
}

# ---------------------------------------------------------------------------
# 4. SkinRuntime.cpp : fix unbraced `if (chosen)` around applyChosen
# ---------------------------------------------------------------------------
$badLines = @(
    '        if (chosen)',
    '        ArcticDiagStr("skin: resolved");',
    '            applyChosen.fetch_add(1, std::memory_order_relaxed);'
)
$bad  = $badLines -join $nlRt
$good = @(
    '        if (chosen) {',
    '            ArcticDiagStr("skin: resolved");',
    '            applyChosen.fetch_add(1, std::memory_order_relaxed);',
    '        }'
) -join $nlRt
if ($runtime.Contains($bad)) {
    $runtime = $runtime.Replace($bad, $good)
    $changes.Add("SkinRuntime.cpp: fixed applyChosen brace scope")
}

# ---------------------------------------------------------------------------
# 5. SkinRuntime.cpp : remove duplicate ArcticRegisterHook declaration
# ---------------------------------------------------------------------------
$dupExtern = 'extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry'
$dupPair   = $dupExtern + $nlRt + $dupExtern
if ($runtime.Contains($dupPair)) {
    $runtime = $runtime.Replace($dupPair, $dupExtern)
    $changes.Add("SkinRuntime.cpp: removed duplicate ArcticRegisterHook declaration")
}

# ---------------------------------------------------------------------------
# 6. SkinRuntime.hpp : remove duplicate CurrentVersion() declaration
# ---------------------------------------------------------------------------
$dupDecl = '    std::uint64_t CurrentVersion();' + $nlHdr + '    std::uint64_t CurrentVersion();'
if ($header.Contains($dupDecl)) {
    $header = $header.Replace($dupDecl, '    std::uint64_t CurrentVersion();')
    $changes.Add("SkinRuntime.hpp: removed duplicate CurrentVersion() declaration")
}

# ---------------------------------------------------------------------------
# 7. Optional: increment PaintKitHook hit counter
# ---------------------------------------------------------------------------
if ($PatchDiagnostics) {
    $needle = '    if (hits.load() <= 5) ArcticDiag("skin: hook glove=%u", hits.load());'
    $repl   = '    hits.fetch_add(1, std::memory_order_relaxed);' + $nlRt + $needle
    if ($runtime.Contains($needle)) {
        $runtime = $runtime.Replace($needle, $repl)
        $changes.Add("SkinRuntime.cpp: PaintKitHook hit counter incremented")
    }
}

# ---------------------------------------------------------------------------
# Report / write
# ---------------------------------------------------------------------------
if ($changes.Count -eq 0) {
    Write-Host "No changes needed - sources already patched." -ForegroundColor Cyan
    return
}
if ($DryRun) {
    Write-Host "Dry run - the following edits would be applied:" -ForegroundColor Cyan
    $changes | ForEach-Object { Write-Host "  - $_" }
    return
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
Save-Changed $corePath    $coreOrig    $core    $stamp | Out-Null
Save-Changed $runtimePath $runtimeOrig $runtime $stamp | Out-Null
Save-Changed $headerPath  $headerOrig  $header  $stamp | Out-Null

foreach ($c in $changes) { Write-Host "  - $c" }

# ---------------------------------------------------------------------------
# Verification
# ---------------------------------------------------------------------------
Write-Host "`nVerifying..." -ForegroundColor Cyan
$coreF = [System.IO.File]::ReadAllText($corePath)
$rtF   = [System.IO.File]::ReadAllText($runtimePath)
$problems = @()

if ($coreF -notmatch '\bWriteItemView\b') { $problems += 'WriteItemView missing from SkinApplyCore.hpp' }
if ($rtF   -notmatch '\bvoid ApplyGloves\(') { $problems += 'ApplyGloves definition missing' }
if ($rtF   -notmatch 'ApplyGloves\(pawn, team\);') { $problems += 'ApplyGloves call site missing' }
if ($rtF   -match 'Write\(view \+ 520') { $problems += 'old shifted attribute write (view + 520) still present' }
if ($rtF   -match 'if \(chosen\)\s*\r?\n\s*ArcticDiagStr\("skin: resolved"\);') { $problems += 'applyChosen brace bug still present' }

if ($problems.Count) {
    $problems | ForEach-Object { Write-Host "  [!] $_" -ForegroundColor Yellow }
    exit 1
}
Write-Host "  OK: all patches in place." -ForegroundColor Green
Write-Host "`nNext: rebuild, then check the diag log for 'skin: glove kit=<x> want=<x> def=<y>' (first two must match)."
