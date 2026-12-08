param([string]$File = 'src\rage\RageBot.hpp', [switch]$DryRun)
$ErrorActionPreference = 'Stop'
$path = (Resolve-Path -LiteralPath $File -ErrorAction Stop).Path
$lines = [Collections.Generic.List[string]](Get-Content -LiteralPath $path)
"lines: $($lines.Count)"

if (($lines -join "`n") -match 'RageFeatures\.hpp') { 'already wired'; return }

$incIdx = -1
for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match '^#include') { $incIdx = $i } }
if ($incIdx -lt 0) { 'no #include lines - wrong file'; return }

$aaIdx = -1
for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match '^\s*if \(aa\)\s*\{') { $aaIdx = $i; break } }
if ($aaIdx -lt 0) { 'aa anchor not found'; return }

"include after line: $($incIdx + 1)"
"aa anchor at line   : $($aaIdx + 1)"
'--- context ---'
for ($i = [Math]::Max(0, $aaIdx - 2); $i -le [Math]::Min($lines.Count - 1, $aaIdx + 2); $i++) {
    '{0,5}: {1}' -f ($i + 1), $lines[$i]
}

$lines.Insert($incIdx + 1, '#include "rage/RageFeatures.hpp"')
$aaIdx++
$block = @(
    '    static rf::Samples rfSamples;',
    '    rf::PushSample(rfSamples, angles[1]);',
    '    if (rf::cfg.autostop) rf::AutoStop(fwd, side, vel2d);',
    '    if (rf::cfg.resolver && target) angles[1] = rf::Resolve(angles[1], rfSamples, vel2d, onGround);'
)
$lines.InsertRange($aaIdx, [string[]]$block)

'--- result ---'
for ($i = [Math]::Max(0, $aaIdx - 3); $i -le [Math]::Min($lines.Count - 1, $aaIdx + 5); $i++) {
    '{0,5}: {1}' -f ($i + 1), $lines[$i]
}

if ($DryRun) { 'dry run - not written'; return }
Copy-Item -LiteralPath $path "$path.bak_wire" -Force
Set-Content -LiteralPath $path -Value $lines
"written, backup at $path.bak_wire"
