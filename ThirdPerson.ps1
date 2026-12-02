#Requires -Version 5.1
<#
.SYNOPSIS
    Arctic CS2 third person — diagnose by default, -Apply to write.

.DESCRIPTION
    Resolves dwCSGOInput from up to 3 sources in parallel:
      * -InputRva
      * camera-probe.txt (slotA - client) written by ArcticCS2's C++
      * a2x/cs2-dumper over HTTP (all known JSON shapes)

    For each candidate it prints:
      * the qword at client+RVA (the "slot")
      * canonical check (must satisfy $v -ge 0x10000 -and $v -lt 0x7FFFFFFFFFFF)
      * if canonical: first 32 bytes at that pointer + +FlagOffset byte + +AnglesOffset angles
      * if non-canonical: first 32 bytes at client+RVA (inline-object interpretation)

    -Apply picks the first canonical candidate, patches reset branch JNE->JMP if found,
    then every tick writes flag=1 at input+FlagOffset and angles at input+AnglesOffset.

.EXAMPLE
    .\ThirdPerson.ps1                        # diagnose only, no writes
    .\ThirdPerson.ps1 -Dump                  # + 256-byte dump at +FlagOffset±0x80
    .\ThirdPerson.ps1 -Apply                 # actually do it
    .\ThirdPerson.ps1 -Apply -NoAngles       # flag only, no angle stream
#>
param(
    [int]$InputRva       = 0,
    [int]$ViewAnglesRva  = 0,
    [int]$FlagOffset     = 0x5BF9,
    [int]$AnglesOffset   = 0x5C00,
    [int]$TickMs         = 16,
    [string]$ResetSig    = "48 8B 40 08 44 38 20 75 10 44 88 67 01",
    [string]$ProbeFile   = "C:\Users\Owner\AppData\Local\ArcticCS2\camera-probe.txt",
    [switch]$Apply,
    [switch]$Dump,
    [switch]$NoAngles
)

$ErrorActionPreference = 'Stop'

