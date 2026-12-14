<#
  Reference decode of Smacker movies with the game's own Smackw32.dll (RAD Smacker, 32-bit).
  Must run in 32-bit PowerShell:
    C:\Windows\SysWOW64\WindowsPowerShell\v1.0\powershell.exe -File SmackRef.ps1 <out dir> <movie.smk>...
  For each movie writes <out>\<name>.ref.txt: one line per frame "frame crcPixels crcPalette",
  and <out>\<name>.f<N>.raw (indexed pixels) + .pal (768 bytes) for the frames listed in -Dump.
#>
param([string]$Out, [int[]]$Dump = @(0), [Parameter(ValueFromRemainingArguments)][string[]]$Movies)
$ErrorActionPreference = 'Stop'
if ([IntPtr]::Size -ne 4) { throw 'run this in 32-bit PowerShell (SysWOW64)' }
$dll = Join-Path (Split-Path $PSScriptRoot -Parent) 'bin\Smackw32.dll'
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class Smk {
  [DllImport(@"$dll", EntryPoint="_SmackOpen@12", CharSet=CharSet.Ansi)] public static extern IntPtr Open(string name, uint flags, uint extra);
  [DllImport(@"$dll", EntryPoint="_SmackToBuffer@28")] public static extern void ToBuffer(IntPtr s, uint left, uint top, uint pitch, uint h, IntPtr buf, uint flags);
  [DllImport(@"$dll", EntryPoint="_SmackDoFrame@4")] public static extern uint DoFrame(IntPtr s);
  [DllImport(@"$dll", EntryPoint="_SmackNextFrame@4")] public static extern void NextFrame(IntPtr s);
  [DllImport(@"$dll", EntryPoint="_SmackClose@4")] public static extern void Close(IntPtr s);
  static uint[] T;
  public static uint Crc(byte[] b, int off, int len) {
    if (T == null) { T = new uint[256]; for (uint i = 0; i < 256; i++) { uint c = i; for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1; T[i] = c; } }
    uint r = 0xFFFFFFFFu; for (int i = off; i < off + len; i++) r = T[(r ^ b[i]) & 0xFF] ^ (r >> 8); return r ^ 0xFFFFFFFFu;
  }
}
"@
New-Item -ItemType Directory -Force $Out | Out-Null
foreach ($m in $Movies) {
  $s = [Smk]::Open($m, 0, 0)
  if ($s -eq [IntPtr]::Zero) { Write-Output "OPEN FAILED $m"; continue }
  $w = [Runtime.InteropServices.Marshal]::ReadInt32($s, 4); $h = [Runtime.InteropServices.Marshal]::ReadInt32($s, 8)
  $n = [Runtime.InteropServices.Marshal]::ReadInt32($s, 12)
  $buf = [Runtime.InteropServices.Marshal]::AllocHGlobal($w * $h)
  [Smk]::ToBuffer($s, 0, 0, $w, $h, $buf, 0)
  $px = New-Object byte[] ($w * $h); $pal = New-Object byte[] 768
  $name = [IO.Path]::GetFileNameWithoutExtension($m)
  $lines = New-Object Collections.Generic.List[string]
  for ($i = 0; $i -lt $n; $i++) {
    [void][Smk]::DoFrame($s)
    [Runtime.InteropServices.Marshal]::Copy($buf, $px, 0, $px.Length)
    [Runtime.InteropServices.Marshal]::Copy([IntPtr]($s.ToInt64() + 108), $pal, 0, 768)
    $lines.Add(('{0} {1:x8} {2:x8}' -f $i, [Smk]::Crc($px, 0, $px.Length), [Smk]::Crc($pal, 0, 768)))
    if ($Dump -contains $i) {
      [IO.File]::WriteAllBytes((Join-Path $Out "$name.f$i.raw"), $px)
      [IO.File]::WriteAllBytes((Join-Path $Out "$name.f$i.pal"), $pal)
    }
    if ($i -lt $n - 1) { [Smk]::NextFrame($s) }
  }
  [IO.File]::WriteAllLines((Join-Path $Out "$name.ref.txt"), $lines)
  [Smk]::Close($s); [Runtime.InteropServices.Marshal]::FreeHGlobal($buf)
  Write-Output ("{0} {1}x{2} frames={3}" -f $name, $w, $h, $n)
}
