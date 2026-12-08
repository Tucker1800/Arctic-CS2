#Requires -Version 5.1
param([string]$Root = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2', [switch]$Force)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path $Root)) { throw "repo not found: $Root" }
New-Item -ItemType Directory -Force (Join-Path $Root 'tools'), (Join-Path $Root 'src\rage') | Out-Null

$files = @{}

$files['tools\deploy.ps1'] = @'
param(
    [string]$Root = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2',
    [string]$Loader = 'C:\Users\Owner\Documents\Cheating\Arctic-Loader',
    [string]$Injector = 'C:\Users\Owner\Downloads\Injector-x64\Injector-x64.exe',
    [string]$Config = 'Beta',
    [switch]$SkipShip, [switch]$NoInject
)
$ErrorActionPreference = 'Stop'
$dll = Join-Path $Root "x64\$Config\ArcticCS2Internal-$Config.dll"
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) { throw 'vswhere missing - VS Build Tools not installed' }
$msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild not found' }
'[1/5] build'
& $msbuild (Join-Path $Root 'Arctic-CS2-Internal.sln') /m "/p:Configuration=$Config" /p:Platform=x64 /v:m /nologo
if ($LASTEXITCODE -ne 0) { throw "build failed: $LASTEXITCODE" }
if (-not (Test-Path $dll)) { throw "no dll at $dll" }
(Get-Item $dll).LastWriteTime = Get-Date
if (-not $SkipShip) {
    '[2/5] ship'
    Push-Location (Join-Path $Loader 'tools')
    try { & (Join-Path $Loader 'tools\ship2.ps1') } finally { Pop-Location }
    if ($LASTEXITCODE -ne 0) { throw "ship failed: $LASTEXITCODE" }
} else { '[2/5] ship skipped' }
'[3/5] stage'
Copy-Item (Join-Path $Loader 'dist\payload\ArcticCS2Internal.dll') (Join-Path $Loader "dist\payload\CS2-Internal-$Config.dll") -Force
if ($NoInject) { '[4/5] inject skipped'; return }
'[4/5] inject'
$out = & $Injector $dll cs2.exe 2>&1
$out
if ($LASTEXITCODE -ne 0) { throw "inject failed: $LASTEXITCODE" }
'[5/5] base'
$m = [regex]::Match(($out -join "`n"), 'Mapped DLL at ([0-9A-Fa-f]+)')
if (-not $m.Success) { throw 'no base in injector output' }
$base = '0x' + $m.Groups[1].Value.ToUpper()
New-Item -ItemType Directory -Force (Join-Path $Root 'work') | Out-Null
Set-Content (Join-Path $Root 'work\last-base.txt') $base
"base $base  (pid $((Get-Process cs2).Id))"
'@

$files['tools\toggle.ps1'] = @'
param(
    [Parameter(Mandatory)][string]$Rva,
    [ValidateSet('byte','int32','float')][string]$Kind = 'byte',
    [string]$Value, [switch]$Read, [int]$ProcessId = 0,
    [string]$Root = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2'
)
$ErrorActionPreference = 'Stop'
if (-not $ProcessId) { $ProcessId = (Get-Process cs2).Id }
$bf = Join-Path $Root 'work\last-base.txt'
if (-not (Test-Path $bf)) { throw 'no base recorded - run deploy.ps1 first' }
$img = [uint64]::Parse(((Get-Content $bf).Trim() -replace '^0x',''), 'HexNumber')
$addr = $img + [uint64]::Parse(($Rva -replace '^0x',''), 'HexNumber')
if (-not ('RageMem' -as [type])) {
Add-Type -TypeDefinition @"
using System; using System.Runtime.InteropServices;
public static class RageMem {
  [DllImport("kernel32.dll",SetLastError=true)] static extern IntPtr OpenProcess(uint a,bool i,int p);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
  [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr h,ulong a,byte[] b,UIntPtr s,out UIntPtr g);
  [DllImport("kernel32.dll")] static extern bool WriteProcessMemory(IntPtr h,ulong a,byte[] b,UIntPtr s,out UIntPtr g);
  static IntPtr Open(int p,bool w){ var h=OpenProcess(0x10u|(w?0x28u:0u),false,p);
    if(h==IntPtr.Zero) throw new Exception("OpenProcess "+Marshal.GetLastWin32Error()); return h; }
  public static byte[] Read(int p,ulong a,int n){ var h=Open(p,false); try{ var b=new byte[n]; UIntPtr g;
    if(!ReadProcessMemory(h,a,b,(UIntPtr)(uint)n,out g)) throw new Exception("RPM "+Marshal.GetLastWin32Error()); return b; }
    finally{CloseHandle(h);} }
  public static void Write(int p,ulong a,byte[] d){ var h=Open(p,true); try{ UIntPtr g;
    if(!WriteProcessMemory(h,a,d,(UIntPtr)(uint)d.Length,out g)) throw new Exception("WPM "+Marshal.GetLastWin32Error()); }
    finally{CloseHandle(h);} }
}
"@
}
function Dec([string]$k,[byte[]]$b){ switch($k){ 'byte'{[int]$b[0]} 'int32'{[BitConverter]::ToInt32($b,0)} 'float'{[BitConverter]::ToSingle($b,0)} } }
function Enc([string]$k,$v){ switch($k){ 'byte'{,[byte[]]@([byte]$v)} 'int32'{,[byte[]][BitConverter]::GetBytes([int]$v)} 'float'{,[byte[]][BitConverter]::GetBytes([single]$v)} } }
$size = if ($Kind -eq 'byte') { 1 } else { 4 }
$before = Dec $Kind ([RageMem]::Read($ProcessId,$addr,$size))
if ($Read) { '{0} {1} = {2}' -f $Rva,$Kind,$before; return }
if ($null -eq $Value) { throw '-Value required unless -Read' }
[RageMem]::Write($ProcessId,$addr,(Enc $Kind $Value))
Start-Sleep -Milliseconds 150
$after = Dec $Kind ([RageMem]::Read($ProcessId,$addr,$size))
'{0} {1}: {2} -> {3}{4}' -f $Rva,$Kind,$before,$after,$(if($after -eq [double]$Value){''}else{'  (reverted)'})
'@