# ---------------------------------------------------------------------------
# interop
# ---------------------------------------------------------------------------
if (-not ([System.Management.Automation.PSTypeName]'NativeTP').Type) {
    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
using System.Diagnostics;
public static class NativeTP {
    [DllImport("kernel32.dll")] public static extern IntPtr OpenProcess(int a, bool i, int p);
    [DllImport("kernel32.dll")] public static extern bool ReadProcessMemory(IntPtr h, ulong a, byte[] b, IntPtr s, out IntPtr r);
    [DllImport("kernel32.dll")] public static extern bool WriteProcessMemory(IntPtr h, ulong a, byte[] b, IntPtr s, out IntPtr w);
    [DllImport("kernel32.dll")] public static extern bool VirtualProtectEx(IntPtr h, ulong a, IntPtr s, uint n, out uint o);
    [DllImport("kernel32.dll")] public static extern bool FlushInstructionCache(IntPtr h, ulong a, IntPtr s);
    [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
    public static ProcessModule GetClientModule(int pid) {
        foreach (ProcessModule m in Process.GetProcessById(pid).Modules)
            if (string.Equals(m.ModuleName, "client.dll", StringComparison.OrdinalIgnoreCase)) return m;
        return null;
    }
}
"@
}
if (-not ([System.Management.Automation.PSTypeName]'ScanTP').Type) {
    Add-Type -TypeDefinition @"
using System;
using System.Collections.Generic;
public static class ScanTP {
    public static List<long> FindPattern(byte[] hay, byte[] needle) {
        var r = new List<long>();
        if (needle == null || needle.Length == 0) return r;
        for (int i = 0; i + needle.Length <= hay.Length; i++) {
            bool ok = true;
            for (int j = 0; j < needle.Length; j++) if (hay[i+j] != needle[j]) { ok = false; break; }
            if (ok) r.Add(i);
        }
        return r;
    }
}
"@
}

$PROCESS_VM_READ      = 0x0010
$PROCESS_VM_WRITE     = 0x0020
$PROCESS_VM_OPERATION = 0x0008
$PAGE_EXECUTE_READWRITE = 0x40
$CANON_MAX             = [UInt64]0x7FFFFFFFFFFF

$script:Proc       = [IntPtr]::Zero
$script:Base       = [UInt64]0
$script:PatchedAt  = [UInt64]0
$script:OrigByte   = [byte]0xFF
$script:FlagSetOn  = [UInt64]0

# ---------------------------------------------------------------------------
# memory helpers
# ---------------------------------------------------------------------------
function Read-Bytes([UInt64]$addr, [int]$size) {
    $buf = [byte[]]::new($size); $rd = [IntPtr]::Zero
    if (-not [NativeTP]::ReadProcessMemory($script:Proc, $addr, $buf, [IntPtr]$size, [ref]$rd)) { return $null }
    if ($rd.ToInt64() -ne $size) { return $null }
    return $buf
}
function Read-U64([UInt64]$addr) {
    $b = Read-Bytes $addr 8; if ($null -eq $b) { return [UInt64]0 }
    return [BitConverter]::ToUInt64($b, 0)
}
function Write-Bytes([UInt64]$addr, [byte[]]$data) {
    $old = [uint32]0; $ign = [uint32]0
    [void][NativeTP]::VirtualProtectEx($script:Proc, $addr, [IntPtr]$data.Length, $PAGE_EXECUTE_READWRITE, [ref]$old)
    $written = [IntPtr]::Zero
    $ok = [NativeTP]::WriteProcessMemory($script:Proc, $addr, $data, [IntPtr]$data.Length, [ref]$written)
    [void][NativeTP]::VirtualProtectEx($script:Proc, $addr, [IntPtr]$data.Length, $old, [ref]$ign)
    return $ok
}
function Write-ByteAt([UInt64]$addr, [byte]$v) { return Write-Bytes $addr @($v) }

function Test-Canonical([UInt64]$p) {
    return ($p -ge [UInt64]0x10000) -and ($p -lt $CANON_MAX)
}

function Parse-Sig([string]$sig) {
    $parts = $sig.Trim().Split(' ')
    $out = New-Object byte[] $parts.Length
    for ($i = 0; $i -lt $parts.Length; $i++) {
        if ($parts[$i] -eq '??') { throw "wildcards not supported" }
        $out[$i] = [Convert]::ToByte($parts[$i], 16)
    }
    return ,$out
}

function Get-ExecSections([UInt64]$base) {
    $dos = Read-Bytes $base 64
    if ($null -eq $dos -or $dos[0] -ne 0x4D -or $dos[1] -ne 0x5A) { throw "no MZ" }
    $eLfanew = [BitConverter]::ToInt32($dos, 0x3C)
    $nt = Read-Bytes ($base + [UInt64]$eLfanew) 264
    if ($nt[0] -ne 0x50 -or $nt[1] -ne 0x45) { throw "no PE" }
    $nsec = [BitConverter]::ToUInt16($nt, 6)
    $optsz = [BitConverter]::ToUInt16($nt, 20)
    $list = New-Object System.Collections.Generic.List[object]
    $secOff = $eLfanew + 24 + $optsz
    for ($i = 0; $i -lt $nsec; $i++) {
        $sec = Read-Bytes ($base + [UInt64]($secOff + 40 * $i)) 40
        if ($null -eq $sec) { continue }
        $vsize = [BitConverter]::ToUInt32($sec, 8)
        $vaddr = [BitConverter]::ToUInt32($sec, 12)
        $chars = [BitConverter]::ToUInt32($sec, 36)
        if (($chars -band 0x20000000) -eq 0) { continue }
        if ($vsize -gt 0x4000000)             { continue }
        $region = Read-Bytes ($base + [UInt64]$vaddr) ([int]$vsize)
        if ($null -eq $region) { continue }
        $list.Add([pscustomobject]@{ Base = $base + [UInt64]$vaddr; Data = $region })
    }
    return ,$list
}
function Find-Pattern([UInt64]$base, [byte[]]$needle) {
    $hits = New-Object System.Collections.Generic.List[UInt64]
    foreach ($s in (Get-ExecSections $base)) {
        foreach ($p in [ScanTP]::FindPattern($s.Data, $needle)) { $hits.Add($s.Base + [UInt64]$p) }
    }
    return ,$hits
}
function Hex([byte[]]$b) { ($b | ForEach-Object { $_.ToString('X2') }) -join ' ' }

# ---------------------------------------------------------------------------
# dwCSGOInput / dwViewAngles resolution (parallel sources)
# ---------------------------------------------------------------------------
function Get-Probe-Rvas([string]$path) {
    $res = [pscustomobject]@{ Client=[UInt64]0; SlotA=[UInt64]0; ObjA=[UInt64]0; SlotB=[UInt64]0; ObjB=[UInt64]0; Raw=$null }
    if (-not (Test-Path $path)) { return $res }
    $txt = Get-Content $path -Raw
    if ([string]::IsNullOrEmpty($txt)) { return $res }
    $res.Raw = $txt.Trim()
    $g = { param($rx) $m = [regex]::Match($txt, $rx); if ($m.Success) { [UInt64]("0x" + $m.Groups[1].Value) } else { [UInt64]0 } }
    $res.Client = & $g 'client=0x([0-9A-Fa-f]+)'
    $res.SlotA  = & $g 'slotA=0x([0-9A-Fa-f]+)'
    $res.ObjA   = & $g 'objA=0x([0-9A-Fa-f]+)'
    $res.SlotB  = & $g 'slotB=0x([0-9A-Fa-f]+)'
    $res.ObjB   = & $g 'objB=0x([0-9A-Fa-f]+)'
    return $res
}

function Get-DumperRva([string]$field) {
    $urls = @(
        "https://raw.githubusercontent.com/a2x/cs2-dumper/main/output/offsets.json",
        "https://raw.githubusercontent.com/a2x/cs2-dumper/master/output/offsets.json"
    )
    foreach ($url in $urls) {
        try { $raw = Invoke-RestMethod -Uri $url -TimeoutSec 15 }
        catch { Write-Host ("[tp] dumper fetch failed ({0}): {1}" -f $url, $_.Exception.Message); continue }

        $topKeys = ($raw.PSObject.Properties | ForEach-Object { $_.Name }) -join ', '
        Write-Host ("[tp] dumper top keys: {0}" -f $topKeys)

        $containers = @(
            $raw.'client.dll', $raw.'client_dll', $raw.'clientDll',
            ($raw.PSObject.Properties | Where-Object { $_.Name -match 'client' } | ForEach-Object { $_.Value })
        ) | Where-Object { $null -ne $_ }

        foreach ($c in $containers) {
            $dataNode = if ($null -ne $c.data) { $c.data } else { $c }
            $prop = $dataNode.PSObject.Properties | Where-Object { $_.Name -eq $field } | Select-Object -First 1
            if ($null -eq $prop) { continue }
            $v = $prop.Value
            $vp = $v.PSObject.Properties['value']
            if ($null -ne $vp) { $v = $vp.Value }
            try { $iv = [int64]$v } catch { $iv = 0 }
            if ($iv -ne 0) { return [int]$iv }
        }
        # print any candidate field names to help debugging
        foreach ($c in $containers) {
            $dataNode = if ($null -ne $c.data) { $c.data } else { $c }
            $matches = $dataNode.PSObject.Properties | Where-Object { $_.Name -match 'Input|ViewAngle|LocalPlayer' }
            if ($matches) {
                Write-Host "[tp] dumper related fields:"
                foreach ($p in $matches) {
                    $vv = $p.Value
                    $vp = $vv.PSObject.Properties['value']; if ($null -ne $vp) { $vv = $vp.Value }
                    try { $ivv = [int64]$vv } catch { $ivv = 0 }
                    Write-Host ("[tp]   {0} = 0x{1:X}" -f $p.Name, $ivv)
                }
            }
        }
    }
    return 0
}

# ---------------------------------------------------------------------------
# attach
# ---------------------------------------------------------------------------
$cs2 = Get-Process -Name "cs2" -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $cs2) { throw "cs2.exe not running" }
$clientModule = [NativeTP]::GetClientModule($cs2.Id)
if (-not $clientModule) { throw "client.dll not found in cs2.exe" }
$script:Base = [UInt64]$clientModule.BaseAddress.ToInt64()
$script:Proc = [NativeTP]::OpenProcess($PROCESS_VM_READ -bor $PROCESS_VM_WRITE -bor $PROCESS_VM_OPERATION, $false, $cs2.Id)
if ($script:Proc -eq [IntPtr]::Zero) { throw "OpenProcess failed - run as admin" }

