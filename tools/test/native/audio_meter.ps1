# Windows PowerShell 5.1. While the jobs run, mutes every game started from a folder below Root and writes how loud it is
# (peak before the mute, 0 to 1) to <case>/sound.csv, 20 times a second.
param([Parameter(Mandatory)][string]$Root,[Parameter(Mandatory)]$Jobs)
Add-Type @'
using System;using System.Collections.Generic;using System.Runtime.InteropServices;
public static class HtMeter{
 [ComImport,Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")]class Enumerator{}
 [Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]interface IEnumerator{int EnumAudioEndpoints(int f,int m,out IntPtr c);int GetDefaultAudioEndpoint(int flow,int role,out IDevice d);}
 [Guid("D666063F-1587-4E43-81F1-B948E807363F"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]interface IDevice{int Activate(ref Guid id,int ctx,IntPtr p,[MarshalAs(UnmanagedType.IUnknown)]out object o);}
 [Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]interface IManager{int A(IntPtr a,int b,out IntPtr c);int B(IntPtr a,int b,out IntPtr c);int GetSessionEnumerator(out ISessions s);}
 [Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]interface ISessions{int GetCount(out int n);int GetSession(int i,[MarshalAs(UnmanagedType.IUnknown)]out object s);}
 [Guid("BFB7FF88-7239-4FC9-8FA2-07C950BE9C6D"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]interface ISession2{int a();int b();int c();int d();int e();int f();int g();int h();int i();int j();int k();int GetProcessId(out int pid);}
 [Guid("C02216F6-8C67-4B5B-9D00-D008E73E0064"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]interface IMeter{int GetPeakValue(out float v);}
 [Guid("87CE5498-68D6-44E5-9215-6DA47EF883D8"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]interface IVolume{int a(float v,ref Guid g);int b(out float v);int SetMute(bool m,ref Guid g);int GetMute(out bool m);}
 static ISessions Sessions(){IDevice d;((IEnumerator)new Enumerator()).GetDefaultAudioEndpoint(0,1,out d);object o;var id=typeof(IManager).GUID;d.Activate(ref id,23,IntPtr.Zero,out o);ISessions s;((IManager)o).GetSessionEnumerator(out s);return s;}
 // pid -> loudest of its sessions. Mutes each one.
 public static Dictionary<int,float> Read(int[] pids){var r=new Dictionary<int,float>();var s=Sessions();int n;s.GetCount(out n);var g=Guid.Empty;
  for(int i=0;i<n;i++){object o;s.GetSession(i,out o);int pid;((ISession2)o).GetProcessId(out pid);if(Array.IndexOf(pids,pid)<0)continue;
   ((IVolume)o).SetMute(true,ref g);float v;((IMeter)o).GetPeakValue(out v);float old;r.TryGetValue(pid,out old);r[pid]=Math.Max(old,v);}
  return r;}
}
'@
$root=(Resolve-Path -LiteralPath $Root).Path.TrimEnd('\')+'\'
$cases=@{};$look=[DateTime]::MinValue
while($Jobs | Where-Object State -eq 'Running'){
  if(([DateTime]::UtcNow-$look).TotalSeconds -gt 1){
    $look=[DateTime]::UtcNow
    foreach($p in Get-Process hydrothunder -ErrorAction SilentlyContinue){
      if(!$cases.ContainsKey($p.Id) -and $p.Path -and $p.Path.StartsWith($root,[StringComparison]::OrdinalIgnoreCase)){
        $cases[$p.Id]=$root+$p.Path.Substring($root.Length).Split('\')[0]+'\sound.csv'
      }
    }
  }
  if($cases.Count){
    $now=[DateTime]::Now.ToString('HH:mm:ss.fff')
    try{$levels=[HtMeter]::Read([int[]]$cases.Keys)}catch{Start-Sleep -Milliseconds 500;continue}
    foreach($id in $levels.Keys){[IO.File]::AppendAllText($cases[$id],"$now,"+$levels[$id].ToString('0.00000',[Globalization.CultureInfo]::InvariantCulture)+"`n")}
  }
  Start-Sleep -Milliseconds 45
}
