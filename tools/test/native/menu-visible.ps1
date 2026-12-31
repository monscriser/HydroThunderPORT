param([string]$Plan,[string]$Out,[string]$Data="$PSScriptRoot/runs/tracks/data",[string]$Cvars='',[string]$Arg='--ht_direct_launch=true')
# Same as menu.ps1 but VISIBLE: the old renderer photographs black off screen. Warn the user first.
if (Get-Process hydrothunder -ErrorAction SilentlyContinue) { throw 'running' }
$src=(Resolve-Path $Data).Path; New-Item -ItemType Directory $Out -Force|Out-Null; $Out=(Resolve-Path $Out).Path
if($Arg -like '*direct*'){$env:HT_BOOT_TEST='1'}; $env:HT_TEST_CVARS='ht_write_logs=true'+$Cvars; $set="$PSScriptRoot/runs/tracks/settings"; New-Item -ItemType Directory $set -Force|Out-Null; $env:HT_SETTINGS_ROOT=$set
Add-Type -ReferencedAssemblies System.Drawing @'
using System;using System.Runtime.InteropServices;using System.Drawing;
public static class L{
 [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]struct SI{public int cb;public string a,desktop,c;public int x,y,w,h,e,f,g,flags;public short show,n;public IntPtr r,i,o,q;}
 [StructLayout(LayoutKind.Sequential)]struct PI{public IntPtr p,t;public int pid,tid;}
 [StructLayout(LayoutKind.Sequential)]public struct R{public int l,t,r,b;}
 delegate bool CB(IntPtr w,IntPtr c);
 [DllImport("user32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern IntPtr CreateDesktop(string n,IntPtr a,IntPtr b,uint f,uint acc,IntPtr s);
 [DllImport("user32.dll")]static extern bool CloseDesktop(IntPtr d);
 [DllImport("user32.dll",SetLastError=true)]static extern bool SetThreadDesktop(IntPtr d);
 [DllImport("user32.dll")]static extern bool EnumDesktopWindows(IntPtr d,CB c,IntPtr x);
 [DllImport("user32.dll")]static extern int GetWindowThreadProcessId(IntPtr h,out int pid);
 [DllImport("user32.dll")]static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")]static extern bool GetWindowRect(IntPtr h,out R r);
 [DllImport("user32.dll")]static extern bool RedrawWindow(IntPtr h,IntPtr r,IntPtr g,uint f);
 [DllImport("user32.dll")]static extern bool PrintWindow(IntPtr h,IntPtr dc,uint f);
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern bool CreateProcess(string app,System.Text.StringBuilder c,IntPtr a,IntPtr b,bool i,uint f,IntPtr e,string dir,ref SI s,out PI p);
 
 public static string Run(string exe,string dir,string outDir,string args,string plan){string res="";string n="HydroMenu"+Guid.NewGuid().ToString("N");
  var d=IntPtr.Zero;var s=new SI{cb=Marshal.SizeOf(typeof(SI))};PI p;string inp=System.IO.Path.Combine(dir,"ht_test_input.txt");System.IO.File.WriteAllText(inp,"0 0 0 0 0 0 0 0");
  if(!CreateProcess(exe,new System.Text.StringBuilder("\""+exe+"\" "+args),IntPtr.Zero,IntPtr.Zero,false,0,IntPtr.Zero,dir,ref s,out p))return "start failed";
  var proc=System.Diagnostics.Process.GetProcessById(p.pid);
  var t=new System.Threading.Thread(()=>{int k=0;
   foreach(var raw in plan.Split(',')){if(proc.HasExited){res+=" exited at "+k;break;}string x=raw.Trim();
    if(x.StartsWith("w")){System.Threading.Thread.Sleep(int.Parse(x.Substring(1)));continue;}
    if(x=="P"){EnumDesktopWindows(d,(w,c)=>{int o;GetWindowThreadProcessId(w,out o);R r;GetWindowRect(w,out r);if(o!=p.pid||!IsWindowVisible(w)||r.r-r.l<400)return true;
      using(var b=new Bitmap(r.r-r.l,r.b-r.t)){using(var g=Graphics.FromImage(b)){g.CopyFromScreen(r.l,r.t,0,0,b.Size);}b.Save(System.IO.Path.Combine(outDir,(k++).ToString("00")+".png"));}return false;},IntPtr.Zero);continue;}
    if(x.StartsWith("G")){var v=x.Substring(1).Split('/');System.IO.File.WriteAllText(inp,"0 "+v[0]+" 0 0 "+v[1]+" 0 0 0");continue;}
    int bt=x=="A"?4096:x=="S"?16:x=="B"?8192:x=="U"?1:x=="D"?2:x=="L"?4:x=="R"?8:x=="K"?32:int.Parse(x);
    System.IO.File.WriteAllText(inp,bt+" 0 0 0 0 0 0 0");System.Threading.Thread.Sleep(150);System.IO.File.WriteAllText(inp,"0 0 0 0 0 0 0 0");System.Threading.Thread.Sleep(900);
   }});
  t.Start();t.Join();try{proc.Kill();proc.WaitForExit();}catch{}return "ok"+res;}
}
'@

[L]::Run("$src\hydrothunder.exe",$src,$Out,$Arg,$Plan)
