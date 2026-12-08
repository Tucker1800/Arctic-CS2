Set-Content tools\toggle.ps1 -Encoding ASCII @'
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