$files['tools\wire.ps1'] = @'
param([string]$File = 'src\rage\RageBot.hpp', [switch]$WhatIf)
$ErrorActionPreference = 'Stop'
$path = (Resolve-Path $File).Path
$t = Get-Content $path -Raw
if ($t -match 'RageFeatures\.hpp') { 'already wired'; return }
$anchors = @{ include = '(?m)^#include '; aa = '(?m)^    if \(aa\) \{'; stop = '(?m)^    if \(noRecoil\) \{' }
foreach ($k in $anchors.Keys) { if ($t -notmatch $anchors[$k]) { throw "anchor '$k' not found - not writing" } }
$lastInc = [regex]::Matches($t, '(?m)^#include [^\r\n]*\r?\n')
if ($lastInc.Count -eq 0) { throw 'no includes found' }
$at = $lastInc[$lastInc.Count-1].Index + $lastInc[$lastInc.Count-1].Length
$t = $t.Insert($at, "#include `"rage/RageFeatures.hpp`"`r`n")
$call = "    static rf::Samples rfSamples;`r`n    rf::PushSample(rfSamples, angles[1]);`r`n    if (rf::cfg.autostop) rf::AutoStop(fwd, side, vel2d);`r`n    if (rf::cfg.resolver && target) angles[1] = rf::Resolve(angles[1], rfSamples, vel2d, onGround);`r`n"
$t = $t -replace '(?m)^    if \(aa\) \{', ($call + '    if (aa) {')
if ($WhatIf) { $t -split "`n" | Select-String 'rf::|RageFeatures' | ForEach-Object { $_.Line }; return }
Copy-Item $path "$path.bak_wire" -Force
Set-Content $path $t -NoNewline
'wired - build to confirm, then delete the .bak_wire if it compiles'
'@

$files['src\rage\RageFeatures.hpp'] = @'
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <climits>

namespace rf {

inline float Wrap180(float a){ while(a>180.f)a-=360.f; while(a<-180.f)a+=360.f; return a; }
inline float Clampf(float v,float lo,float hi){ return v<lo?lo:(v>hi?hi:v); }

struct Cfg {
    bool  resolver=true, backtrack=true, multipoint=true, autowall=true, autostop=true, dt=true;
    int   resMode=2, btTicks=12, minDamage=1, hitchance=80, dtCharge=2;
    float mpScale=0.6f, stopSpeed=34.f;
};
inline Cfg cfg;

struct Samples { float yaw[8]{}; int n=0; };
inline void PushSample(Samples& s,float y){
    if(s.n<8){ s.yaw[s.n++]=y; return; }
    for(int i=1;i<8;i++) s.yaw[i-1]=s.yaw[i];
    s.yaw[7]=y;
}
inline float Resolve(float realYaw,const Samples& s,float vel2d,bool onGround){
    if(!cfg.resolver||cfg.resMode==0) return realYaw;
    if(onGround&&vel2d<1.f) return realYaw;
    int flips=0;
    for(int i=2;i<s.n