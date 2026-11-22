# fix2.ps1
param([switch]$RestartCs2)
$ErrorActionPreference = 'Stop'

$root = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2'
$drv  = "$root\src\driver\ArcticMapper.c"
$dep  = 'C:\Windows\System32\drivers\ArcticMapper.sys'

$shim = (Get-ChildItem "$root\src" -Recurse -Include *.cpp |
    Select-String -Pattern 'void WINAPI ArcticStop' -List |
    Select-Object -First 1 -ExpandProperty Path)
if (-not $shim) { throw 'shim source with ArcticStop not found' }
Write-Host "shim: $shim"

$dllProj = (Get-ChildItem $root -Recurse -Include *.vcxproj |
    Where-Object { $_.Name -match 'Internal' } | Select-Object -First 1 -ExpandProperty FullName)
if (-not $dllProj) { throw 'internal DLL project not found' }
Write-Host "dll project: $dllProj"

function Patch($file, $old, $new) {
    $raw = [IO.File]::ReadAllText($file)
    $crlf = $raw.Contains("`r`n")
    $t = $raw.Replace("`r`n", "`n")
    $o = $old -replace "`r`n", "`n"
    $n = $new -replace "`r`n", "`n"
    $c = ([regex]::Matches($t, [regex]::Escape($o))).Count
    if ($c -ne 1) { throw "anchor matched $c times in $file`n$o" }
    $i = $t.IndexOf($o)
    $t = $t.Substring(0, $i) + $n + $t.Substring($i + $o.Length)
    $body = if ($crlf) { $t.Replace("`n", "`r`n") } else { $t }
    [IO.File]::WriteAllText($file, $body)
}

Copy-Item $drv "$drv.bak3" -Force
Copy-Item $shim "$shim.bak3" -Force

Patch $drv @'
        if (NT_SUCCESS(queried)) status = info.ExitStatus;
'@ @'
        if (NT_SUCCESS(queried))
        {
            // A void start routine leaves EAX as the exit status. Only the hard
            // fault range is a real failure; anything else counts as success.
            const ULONG code = (ULONG)info.ExitStatus;
            status = (code >= 0xC0000000UL && code < 0xD0000000UL)
                ? info.ExitStatus : STATUS_SUCCESS;
        }
'@

Patch $shim @'
extern "C" __declspec(dllexport) void WINAPI ArcticStop() {
    gArcticStopRequested.store(true, std::memory_order_release);
}
'@ @'
extern "C" __declspec(dllexport) DWORD WINAPI ArcticStop() {
    gArcticStopRequested.store(true, std::memory_order_release);
    return TRUE;
}
'@

$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" `
        -latest -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe"
if (-not $vs) { throw 'MSBuild not found' }

& $vs "$root\src\driver\ArcticMapper.vcxproj" /p:Configuration=Release /p:Platform=x64 /nologo
if ($LASTEXITCODE -ne 0) { throw 'driver build failed' }

& $vs $dllProj /p:Configuration=Release /p:Platform=x64 /nologo
if ($LASTEXITCODE -ne 0) { throw 'dll build failed' }

$c = Get-ChildItem Cert:\LocalMachine\My | Where-Object { $_.Subject -eq 'CN=ArcticDev' } |
        Select-Object -First 1
if (-not $c) { throw 'ArcticDev cert missing, run fix.ps1 first' }

$sys = "$root\x64\Release\ArcticMapper.sys"
Set-AuthenticodeSignature -FilePath $sys -Certificate $c `
    -TimestampServer http://timestamp.digicert.com | Out-Null
if ((Get-AuthenticodeSignature $sys).Status -ne 'Valid') { throw 'signature not valid' }

sc.exe stop ArcticMapper | Out-Null
for ($i = 0; $i -lt 40; $i++) {
    if ((sc.exe query ArcticMapper) -match 'STOPPED|1060') { break }
    Start-Sleep 2
}
Copy-Item $sys $dep -Force
sc.exe start ArcticMapper | Out-Null
Start-Sleep 1
sc.exe query ArcticMapper | Select-String 'STATE'

if ($RestartCs2) {
    Get-Process cs2 -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep 3
    Start-Process 'steam://rungameid/730'
    Write-Host 'cs2 restarting' -ForegroundColor Yellow
}