Write-Host ("[tp] pid={0}  client.dll base=0x{1:X}" -f $cs2.Id, $script:Base)

# ---- gather candidate RVAs -------------------------------------------------
$candidates = New-Object System.Collections.Generic.List[object]

$probe = Get-Probe-Rvas $ProbeFile
Write-Host ("[tp] probe file: {0}" -f $ProbeFile)
if ($null -eq $probe.Raw) {
    Write-Host "[tp]   (missing or empty - run ArcticCS2 once so camera-probe.txt is written)"
} else {
    Write-Host ("[tp]   client=0x{0:X} slotA=0x{1:X} objA=0x{2:X} slotB=0x{3:X} objB=0x{4:X}" -f $probe.Client, $probe.SlotA, $probe.ObjA, $probe.SlotB, $probe.ObjB)
    if ($probe.SlotA -ne 0 -and $probe.Client -ne 0 -and $probe.SlotA -gt $probe.Client) {
        $candidates.Add([pscustomobject]@{ Source = "probe:slotA-client"; Rva = [int]($probe.SlotA - $probe.Client) })
    }
    if ($probe.SlotB -ne 0 -and $probe.Client -ne 0 -and $probe.SlotB -gt $probe.Client) {
        $candidates.Add([pscustomobject]@{ Source = "probe:slotB-client"; Rva = [int]($probe.SlotB - $probe.Client) })
    }
}
if ($InputRva -ne 0) {
    $candidates.Add([pscustomobject]@{ Source = "-InputRva"; Rva = $InputRva })
}

