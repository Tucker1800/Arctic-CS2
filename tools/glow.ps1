$Root  = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2'
$GlowCpp = Join-Path $Root 'src\visuals\esp\Glow.cpp'
$GlowH   = Join-Path $Root 'src\visuals\esp\Glow.h'
$Esp     = Join-Path $Root 'src\visuals\esp\EspOverlay.cpp'
$Sln     = (Resolve-Path (Join-Path $Root 'Arctic-CS2-Internal.sln')).Path
$Dll     = Join-Path $Root 'x64\Release\ArcticCS2Internal.dll'
$Inj     = 'C:\Users\Owner\Downloads\Injector-x64\Injector-x64.exe'
$Blog    = Join-Path $Root ("build\build-{0}.log" -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
$stamp   = Get-Date -Format 'yyyyMMdd-HHmmss'
$ErrorActionPreference = 'Stop'

foreach ($f in @($GlowCpp, $GlowH, $Esp)) { if (-not (Test-Path -LiteralPath $f)) { throw "missing $f" } ; Copy-Item -LiteralPath $f -Destination "$f.$stamp.bak" -Force }
"backups: .$stamp.bak"

function RL($p) { [System.Collections.Generic.List[string]](Get-Content -LiteralPath $p) }
function Save($p, $l) { Set-Content -LiteralPath $p -Value $l -Encoding UTF8 }
function Ins($p, $pat, $txt, $after) { $l = RL $p; $h = @(); for ($i=0; $i -lt $l.Count; $i++) { if ($l[$i] -match $pat) { $h += $i } }; if ($h.Count -ne 1) { "  SKIP $([IO.Path]::GetFileName($p)) - $($h.Count) hits"; return }; $at = if ($after) { $h[0]+1 } else { $h[0] }; $l.InsertRange($at, [string[]]($txt -split "`r?`n")); Save $p $l; "  OK $([IO.Path]::GetFileName($p)) @ $($at+1)" }

$hdr = @'
namespace engine {
    void init();
    bool ready();
    void apply(void* pawn, const ImVec4& colour, float alpha);
    void clear(void* pawn);
}
'@

$impl = @'
namespace engine {
namespace {
    int g_offGlow = -1, g_offColour = -1, g_offGlowing = -1;
    int g_offType = -1, g_offTime = -1, g_offRange = -1, g_offRangeMin = -1;
    template <class T> T* field(void* base, int prop, int off) { return reinterpret_cast<T*>(static_cast<uint8_t*>(base) + prop + off); }
}
bool ready() { return g_offGlow > 0 && g_offColour >= 0 && g_offGlowing >= 0; }
void init() {
    g_offGlow     = /* C_BaseModelEntity::m_Glow          */ -1;
    g_offColour   = /* CGlowProperty::m_glowColorOverride */ -1;
    g_offGlowing  = /* CGlowProperty::m_bGlowing          */ -1;
    g_offType     = /* CGlowProperty::m_iGlowType         */ -1;
    g_offTime     = /* CGlowProperty::m_flGlowTime        */ -1;
    g_offRange    = /* CGlowProperty::m_nGlowRange        */ -1;
    g_offRangeMin = /* CGlowProperty::m_nGlowRangeMin     */ -1;
}
void apply(void* pawn, const ImVec4& c, float alpha) {
    if (!ready() || !pawn) return;
    auto ch = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
    const uint32_t packed = ch(c.x) | (ch(c.y) << 8) | (ch(c.z) << 16) | (ch(alpha) << 24);
    *field<uint32_t>(pawn, g_offGlow, g_offColour) = packed;
    if (g_offType  >= 0) *field<int32_t>(pawn, g_offGlow, g_offType)  = 2;
    if (g_offTime  >= 0) *field<float>  (pawn, g_offGlow, g_offTime)  = 1.f;
    if (g_offRange >= 0) *field<int32_t>(pawn, g_offGlow, g_offRange) = 0;
    if (g_offRangeMin >= 0) *field<int32_t>(pawn, g_offGlow, g_offRangeMin) = 0;
    *field<bool>(pawn, g_offGlow, g_offGlowing) = true;
}
void clear(void* pawn) { if (!ready() || !pawn) return; *field<bool>(pawn, g_offGlow, g_offGlowing) = false; }
} // namespace engine
'@

if ((Get-Content -LiteralPath $GlowH -Raw) -match 'namespace engine') { '  Glow.h already present' } else { Ins $GlowH '^\s*namespace glow\s*\{' $hdr $true }
if ((Get-Content -LiteralPath $GlowCpp -Raw) -match 'namespace engine') { '  Glow.cpp already present' } else { Ins $GlowCpp '^\}\s*//\s*namespace glow\s*$' $impl $false }
$g = Get-Content -LiteralPath $GlowCpp
if ($g -match '#include <algorithm>') { '  include present' } else { $l = [System.Collections.Generic.List[string]]$g; $l.Insert(5, '#include <algorithm>'); Save $GlowCpp $l; '  include added' }

$esp = Get-Content -LiteralPath $Esp
$site = $null; $arg = $null
for ($i=0; $i -lt $esp.Count; $i++) { if ($esp[$i] -match 'glow::submit\s*\(\s*([^,)]+)') { $site = $i; $arg = $Matches[1].Trim(); break } }
if (-not $site) { '  EspOverlay: no glow::submit found' } elseif ($esp -join "`n" -match 'glow::engine::apply') { '  EspOverlay already present' } else {
  $blk = @"
    if (glow::studioGlow.enabled) {
        glow::engine::apply($arg, studioGlow.visible, studioGlow.visible.w);
    } else {
        glow::engine::clear($arg);
    }
"@
  "  EspOverlay site $($site+1), pawn: $arg"
  $el = [System.Collections.Generic.List[string]]$esp
  $el.InsertRange($site, [string[]]($blk -split "`r?`n"))
  Save $Esp $el
  '  EspOverlay OK'
}

$bal = 0
Get-Content -LiteralPath $GlowCpp | ForEach-Object { $bal += ([regex]::Matches($_, '\{')).Count - ([regex]::Matches($_, '\}')).Count }
"Glow.cpp balance: $bal"

New-Item -ItemType Directory -Force (Split-Path $Blog) | Out-Null
$msb = & (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe') -latest -prerelease -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
& $msb $Sln /nologo /m /v:m '/p:Configuration=Release' '/p:Platform=x64' 2>&1 | Tee-Object -FilePath $Blog
$e = @(Select-String -LiteralPath $Blog -Pattern ': error ', 'error C\d{4}', 'error LNK\d+' | ForEach-Object { $_.Line.Trim() } | Select-Object -Unique)
if ($e.Count) { '--- FAILED ---'; $e } else {
  'BUILD OK'
  $p = Get-Process cs2 -ErrorAction SilentlyContinue | Select-Object -First 1
  if (-not $p) { 'cs2 not running - inject manually' } else {
    & cmd /c "echo. | `"$Inj`" `"$Dll`" $($p.Id)"
    Start-Sleep 4
    if (-not (Get-Process -Id $p.Id -ErrorAction SilentlyContinue)) { 'CRASHED' } else { (Get-Process -Id $p.Id).Modules | Where-Object ModuleName -eq 'ArcticCS2Internal.dll' | Select-Object ModuleName, BaseAddress }
  }
}