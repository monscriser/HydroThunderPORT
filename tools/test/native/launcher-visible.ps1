param([string]$Tabs='0,1,5')
if (Get-Process hydrothunder -ErrorAction SilentlyContinue) { throw 'running' }
$src=(Get-ChildItem "$PSScriptRoot/runs" -Directory -Filter '2*' | Sort-Object Name | Select-Object -Last 1).FullName+'/n2/data'
$env:HT_BOOT_TEST=$null; $env:HT_TEST_CVARS=$null; $env:HT_SETTINGS_ROOT="$PSScriptRoot/runs/launcher-settings"
Add-Type -AssemblyName System.Drawing
Add-Type 'using System;using System.Runtime.InteropServices;public static class V{[StructLayout(LayoutKind.Sequential)]public struct R{public int l,t,r,b;}[DllImport("user32.dll")]public static extern bool SetProcessDPIAware();[DllImport("user32.dll")]public static extern bool GetWindowRect(IntPtr h,out R r);[DllImport("user32.dll")]public static extern bool SetForegroundWindow(IntPtr h);[DllImport("user32.dll")]public static extern bool SetWindowPos(IntPtr h,IntPtr a,int x,int y,int w,int c,uint f);}'
[void][V]::SetProcessDPIAware()
foreach($t in $Tabs.Split(',')){
  $env:HT_LAUNCHER_TAB=$t
  $p=Start-Process "$src/hydrothunder.exe" '--ht_import_on_start=true' -WorkingDirectory $src -PassThru
  Start-Sleep 8; $p.Refresh(); $h=$p.MainWindowHandle
  [void][V]::SetWindowPos($h,[IntPtr](-1),0,0,0,0,3); [void][V]::SetForegroundWindow($h); Start-Sleep 2
  $r=New-Object V+R; [void][V]::GetWindowRect($h,[ref]$r)
  $b=New-Object Drawing.Bitmap ($r.r-$r.l),($r.b-$r.t); $g=[Drawing.Graphics]::FromImage($b); $g.CopyFromScreen($r.l,$r.t,0,0,$b.Size); $b.Save("$PSScriptRoot/launcher-$t.png"); $g.Dispose(); "$t $($b.Width)x$($b.Height)"
  if(!$p.HasExited){$p.Kill();$p.WaitForExit()}
}