Write-Host "[tp] trying cs2-dumper for dwCSGOInput ..."
$dumperRva = Get-DumperRva "dwCSGOInput"
if ($dumperRva -ne 0) {
    Write-Host ("[tp]   dumper dwCSGOInput = 0x{0:X}" -f $dumperRva)
    $candidates.Add([pscustomobject]@{ Source = "dumper"; Rva = $dumperRva })
} else {
    Write-Host "[tp]   dumper did not yield dwCSGOInput"
}

# also try dwViewAngles if not given
if ($ViewAnglesRva -eq 0) {
    $v = Get-DumperRva "dwViewAngles"
    if ($v -ne 0) { $ViewAnglesRva = $v; Write-Host ("[tp]   dumper dwViewAngles = 0x{0:X}" -f $v) }
}

if ($candidates.Count -eq 0) {
    Write-Host "[tp] no candidate RVAs available. Pass -InputRva 0x..."
    [void][NativeTP]::CloseHandle($script:Proc); return
}

# ---- diagnose each candidate ----------------------------------------------
Write-Host ""
Write-Host "============== DIAGNOSTICS =============="
$chosen = $null
foreach ($c in $candidates) {
    Write-Host ("[tp] ---- {0}: RVA=0x{1:X}  slot=0x{2:X}" -f $c.Source, $c.Rva, ($script:Base + [UInt64]$c.Rva))
    $slotAddr = $script:Base + [UInt64]$c.Rva
    $bytes = Read-Bytes $slotAddr 16
    if ($null -eq $bytes) { Write-Host "[tp]   slot unreadable"; continue }
    Write-Host ("[tp]   slot   : {0}" -f (Hex $bytes))

    $obj = [BitConverter]::ToUInt64($bytes, 0)
    if (Test-Canonical $obj) {
        Write-Host ("[tp]   -> ptr : 0x{0:X} (canonical)" -f $obj)
        $objBytes = Read-Bytes $obj 32
        if ($null -ne $objBytes) {
            Write-Host ("[tp]      first bytes: {0}" -f (Hex $objBytes))
            $flag = Read-Bytes ($obj + [UInt64]$FlagOffset) 1
            $ang  = Read-Bytes ($obj + [UInt64]$AnglesOffset) 12
            $fStr = if ($null -ne $flag) { ("0x{0:X2}" -f $flag[0]) } else { "??" }
            $aStr = if ($null -ne $ang) { ("{0:N3},{1:N3},{2:N3}" -f [BitConverter]::ToSingle($ang,0), [BitConverter]::ToSingle($ang,4), [BitConverter]::ToSingle($ang,8)) } else { "??" }
            Write-Host ("[tp]      +0x{0:X} flag = {1}   +0x{2:X} angles = {3}" -f $FlagOffset, $fStr, $AnglesOffset, $aStr)
            if ($null -eq $chosen) { $chosen = $c; Write-Host "[tp]      <-- using this candidate" }
        }
    } else {
        Write-Host ("[tp]   slot value 0x{0:X} NOT canonical" -f $obj)
        Write-Host "[tp]      inline-object interpretation (client+RVA as first qword of CCSGOInput):"
        Write-Host ("[tp]      bytes: {0}" -f (Hex $bytes))
    }
}

if ($Dump -and $null -ne $chosen) {
    $obj = Read-U64 ($script:Base + [UInt64]$chosen.Rva)
    Write-Host ""
    Write-Host ("[tp] input object dump +0x{0:X} .. +0x{1:X}" -f ($FlagOffset - 0x80), ($FlagOffset + 0x80))
    $buf = Read-Bytes ($obj + [UInt64]($FlagOffset - 0x80)) 0x100
    if ($null -ne $buf) {
        for ($i = 0; $i -lt 0x100; $i += 16) {
            $hex = Hex $buf[$i..($i+15)]
            $cur = $FlagOffset - 0x80 + $i
            $mark = if ($cur -le $FlagOffset -and $FlagOffset -lt ($cur + 16)) { " <-- flag" } else { "" }
            Write-Host ("  +0x{0:X4}: {1}{2}" -f $cur, $hex, $mark)
        }
    }
}

