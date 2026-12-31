param([string]$Plan,[string]$Out,[string]$Data="$PSScriptRoot/runs/tracks/data",[string]$Cvars='',[string]$Arg='--ht_direct_launch=true',[switch]$FinishRace,[switch]$ParallelBench)
# The launcher on a desktop of its own (nothing on the user's screen), photographed with PrintWindow.
$src=(Resolve-Path -LiteralPath $Data).Path
if($ParallelBench){
  $ErrorActionPreference='Stop'
  if(!$FinishRace -or $Arg -ne '--ht_direct_launch=true' -or
     !(Test-Path -LiteralPath "$src/ht-bench-only.txt" -PathType Leaf) -or
     (Test-Path -LiteralPath "$src/logs") -or (Test-Path -LiteralPath $Out)){
    throw 'Parallel runs require a new case and a private test copy'
  }
  # Atomic reservation. A second worker must never write the same input file.
  $reservation=[IO.File]::Open("$src/ht-worker.lock",'CreateNew','Write','None')
  $reservation.Close()
} elseif(Get-Process hydrothunder -ErrorAction SilentlyContinue){throw 'running'}
New-Item -ItemType Directory $Out -Force|Out-Null
$Out=(Resolve-Path -LiteralPath $Out).Path
if($Arg -like '*direct*'){$env:HT_BOOT_TEST='1'}
$env:HT_TEST_CVARS='ht_write_logs=true'+$Cvars
$set=if($FinishRace){"$Out/settings"}else{"$PSScriptRoot/runs/tracks/settings"}
if($FinishRace){New-Item -ItemType Directory $set -ErrorAction Stop|Out-Null}
else{New-Item -ItemType Directory $set -Force|Out-Null}
if(Test-Path -LiteralPath "$src/bench-settings"){Copy-Item "$src/bench-settings/*" $set -Recurse}
$env:HT_SETTINGS_ROOT=$set
Add-Type -ReferencedAssemblies System.Drawing @'
using System;using System.Runtime.InteropServices;using System.Drawing;
public static class L{
 [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]struct SI{public int cb;public string a,desktop,c;public int x,y,w,h,e,f,g,flags;public short show,n;public IntPtr r,i,o,q;}
 [StructLayout(LayoutKind.Sequential)]struct PI{public IntPtr p,t;public int pid,tid;}
 [StructLayout(LayoutKind.Sequential)]public struct R{public int l,t,r,b;}
 [DllImport("kernel32.dll")]static extern void GetSystemTimePreciseAsFileTime(out long stamp);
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
 
