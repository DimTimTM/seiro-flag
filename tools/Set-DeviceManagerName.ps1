<#
.SYNOPSIS
  Shows SEIRO FLAG under its own name in Windows Device Manager: "SEIRO FLAG (COMx)".

.DESCRIPTION
  Windows names USB serial devices from its built-in driver ("USB Serial Device (COMx)").
  This script sets the Device Manager friendly name of every connected SEIRO FLAG
  (USB 1209:0001) through the official SetupAPI. Run it once per PC, as Administrator.
  The name stays for that unit on any USB port (the device reports a unique serial number).
  It does not install drivers and does not affect SimHub.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Set-DeviceManagerName.ps1
#>
param([string]$Name = 'SEIRO FLAG', [string]$VidPid = 'VID_1209&PID_0001')

$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
  Write-Host 'Run this script as Administrator (right click > Run as administrator).' -ForegroundColor Yellow
  exit 1
}

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class SeiroSetupApi {
  [StructLayout(LayoutKind.Sequential)]
  public struct SP_DEVINFO_DATA { public int cbSize; public Guid ClassGuid; public int DevInst; public IntPtr Reserved; }
  [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
  static extern IntPtr SetupDiGetClassDevs(IntPtr classGuid, string enumerator, IntPtr hwnd, int flags);
  [DllImport("setupapi.dll", SetLastError = true)]
  static extern bool SetupDiEnumDeviceInfo(IntPtr set, int index, ref SP_DEVINFO_DATA data);
  [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
  static extern bool SetupDiGetDeviceInstanceId(IntPtr set, ref SP_DEVINFO_DATA data, StringBuilder id, int size, out int required);
  [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
  static extern bool SetupDiGetDeviceRegistryProperty(IntPtr set, ref SP_DEVINFO_DATA data, int prop, out int regType, byte[] buf, int size, out int required);
  [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
  static extern bool SetupDiSetDeviceRegistryProperty(IntPtr set, ref SP_DEVINFO_DATA data, int prop, byte[] buf, int size);
  [DllImport("setupapi.dll")] static extern bool SetupDiDestroyDeviceInfoList(IntPtr set);
  const int DIGCF_PRESENT = 0x2, DIGCF_ALLCLASSES = 0x4, SPDRP_FRIENDLYNAME = 0x0C;

  static string Get(IntPtr set, ref SP_DEVINFO_DATA d, int prop) {
    byte[] buf = new byte[1024]; int t, req;
    if (!SetupDiGetDeviceRegistryProperty(set, ref d, prop, out t, buf, buf.Length, out req)) return "";
    return Encoding.Unicode.GetString(buf, 0, Math.Max(0, req - 2)).TrimEnd('\0');
  }

  public static string Rename(string vidPid, string name) {
    StringBuilder log = new StringBuilder();
    IntPtr set = SetupDiGetClassDevs(IntPtr.Zero, "USB", IntPtr.Zero, DIGCF_PRESENT | DIGCF_ALLCLASSES);
    SP_DEVINFO_DATA d = new SP_DEVINFO_DATA(); d.cbSize = Marshal.SizeOf(d);
    for (int i = 0; SetupDiEnumDeviceInfo(set, i, ref d); i++) {
      StringBuilder id = new StringBuilder(512); int req;
      if (!SetupDiGetDeviceInstanceId(set, ref d, id, id.Capacity, out req)) continue;
      string inst = id.ToString().ToUpperInvariant();
      if (!inst.Contains(vidPid.ToUpperInvariant())) continue;
      string old = Get(set, ref d, SPDRP_FRIENDLYNAME);
      string com = "";
      int p = old.LastIndexOf("(COM");
      if (p >= 0) com = " " + old.Substring(p);
      string newName = name + com;
      byte[] val = Encoding.Unicode.GetBytes(newName + "\0");
      bool ok = SetupDiSetDeviceRegistryProperty(set, ref d, SPDRP_FRIENDLYNAME, val, val.Length);
      log.AppendLine((ok ? "OK   " : "FAIL ") + inst + " : '" + old + "' -> '" + newName + "'" + (ok ? "" : " (error " + Marshal.GetLastWin32Error() + ")"));
    }
    SetupDiDestroyDeviceInfoList(set);
    return log.ToString();
  }
}
'@

$r = [SeiroSetupApi]::Rename($VidPid, $Name)
if (-not $r) { Write-Host 'SEIRO FLAG is not connected.' -ForegroundColor Yellow; exit 2 }
Write-Host $r
Write-Host 'Done. Re-open Device Manager to see the new name.' -ForegroundColor Green