Write-Host "=========================================="
if (-not $Apply) {
    Write-Host "[tp] diagnose only. Re-run with -Apply to write."
}

if (-not $Apply) { [void][NativeTP]::CloseHandle($script:Proc); return }
if ($null -eq $chosen) {
    Write-Host "[tp] no candidate resolves to a canonical CCSGOInput pointer. Wrong build/offsets?"
    [void][NativeTP]::CloseHandle($script:Proc); return
}

# ---- apply ---------------------------------------------------------------
try {
    $inputSlotAddr = $script:Base + [UInt64]$chosen.Rva
    $obj = Read-U64 $inputSlotAddr
    if (-not (Test-Canonical $obj)) {
        Write-Host ("[tp] input pointer not yet valid (0x{0:X}) - join a match" -f $obj)
        return
    }
    Write-Host ("[tp] applying with RVA=0x{0:X} input=0x{1:X}" -f $chosen.Rva, $obj)

    # reset patch
    $sig = Parse-Sig $ResetSig
    $hits = Find-Pattern $script:Base $sig
    Write-Host ("[tp] reset sig: {0} match(es)" -f $hits.Count)
    if ($hits.Count -gt 0) {
        $branch  = [UInt64]$hits[0] + 7
        $cur     = Read-Bytes $branch 1
        if ($null -ne $cur -and $cur[0] -eq 0x75) {
            if (Write-ByteAt $branch 0xEB) {
                [void][NativeTP]::FlushInstructionCache($script:Proc, $branch, [IntPtr]1)
                $script:PatchedAt = $branch; $script:OrigByte = 0x75
                Write-Host "[tp] reset branch patched (JNE -> JMP)"
            }
        } elseif ($null -ne $cur -and $cur[0] -eq 0xEB) {
            Write-Host "[tp] reset branch already JMP"
            $script:PatchedAt = $branch; $script:OrigByte = 0xFF
        }
    } else {
        Write-Warning "[tp] reset sig missing - the game will zero the flag every frame"
    }

    Write-Host "[tp] streaming... Ctrl+C to restore"
    $script:FlagSetOn = $obj
    $tick = 0
    while ($true) {
        $tick++
        $objNow = Read-U64 $inputSlotAddr
        if (-not (Test-Canonical $objNow)) {
            if ($tick % 20 -eq 0) { Write-Host ("[tp] input not valid (0x{0:X}) - waiting" -f $objNow) }
            Start-Sleep -Milliseconds $TickMs; continue
        }
        if ($objNow -ne $script:FlagSetOn) {
            Write-Host ("[tp] input object now 0x{0:X}" -f $objNow)
            $script:FlagSetOn = $objNow
        }
        [void](Write-ByteAt ($objNow + [UInt64]$FlagOffset) 1)
        if (-not $NoAngles -and $ViewAnglesRva -ne 0) {
            $va = Read-Bytes ($script:Base + [UInt64]$ViewAnglesRva) 12
            if ($null -ne $va) { [void](Write-Bytes ($objNow + [UInt64]$AnglesOffset) $va) }
        }
        Start-Sleep -Milliseconds $TickMs
    }
} finally {
    try {
        if ($script:PatchedAt -ne [UInt64]0 -and $script:OrigByte -ne 0xFF) {
            $cur = Read-Bytes $script:PatchedAt 1
            if ($null -ne $cur -and $cur[0] -eq 0xEB) {
                if (Write-ByteAt $script:PatchedAt $script:OrigByte) {
                    [void][NativeTP]::FlushInstructionCache($script:Proc, $script:PatchedAt, [IntPtr]1)
                    Write-Host "[tp] reset branch restored"
                }
            }
        }
        if ($script:FlagSetOn -ne [UInt64]0) {
            if (Write-ByteAt ($script:FlagSetOn + [UInt64]$FlagOffset) 0) { Write-Host "[tp] flag cleared" }
            else { Write-Warning "[tp] flag clear failed" }
        }
    } finally {
        [void][NativeTP]::CloseHandle($script:Proc)
        Write-Host "[tp] done"
    }
}