 [DllImport("user32.dll")]static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern int GetClassName(IntPtr h,System.Text.StringBuilder name,int size);
 [DllImport("user32.dll")]static extern IntPtr GetDlgItem(IntPtr h,int id);
 static bool IsDialog(IntPtr w){var n=new System.Text.StringBuilder(64);GetClassName(w,n,64);return n.ToString()=="#32770";}
 // Presses a button of the folder dialog the game opened on the private desktop.
 static bool Dialog(IntPtr d,int pid,int button){bool sent=false;
  EnumDesktopWindows(d,(w,c)=>{int o;GetWindowThreadProcessId(w,out o);if(o!=pid||!IsWindowVisible(w)||!IsDialog(w))return true;
   var b=GetDlgItem(w,button);sent=b!=IntPtr.Zero&&PostMessage(b,0xF5,IntPtr.Zero,IntPtr.Zero);return false;},IntPtr.Zero);return sent;}
 [DllImport("kernel32.dll")]static extern bool GetExitCodeProcess(IntPtr handle,out uint code);
 public static string Run(string exe,string dir,string outDir,string args,string plan,bool finish){string res="";string n="HydroMenu"+Guid.NewGuid().ToString("N");
  var d=CreateDesktop(n,IntPtr.Zero,IntPtr.Zero,0,0x000F01FF,IntPtr.Zero);if(d==IntPtr.Zero)throw new Exception("desktop");var s=new SI{cb=Marshal.SizeOf(typeof(SI)),desktop=n};PI p;string inp=System.IO.Path.Combine(dir,"ht_test_input.txt");System.IO.File.WriteAllText(inp,"0 0 0 0 0 0 0 0");
  if(!CreateProcess(exe,new System.Text.StringBuilder("\""+exe+"\" "+args),IntPtr.Zero,IntPtr.Zero,false,0,IntPtr.Zero,dir,ref s,out p))return "start failed";
  var proc=System.Diagnostics.Process.GetProcessById(p.pid);
  var t=new System.Threading.Thread(()=>{SetThreadDesktop(d);int k=0;
   bool done=false;int keys=0;
   foreach(var raw in plan.Split(',')){if(proc.HasExited){res+=" exited at "+k;break;}string x=raw.Trim();
    if(finish && x=="CHECK"){done=System.IO.File.Exists(System.IO.Path.Combine(outDir,"finish.flag"));continue;}
    if(finish && x=="EXIT"){done=false;continue;}
    if(done)continue;
    // !<SDL scancode> taps a key (F1 58, F12 69, Return 40), "<text> types it, @<x>/<y> clicks in the window,
    // OK accepts the open folder dialog and NO cancels it.
    if(x.StartsWith("!")||x.StartsWith("\"")||x.StartsWith("@")){
      string say=x[0]=='!'?"key ":x[0]=='@'?"click ":"text ";
      System.IO.File.WriteAllText(System.IO.Path.Combine(dir,"ht_test_keys.txt"),(++keys)+" "+say+x.Substring(1).Replace('/',' ')+"\n");
      System.Threading.Thread.Sleep(700);continue;}
    if(x=="OK"||x=="NO"){res+=" "+x+"="+Dialog(d,p.pid,x=="OK"?1:2);System.Threading.Thread.Sleep(1200);continue;}
    if(x=="H" || x=="N"){System.IO.File.WriteAllText(inp,(x=="H"?"48":"0")+" 0 0 0 0 0 0 0");continue;}
    if(x.StartsWith("w")){System.Threading.Thread.Sleep(int.Parse(x.Substring(1)));continue;}
    // E06 T0..T9: alternate steering at 140/141 throttle (141 marks the steering sample in the poll log) on the private desktop.
    if(x.StartsWith("T")){
      EnumDesktopWindows(d,(w,c)=>{int o;GetWindowThreadProcessId(w,out o);R r;GetWindowRect(w,out r);if(o!=p.pid||!IsWindowVisible(w)||r.r-r.l<400)return true;
        using(var b=new Bitmap(r.r-r.l,r.b-r.t))
        using(var g=Graphics.FromImage(b))
        using(var small=new Bitmap(400,228))
        using(var mini=Graphics.FromImage(small)){
          var timer=System.Diagnostics.Stopwatch.StartNew();
          var frames=new System.Collections.Generic.List<Bitmap>();
          var times=new System.Collections.Generic.List<string>();
          long written=0; long start=0; bool sent=false,up=false;
          while(!sent || timer.ElapsedMilliseconds-start<700){
            if(!sent && timer.ElapsedMilliseconds>=350){
              start=timer.ElapsedMilliseconds;sent=true;
              GetSystemTimePreciseAsFileTime(out written);
              System.IO.File.WriteAllText(inp,"0 141 0 0 "+(int.Parse(x.Substring(1))%2==0?"-32000":"32000")+" 0 0 0");
            }
            if(sent&&!up&&timer.ElapsedMilliseconds-start>=220){System.IO.File.WriteAllText(inp,"0 140 0 0 0 0 0 0");up=true;}
            long a=timer.ElapsedMilliseconds;
            var h=g.GetHdc();bool ok=PrintWindow(w,h,2);g.ReleaseHdc(h);
            long end=timer.ElapsedMilliseconds;
            if(ok){mini.DrawImage(b,0,0,400,228);frames.Add((Bitmap)small.Clone());times.Add(a+","+end);}
            System.Threading.Thread.Sleep(4);
          }
          string dir2=System.IO.Path.Combine(outDir,x);
          System.IO.Directory.CreateDirectory(dir2);
          System.IO.File.WriteAllLines(dir2+"/times.csv",new[]{start.ToString()+","+DateTime.FromFileTime(written).ToString("yyyy-MM-dd HH:mm:ss.fffffff",System.Globalization.CultureInfo.InvariantCulture)});
          System.IO.File.AppendAllLines(dir2+"/times.csv",times);
          for(int j=0;j<frames.Count;j++){frames[j].Save(dir2+"/"+j+".png",System.Drawing.Imaging.ImageFormat.Png);frames[j].Dispose();}
        } return false;},IntPtr.Zero);continue;
    }
    if(x=="P"){EnumDesktopWindows(d,(w,c)=>{int o;GetWindowThreadProcessId(w,out o);R r;GetWindowRect(w,out r);if(o!=p.pid||!IsWindowVisible(w)||r.r-r.l<400)return true;
      using(var b=new Bitmap(r.r-r.l,r.b-r.t)){using(var g=Graphics.FromImage(b)){var h=g.GetHdc();PrintWindow(w,h,2);g.ReleaseHdc(h);}b.Save(System.IO.Path.Combine(outDir,(k++).ToString("00")+".png"));}return false;},IntPtr.Zero);continue;}
    // Q<mask> holds player 2 until the next command. 65536 simulates loss of the device.
    if(x.StartsWith("Q")){
      int mask=int.Parse(x.Substring(1));
      if(mask<0 || mask>65536)throw new ArgumentOutOfRangeException("mask");
      System.IO.File.WriteAllText(inp,"0 0 "+mask+" 0 0 0 0 0");continue;
    }
    // J<slot>[/<mask>] taps a button of any player, A by default.
    if(x.StartsWith("J")){var f=new int[16];var ja=x.Substring(1).Split('/');f[new[]{0,2,8,12}[int.Parse(ja[0])]]=ja.Length>1?int.Parse(ja[1]):4096;System.IO.File.WriteAllText(inp,string.Join(" ",f));System.Threading.Thread.Sleep(200);System.IO.File.WriteAllText(inp,"0 0 0 0 0 0 0 0");System.Threading.Thread.Sleep(350);continue;}
    if(x=="V"){System.IO.File.WriteAllText(inp,"0 255 0 255 0 0 1800 0 0 255 -2000 0 0 255 2400 0");continue;}
    if(x.StartsWith("G")){var v=x.Substring(1).Split('/');System.IO.File.WriteAllText(inp,"0 "+v[0]+" 0 0 "+v[1]+" 0 0 0");continue;}
    int bt=x=="A"?4096:x=="S"?16:x=="B"?8192:x=="U"?1:x=="D"?2:x=="L"?4:x=="R"?8:x=="K"?32:int.Parse(x);
    System.IO.File.WriteAllText(inp,bt+" 0 0 0 0 0 0 0");System.Threading.Thread.Sleep(150);System.IO.File.WriteAllText(inp,"0 0 0 0 0 0 0 0");System.Threading.Thread.Sleep(900);
   }});
  t.Start();t.Join();
  if(finish && proc.WaitForExit(10000)){
    uint code;bool ok=GetExitCodeProcess(p.p,out code);CloseDesktop(d);
    return "exit "+(ok?code.ToString():"?")+res;
  }
  try{proc.Kill();proc.WaitForExit();}catch{}CloseDesktop(d);return (finish?"timeout":"ok")+res;}
}
'@

[L]::Run("$src\hydrothunder.exe",$src,$Out,$Arg,$Plan,[bool]$FinishRace)
