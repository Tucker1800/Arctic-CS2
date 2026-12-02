[CmdletBinding()]
param(
    [string]$Repo = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2',
    [switch]$Apply
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$script:path = Join-Path $Repo 'src\skins\SkinRuntime.cpp'
$script:lines = $null; $script:hasBom = $false; $script:eol = "`n"; $script:endsWith = $false; $script:hash = ''

function Read-It {
    $b = [System.IO.File]::ReadAllBytes($script:path)
    $script:hasBom = ($b.Length -ge 3 -and $b[0] -eq 0xEF -and $b[1] -eq 0xBB -and $b[2] -eq 0xBF)
    $t = [System.IO.File]::ReadAllText($script:path)
    $script:eol = if ($t -match "`r`n") { "`r`n" } else { "`n" }
    $script:endsWith = $t.EndsWith("`n")
    $script:lines = [System.Collections.ArrayList]@($t -split "`r?`n")
    $script:hash = (Get-FileHash -LiteralPath $script:path -Algorithm SHA256).Hash
    Write-Host ("read {0} lines" -f $script:lines.Count) -ForegroundColor DarkGray
}
function Save-It {
    if ((Get-FileHash -LiteralPath $script:path -Algorithm SHA256).Hash -ne $script:hash) { throw 'file changed on disk' }
    $bk = "$($script:path).bak-$(Get-Date -Format yyyyMMdd-HHmmss)"
    Copy-Item -LiteralPath $script:path -Destination $bk -Force
    $body = ($script:lines -join $script:eol); if ($script:endsWith) { $body += $script:eol }
    [System.IO.File]::WriteAllText($script:path, $body, (New-Object System.Text.UTF8Encoding($script:hasBom)))
    Write-Host "  wrote / backup $bk" -ForegroundColor Green
}
function Find-Line {
    param([string]$Rx, [int]$From = 0)
    for ($i = $From; $i -lt $script:lines.Count; $i++) { if ($script:lines[$i] -match $Rx) { return $i } }
    return -1
}

if (Get-Process devenv -ErrorAction SilentlyContinue) { Write-Host '  WARN    devenv running' -ForegroundColor Yellow }
Read-It

# ---- cosmetic: the appended close sits on an anonymous namespace ----
$lastIdx = $script:lines.Count - 1
while ($lastIdx -ge 0 -and $script:lines[$lastIdx].Trim() -eq '') { $lastIdx-- }
if ($script:lines[$lastIdx] -eq '} // namespace skin_runtime') {
    $script:lines[$lastIdx] = '} // namespace'
    Write-Host "  L$($lastIdx+1) relabelled to '} // namespace'" -ForegroundColor DarkGray
}

# ---- definition into the helper anonymous namespace ----
$ns = Find-Line '^namespace\s*\{'
if ($ns -lt 0) { throw 'helper anonymous namespace not found' }
$def = @'
// Diagnostic sink: appends to framediag.txt beside the module.
inline void FrameDiag(const char* fmt, ...) {
    char file[MAX_PATH]{};
    HMODULE self{};
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR>(&FrameDiag), &self))
        return;
    DWORD n = GetModuleFileNameA(self, file, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    while (n && file[n - 1] != '\\' && file[n - 1] != '/') --n;
    snprintf(file + n, MAX_PATH - n, "framediag.txt");
    FILE* f = std::fopen(file, "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(f, fmt, ap);
    va_end(ap);
    std::fputc('\n', f);
    std::fclose(f);
}

'@ -split "`r?`n"
$script:lines.InsertRange($ns + 1, $def)
Write-Host "  FrameDiag defined after L$($ns+1)" -ForegroundColor DarkGray

# ---- includes ----
$inc = Find-Line '^#include <cstddef>'
if ($inc -lt 0) { throw '#include <cstddef> not found' }
$script:lines.InsertRange($inc + 1, @('#include <cstdarg>', '#include <cstdio>'))

# ---- verify ----
$joined = $script:lines -join "`n"
foreach ($c in @(
    @{ N = 'inline void FrameDiag'; E = 1 },
    @{ N = 'FrameDiag';             E = 7 },
    @{ N = '#include <cstdarg>';    E = 1 },
    @{ N = 'runtime_offsets::Current()'; E = 6 },
    @{ N = 'snapshot->client';      E = 0 }
)) {
    $n = ([regex]::Matches($joined, '(?<!\w)' + [regex]::Escape($c.N) + '(?!\w)')).Count
    if ($n -ne $c.E) { throw "verify failed: '$($c.N)' $n != $($c.E)" }
}
$open = ([regex]::Matches($joined, '\{')).Count
$close = ([regex]::Matches($joined, '\}')).Count
$ok = ($open -eq $close)
Write-Host ("braces {0}/{1} -> {2}" -f $open, $close, $(if ($ok) { 'BALANCED' } else { 'UNBALANCED' })) -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })
Write-Host '--- FrameDiag ---' -ForegroundColor Yellow
$d = Find-Line 'inline void FrameDiag'
for ($j = $d - 1; $j -lt [Math]::Min($script:lines.Count, $d + 20); $j++) { Write-Host ("{0,5}  {1}" -f ($j + 1), $script:lines[$j]) }

if (-not $Apply) { Write-Host "`nDRY RUN. Re-run with -Apply." -ForegroundColor Yellow; return }
if (-not $ok) { return }
Save-It