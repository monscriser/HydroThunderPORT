# GPU cost of one configuration, measured inside a race (Windows + NVIDIA).
# Isolated copy outputs/_teste_modern/game-test, virtual pad (HT_BOOT_TEST),
# throttle held with steering taps. Logs board power/clocks/utilization with
# nvidia-smi and the game's own [ht-present] FPS, over the race only.
# Use -IsolatedDesktop with an explicit sandbox for focus-free comparisons.
# -Native uses the native renderer, and -ThreadProfile samples per-thread CPU time.
# -MemorySnapshot collects resident pages after the timed replay.
# -CaptureHud requires the experimental timer-hud-capture renderer and is diagnostic.
param([Parameter(Mandatory)][string]$Name,[string]$Set='',[string]$Cvars='',[string]$OutRoot='',
      [int]$MenuSeconds=75,[string]$StillShots='',[string]$RaceShots='50,130',[int]$RaceSeconds=55,[int]$SkipSeconds=20,[string]$DrivePlan='normal',[switch]$Visible,[string]$Sandbox='',
      [ValidatePattern('^[a-z0-9_]+$')][string]$ExpectedTrack,[switch]$IsolatedDesktop,[switch]$Native,[switch]$ThreadProfile,[switch]$MemorySnapshot,[switch]$CaptureHud)
$ErrorActionPreference='Stop'
if(($Native -or $ThreadProfile -or $MemorySnapshot) -and !$IsolatedDesktop){throw '-Native, -ThreadProfile e -MemorySnapshot exigem -IsolatedDesktop.'}
if($Native -and $ExpectedTrack){throw 'A detecção de cena do Native não identifica a pista.'}
if($IsolatedDesktop -and ($Visible -or !$Sandbox)){throw '-IsolatedDesktop exige sandbox explícita e janela minimizada.'}
if($IsolatedDesktop -and (Get-Process hydrothunder -ErrorAction SilentlyContinue)){throw 'Já existe uma sessão do jogo em execução.'}
if($IsolatedDesktop -and ($RaceSeconds-$SkipSeconds -lt 22)){throw 'Reserve pelo menos 22 s de medição no desktop isolado.'}
if($CaptureHud -and (!$Native -or $RaceSeconds -lt 30)){throw '-CaptureHud exige Native e pelo menos 30 s de corrida.'}
$inv=[Globalization.CultureInfo]::InvariantCulture
$project=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$workspace=Split-Path (Split-Path $project -Parent) -Parent
if(!$Sandbox){$Sandbox=Join-Path $workspace 'outputs/_teste_modern/game-test'}
$Sandbox=(Resolve-Path -LiteralPath $Sandbox).Path
if(!$OutRoot){$OutRoot=Join-Path $workspace 'outputs/_teste_gpu'}
$out=Join-Path $OutRoot $Name
if(Test-Path -LiteralPath $out){throw "Já existe uma execução em $out."}
New-Item -ItemType Directory -Path $out | Out-Null
$settings=Join-Path $OutRoot 'settings'   # frame generation stays off here
New-Item -ItemType Directory -Force $settings | Out-Null
@('HT-LS-2','0','2','0','0') | Set-Content -LiteralPath (Join-Path $settings 'lossless-scaling.txt') -Encoding ASCII
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
# -Visible: keep the game in front (old runs). Default: minimized, virtual pad only (04/11: the game keeps racing without focus).
Add-Type @'
using System;using System.Runtime.InteropServices;
public static class GrWin{[DllImport("user32.dll")]public static extern bool SetForegroundWindow(IntPtr h);[DllImport("user32.dll")]public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")]public static extern int GetWindowThreadProcessId(IntPtr h,out int pid);
[DllImport("user32.dll")]public static extern bool IsIconic(IntPtr h);
[DllImport("user32.dll")]public static extern bool ShowWindowAsync(IntPtr h,int command);
[DllImport("kernel32.dll")]static extern bool SetProcessInformation(IntPtr h,int cls,ref PT info,int size);
[StructLayout(LayoutKind.Sequential)]public struct PT{public uint Version,ControlMask,StateMask;}
// Minimized/background processes get Windows 11 power throttling (EcoQoS); opt the game out so a minimized test runs at full speed.
public static bool NoThrottle(IntPtr h){var i=new PT{Version=1,ControlMask=1,StateMask=0};return SetProcessInformation(h,4,ref i,Marshal.SizeOf(typeof(PT)));}
public static bool Front(int pid){int p;GetWindowThreadProcessId(GetForegroundWindow(),out p);return p==pid;}}
'@
if ($IsolatedDesktop) {
Add-Type @'
using System;using System.Runtime.InteropServices;
public static class HthAbDesktop {
  [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)] struct Startup {
    public int cb; public string reserved, desktop, title;
    public int x,y,xSize,ySize,xChars,yChars,fill,flags;
    public short show, count; public IntPtr reserved2, stdin, stdout, stderr;
  }
  [StructLayout(LayoutKind.Sequential)] struct Child { public IntPtr process, thread; public int pid, tid; }
  delegate bool WindowCallback(IntPtr window, IntPtr context);
  [DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern IntPtr CreateDesktop(string name, IntPtr device, IntPtr devMode, uint flags, uint access, IntPtr security);
  [DllImport("user32.dll", SetLastError=true)] public static extern bool CloseDesktop(IntPtr desktop);
  [DllImport("user32.dll")] static extern bool EnumDesktopWindows(IntPtr desktop, WindowCallback callback, IntPtr context);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
  [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern bool CreateProcess(string app, System.Text.StringBuilder command, IntPtr processSecurity, IntPtr threadSecurity, bool inherit, uint flags, IntPtr environment, string directory, ref Startup startup, out Child child);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
  [DllImport("kernel32.dll")] static extern IntPtr OpenThread(uint access, bool inherit, int id);
  [DllImport("kernel32.dll")] static extern int GetThreadDescription(IntPtr handle, out IntPtr description);
  [DllImport("kernel32.dll")] static extern IntPtr LocalFree(IntPtr allocation);
  public static string ThreadName(int id) {
    IntPtr handle = OpenThread(0x0800, false, id);
    if (handle == IntPtr.Zero) return null;
    try {
      IntPtr description;
      if (GetThreadDescription(handle, out description) < 0 || description == IntPtr.Zero) return null;
      try { return Marshal.PtrToStringUni(description); }
      finally { LocalFree(description); }
    } finally { CloseHandle(handle); }
  }
  public static IntPtr Desktop(string name) {
    var handle = CreateDesktop(name, IntPtr.Zero, IntPtr.Zero, 0, 0x000F01FF, IntPtr.Zero);
    if (handle == IntPtr.Zero) throw new System.ComponentModel.Win32Exception();
    return handle;
  }
  public static IntPtr Window(IntPtr desktop, int pid) {
    IntPtr found = IntPtr.Zero;
    EnumDesktopWindows(desktop, (window, context) => {
      int owner; GetWindowThreadProcessId(window, out owner);
      if (owner != pid || !IsWindowVisible(window)) return true;
      found = window; return false;
    }, IntPtr.Zero);
    return found;
  }
  public static System.Diagnostics.Process Launch(string app, string directory, string desktop, bool native) {
    var startup = new Startup{cb=Marshal.SizeOf(typeof(Startup)), desktop=desktop, flags=1, show=7};
    var command = new System.Text.StringBuilder("\"" + app + "\" --ht_direct_launch=true" + (native ? " --gpu_plugin=native" : ""));
    Child child;
    if (!CreateProcess(app, command, IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, directory, ref startup, out child))
      throw new System.ComponentModel.Win32Exception();
    try { return System.Diagnostics.Process.GetProcessById(child.pid); }
    finally { CloseHandle(child.thread); CloseHandle(child.process); }
  }
  [DllImport("user32.dll")] public static extern int GetWindowThreadProcessId(IntPtr h, out int pid);
}
'@
}
$script:hudRequests = 0
if($CaptureHud){
    $hudOutput = Join-Path $out 'hud'
    New-Item -ItemType Directory -Path $hudOutput | Out-Null
    $hudRequest = Join-Path $sandbox 'ht_test_capture.txt'
    [IO.File]::WriteAllText($hudRequest,'0')
    $Cvars += ';native_x_renderer_test_capture_dir=' + $hudOutput.Replace('\','/')
}
$script:unfocused=0
$script:windowChecks=[ordered]@{ visible_requested=[bool]$Visible; minimized=0; restored=0; focused=0 }
$windowClock=[Diagnostics.Stopwatch]::StartNew()
$script:nextWindowCheck=0
$driveClock=[Diagnostics.Stopwatch]::new()
$driveSamples=[System.Collections.Generic.List[object]]::new()
$threadSamples = [Collections.Generic.List[object]]::new()
$script:threadProfileStart = $false
$script:threadProfileEnd = $false

function Record-ThreadTime($p, [string]$phase, [long]$ms) {
    foreach($thread in $p.Threads){
        try {
            $threadSamples.Add([pscustomobject]@{
                phase=$phase
                ms=$ms
                thread_id=$thread.Id
                name=[HthAbDesktop]::ThreadName($thread.Id)
                cpu_ms=$thread.TotalProcessorTime.TotalMilliseconds
            })
        } catch [System.ComponentModel.Win32Exception] {
            # A worker may exit between enumeration and sampling.
        } catch [System.InvalidOperationException] {
            # ProcessThread reports a missing thread using this exception.
        }
    }
}
# Ian 04/11: tests run minimized with the virtual pad (like UFC); -Visible restores the old focus-keeping run.
function Keep($p) {
    if($CaptureHud -and $driveClock.IsRunning -and !$p.HasExited -and $script:hudRequests -lt 2){
        $captureAt = if($script:hudRequests -eq 0){10000}else{27000}
        if($driveClock.ElapsedMilliseconds -ge $captureAt){
            $script:hudRequests++
            [IO.File]::WriteAllText($hudRequest,[string]$script:hudRequests)
        }
    }
    if ($driveClock.IsRunning -and !$p.HasExited -and $driveClock.ElapsedMilliseconds -ge $script:nextProcessSample) {
        $script:nextProcessSample = $driveClock.ElapsedMilliseconds + 250
        $p.Refresh()
        $ms = $driveClock.ElapsedMilliseconds
        $processSamples.Add([pscustomobject]@{ms=$ms;cpu_ms=$p.TotalProcessorTime.TotalMilliseconds;working_set_bytes=$p.WorkingSet64;private_bytes=$p.PrivateMemorySize64})
        if($ThreadProfile -and !$script:threadProfileStart -and $ms -ge $SkipSeconds*1000){
            Record-ThreadTime $p start $ms
            $script:threadProfileStart = $true
        }
        if($ThreadProfile -and !$script:threadProfileEnd -and $ms -ge $RaceSeconds*1000-600){
            Record-ThreadTime $p end $ms
            $script:threadProfileEnd = $true
        }
    }
    if ($p.HasExited -or $windowClock.ElapsedMilliseconds -lt $script:nextWindowCheck) { return }
    $script:nextWindowCheck = $windowClock.ElapsedMilliseconds + 250
    $p.Refresh()
    $window = if($IsolatedDesktop){[HthAbDesktop]::Window($desktop,$p.Id)}else{$p.MainWindowHandle}
    if ($window -eq [IntPtr]::Zero) { return }
    $focused = [GrWin]::Front($p.Id)
    if ($Visible) {
        if (!$focused) {
            $script:unfocused++
            [void][GrWin]::SetForegroundWindow($window)
        }
        return
    }
    if ($focused) { $script:windowChecks.focused++; if($IsolatedDesktop){throw "A janela do jogo recebeu foco."} }
    if ([GrWin]::IsIconic($window)) {
        $script:windowChecks.minimized++
    } else {
        $script:windowChecks.restored++
        [void][GrWin]::ShowWindowAsync($window, 7) # SW_SHOWMINNOACTIVE
    }
}
function Wait-Game($p, [int]$milliseconds) {
    $wait = [Diagnostics.Stopwatch]::StartNew()
    while (!$p.HasExited -and $wait.ElapsedMilliseconds -lt $milliseconds) {
        Keep $p
        $remaining = $milliseconds - $wait.ElapsedMilliseconds
        if ($remaining -gt 0) { Start-Sleep -Milliseconds ([Math]::Min(125, $remaining)) }
    }
}
function Shot([string]$n){if(!$Visible){return};$b=[System.Windows.Forms.Screen]::PrimaryScreen.Bounds;$bmp=New-Object System.Drawing.Bitmap $b.Width,$b.Height;$g=[System.Drawing.Graphics]::FromImage($bmp);$g.CopyFromScreen($b.Location,[System.Drawing.Point]::Empty,$b.Size);$bmp.Save((Join-Path $out "$n.png"),[System.Drawing.Imaging.ImageFormat]::Png);$g.Dispose();$bmp.Dispose()}
function Pad([int]$b,[int]$rt,[int]$lx){
  [System.IO.File]::WriteAllText((Join-Path $sandbox 'ht_test_input.txt'),"$b $rt 0 0 $lx 0 0 0")
  if($driveClock.IsRunning){
    $driveSamples.Add([pscustomobject]@{ms=$driveClock.ElapsedMilliseconds;buttons=$b;throttle=$rt;steering=$lx})
  }
}

# Same baseline for every run (Ian's screen: 1080p borderless), plus overrides.
$values=[ordered]@{fps_limit='60';video_mode_refresh_rate='60.0';vsync='true';ht_import_on_start='false';
  ht_game_fullscreen='true';fullscreen='true';fullscreen_mode='"borderless"';window_width='1920';window_height='1080';
  ht_output_width='1920';resolution_scale='1';ht_render_quality='1';present_effect='"fsr"';ht_perf_log='true';ht_show_fps='true';log_level='"warn"';ht_write_logs='true'}
foreach($pair in ($Set -split ';' | Where-Object {$_})){$k,$v=$pair -split '=',2;$values[$k.Trim()]=$v.Trim()}
# Fullscreen can restore the test window, so enforce windowed mode after overrides.
if(!$Visible){$values['ht_game_fullscreen']='false';$values['fullscreen']='false'}
$config=Join-Path $sandbox 'hydrothunder.toml'
$original=[System.IO.File]::ReadAllText($config)
$text=$original
foreach($key in $values.Keys){$line="$key = $($values[$key])";if($text -match "(?m)^$key\s*="){$text=[regex]::Replace($text,"(?m)^$key\s*=.*$",$line)}else{$text=$line+"`n"+$text}}
[System.IO.File]::WriteAllText($config,$text)
($values.GetEnumerator() | ForEach-Object {"$($_.Key) = $($_.Value)"}) | Set-Content (Join-Path $out 'config.txt')
$logDir=Join-Path $sandbox 'logs'
$known=@(Get-ChildItem $logDir -Filter '*.log' -ErrorAction SilentlyContinue | ForEach-Object Name)
Pad 0 0 0
$env:HT_BOOT_TEST='1';$env:HT_SETTINGS_ROOT=$settings;$env:HT_TEST_CVARS=$Cvars;if($Cvars){"HT_TEST_CVARS=$Cvars" | Add-Content (Join-Path $out 'config.txt')}
$smiFile=Join-Path $out 'nvidia-smi.csv'
$smi=$null
$desktopName = "HthAb-" + [Guid]::NewGuid().ToString("N")
$desktop = $null
$p = $null
try{
  if($IsolatedDesktop){
    $desktop = [HthAbDesktop]::Desktop($desktopName)
    $p = [HthAbDesktop]::Launch((Join-Path $sandbox 'hydrothunder.exe'),$sandbox,$desktopName,$Native.IsPresent)
  }else{
    $p = Start-Process -FilePath (Join-Path $sandbox 'hydrothunder.exe') -WorkingDirectory $sandbox -ArgumentList '--ht_direct_launch=true' -WindowStyle $(if($Visible){'Normal'}else{'Minimized'}) -PassThru
  }
  $noThrottle=[GrWin]::NoThrottle($p.Handle);"no_throttle=$noThrottle visible=$Visible" | Add-Content (Join-Path $out 'config.txt')
  Wait-Game $p 15000
  # Start only early (title screens); later a stray Start would pause the race,
  # while A also resumes from the pause menu ("Retomar Jogo" is preselected).
  $end=(Get-Date).AddSeconds($MenuSeconds);$i=0
  $trackLine=$null
  $trackId=$null
  $trackPattern='\[ht-track\].* event=enter track=([a-z0-9_]+)\b'
  while((Get-Date) -lt $end -and !$p.HasExited){Pad $(if($i -eq 3){16}else{4096}) 0 0;Wait-Game $p 150;Pad 0 0 0;Wait-Game $p 1100;$i++
    # Stop confirming as soon as the actual race scene is rendered.
    $current=Get-ChildItem $logDir -Filter '*.log' | Where-Object {$known -notcontains $_.Name} | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if($current){
      if($Native){
        $nativeRace = Select-String -LiteralPath $current.FullName -Pattern 'occlusion queries: [1-9]\d* begun' | Select-Object -Last 1
        if($nativeRace){$nativeRace.Line | Set-Content (Join-Path $out 'scene-detected.txt');break}
      }
      $raceLine=$null
      foreach($line in (Get-Content -LiteralPath $current.FullName -Tail $(if($Cvars -match 'ht_zpd_batch_trace=true'){20000}else{160}))){
        if($ExpectedTrack -and $line -match $trackPattern){
          $trackLine=$line
          $trackId=$Matches[1]
          $raceLine=$null
        }
        if($line -match '\[ht-perf\].* per frame: draws=(\d+).* zpd=([\d.]+)' -and [int]$Matches[1] -gt 1200){
          if($ExpectedTrack){
            if($trackId -eq $ExpectedTrack -and [string]::CompareOrdinal($line.Substring(0,24),$trackLine.Substring(0,24)) -gt 0){$raceLine=$line}
          }elseif([double]::Parse($Matches[2],$inv) -gt 10){$raceLine=$line}
        }
      }
      if($trackLine){$trackLine | Set-Content (Join-Path $out 'track-detected.txt')}
      if($trackLine -and $trackId -ne $ExpectedTrack){throw "Pista esperada: $ExpectedTrack. Pista observada: $trackId."}
      if($raceLine){$raceLine | Set-Content (Join-Path $out 'scene-detected.txt');break}
    }
  }
  if(!(Test-Path -LiteralPath (Join-Path $out 'scene-detected.txt')) -and !$StillShots){
    if($ExpectedTrack){throw "A telemetria não confirmou a pista $ExpectedTrack em corrida. Use uma build com HT_DIAG."}
    throw 'A telemetria não identificou uma corrida. As amostras desta execução não serão usadas como referência.'
  }
  # A resumes if a title-screen Start was delayed into the race pause menu.
  if($DrivePlan -notlike 'natural-clean*'){Pad 4096 0 0;Wait-Game $p 150;Pad 0 0 0;Wait-Game $p 300}
  if(!$StillShots -and $DrivePlan -notlike 'natural-clean*'){Wait-Game $p 5000} # let the countdown finish before the measured input
  # Back/Select recovers the boat if the last menu confirmation already boosted it.
  if(!$StillShots -and $DrivePlan -notlike 'natural*' -and $DrivePlan -notlike 'replay:*' -and $DrivePlan -notlike 'pad-replay:*'){Pad 32 0 0;Start-Sleep -Milliseconds 200;Pad 0 0 0;Start-Sleep 1}
  # Image comparison: no input after the menus, lossless shots of the same
  # standing scene at fixed delays, then quit without racing.
  if($StillShots){$t0=Get-Date;foreach($s in ($StillShots -split ',')){while(((Get-Date)-$t0).TotalSeconds -lt [double]$s){Start-Sleep -Milliseconds 50};Keep $p;Shot ('still-'+$s)};$crashed=$p.HasExited;$standingLog=Get-ChildItem $logDir -Filter '*.log' | Where-Object {$known -notcontains $_.Name} | Sort-Object LastWriteTime -Descending | Select-Object -First 1;if($standingLog){Copy-Item -LiteralPath $standingLog.FullName -Destination (Join-Path $out 'game.log')};return}
  if($DrivePlan -eq 'natural-clean-right'){Start-Sleep 5}
  Shot 'start-before-input'
  $raceStart=Get-Date
  $smi=Start-Process nvidia-smi -ArgumentList '--query-gpu=timestamp,power.draw,clocks.gr,clocks.mem,utilization.gpu,temperature.gpu,memory.used,pstate --format=csv,noheader,nounits -lms 500' -RedirectStandardOutput $smiFile -WindowStyle Hidden -PassThru
  $end=$raceStart.AddSeconds($RaceSeconds);$t=0
    $driveClock.Start()
  $processSamples = [Collections.Generic.List[object]]::new()
  $script:nextProcessSample = 0
  # 'pad-replay:<csv>' reproduces the virtual controller inputs from drive.csv.
  if($DrivePlan -like 'pad-replay:*'){
    $events=@(Import-Csv -LiteralPath $DrivePlan.Substring(11))
    if(!$events -or !$events[0].PSObject.Properties['steering']){throw 'O replay precisa de um drive.csv do controle virtual.'}
    foreach($event in $events){
      if([long]$event.ms -ge $RaceSeconds*1000 -or $p.HasExited){break}
      while($driveClock.ElapsedMilliseconds -lt [long]$event.ms -and !$p.HasExited){Keep $p;Start-Sleep -Milliseconds 5}
      if($p.HasExited){break}
      Pad ([int]$event.buttons) ([int]$event.throttle) ([int]$event.steering)
    }
    while((Get-Date) -lt $end -and !$p.HasExited){Keep $p;Start-Sleep -Milliseconds 25}
  }
  # 'replay:<csv>': repeats a keyboard drive recorded by gravar_pilotagem.ps1 (ms,mask; bit0 E,
  # 2 Space, 3 X, 4 left, 5 right, 6 Tab). Time 0 = first throttle press. No brake (pad has no LT).
  if($DrivePlan -like 'replay:*'){
    $ev=@(Import-Csv ($DrivePlan.Substring(7)) | ForEach-Object {[pscustomobject]@{ms=[int64]$_.ms;mask=[int]$_.mask}})
    # time 0 = first throttle press held >= 0.5 s (a short tap during the countdown does nothing)
    $first=$null
    for($i=0;$i -lt $ev.Count -and $first -eq $null;$i++){
      if(!($ev[$i].mask -band 1)){continue};$j=$i+1;while($j -lt $ev.Count -and ($ev[$j].mask -band 1)){$j++}
      $upAt=if($j -lt $ev.Count){$ev[$j].ms}else{[int64]::MaxValue};if($upAt-$ev[$i].ms -ge 500){$first=$ev[$i].ms}
    }
    $ev=@($ev | Where-Object {$_.ms -ge $first})
    $shotsLeft=[System.Collections.Generic.List[int]]::new();foreach($s in ($RaceShots -split ',' | Where-Object {$_})){$shotsLeft.Add([int]$s)}
    $sw=[Diagnostics.Stopwatch]::StartNew();$k=0;$lastKeep=0
    while((Get-Date) -lt $end -and !$p.HasExited){
      $now=$sw.ElapsedMilliseconds
      while($k -lt $ev.Count -and ($ev[$k].ms-$first) -le $now){
        $m=$ev[$k].mask;$b=0;if($m -band 4){$b+=4096};if($m -band 8){$b+=16384};if($m -band 64){$b+=32}
        $lx=0;if($m -band 16){$lx-=32768};if($m -band 32){$lx+=32767}
        Pad $b $(if($m -band 1){255}else{0}) $lx;$k++
      }
      if($now-$lastKeep -gt 2000){Keep $p;$lastKeep=$now}
      if($shotsLeft.Count -and $now -ge $shotsLeft[0]*400){Shot ("race-"+$shotsLeft[0]);$shotsLeft.RemoveAt(0)}
      Start-Sleep -Milliseconds 5
    }
    $end=Get-Date
  }
  while((Get-Date) -lt $end -and !$p.HasExited){
    $lx=if($DrivePlan -eq 'natural-clean-right'){if($t -eq 0){20000}else{0}}elseif($DrivePlan -like 'natural*'){if($t -lt 20){0}else{switch($t%10){2{-18000}7{18000}default{0}}}}elseif($DrivePlan -eq 'turn-right-short'){if($t -lt 3){32767}else{0}}elseif($DrivePlan -eq 'turn-right'){if($t -lt 10){32767}else{0}}elseif($DrivePlan -eq 'turn-left'){if($t -lt 3){-32768}else{0}}elseif($t -lt 3){8000}else{switch($t%6){1{-8000}4{8000}default{0}}}
    # 'recover': Back (32) every ~4 s puts a stuck boat back on the course ("Aperte Back para recuperar").
    $btn=if($DrivePlan -eq 'recover' -and $t%10 -eq 9 -and $env:HT_NO_BACK -ne '1'){32}else{0}
    # Ian: the boat must go a little to the right at the start, or it runs into the dock.
    if($DrivePlan -eq 'recover'){$lx=if($t -lt $env:HT_RIGHT_TICKS){16000}else{switch($t%10){2{-14000}6{14000}default{0}}}}
    Pad $btn 255 $lx;Start-Sleep -Milliseconds 400;$t++;if($t%5 -eq 0){Keep $p}
    if(($RaceShots -split ',') -contains "$t"){Shot "race-$t"}
  }
  if($MemorySnapshot -and !$p.HasExited){
    # Keep the process alive after sampling, with no memory queries inside the timing window.
    Keep $p
    & (Join-Path $PSScriptRoot 'measure-resident-memory.ps1') -GameProcess $p -OutputDirectory $out
    Keep $p
  }
  $crashed=$p.HasExited
}finally{
  if($smi -and !$smi.HasExited){Stop-Process -Id $smi.Id -Force}
  $driveClock.Stop()
  if($CaptureHud){[IO.File]::WriteAllText($hudRequest,'0')}
  Pad 0 0 0
  if($p -and !$p.HasExited){
    if(!$IsolatedDesktop){[void]$p.CloseMainWindow(); [void]$p.WaitForExit(5000)}
    if(!$p.HasExited){$p.Kill(); [void]$p.WaitForExit(5000)}
  }
  if($desktop){[void][HthAbDesktop]::CloseDesktop($desktop)}
  if($processSamples.Count){$processSamples | Export-Csv -LiteralPath (Join-Path $out 'process.csv') }
  if($threadSamples.Count){$threadSamples | Export-Csv -LiteralPath (Join-Path $out 'threads.csv') }
  [System.IO.File]::WriteAllText($config,$original)
  $script:windowChecks | ConvertTo-Json | Set-Content (Join-Path $out 'window.json') -Encoding UTF8
  $finalLog=Get-ChildItem $logDir -Filter '*.log' -ErrorAction SilentlyContinue | Where-Object {$known -notcontains $_.Name} | Sort-Object LastWriteTime -Descending | Select-Object -First 1
  if($finalLog){Copy-Item -LiteralPath $finalLog.FullName -Destination (Join-Path $out 'game.log') -Force}
}
if($driveSamples.Count){$driveSamples | Export-Csv -LiteralPath (Join-Path $out 'drive.csv') }
Start-Sleep 2
$log=Get-ChildItem $logDir -Filter '*.log' | Where-Object {$known -notcontains $_.Name} | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if(!$log){throw 'O jogo não gerou um log novo nesta execução.'}
Copy-Item $log.FullName (Join-Path $out 'game.log') -Force
$from=$raceStart.AddSeconds($SkipSeconds)
[pscustomobject]@{ replay_start=$raceStart.ToString('o'); analysis_start=$from.ToString('o'); end=$end.ToString('o') } | ConvertTo-Json | Set-Content (Join-Path $out 'window-time.json')
$lines=Get-Content $log.FullName
function InRace($line){
  $m=[regex]::Match($line,'^\[(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3})\]')
  if(!$m.Success){return $false}
  $time=[datetime]::ParseExact($m.Groups[1].Value,'yyyy-MM-dd HH:mm:ss.fff',$inv)
  $time -ge $from -and $time -le $end
}
$samples=@($lines | Where-Object {$_ -match '\[ht-perf\].* fps=([\d.]+) max_frame=([\d.]+)ms' -and (InRace $_)})
$fpsSource='ht-perf'
$pattern='fps=([\d.]+) max_frame=([\d.]+)ms'
if($Native -or !$samples){
  $fpsSource='ht-present'
  $pattern='presented fps=([\d.]+).* worst=([\d.]+)'
  $samples=@($lines | Where-Object {$_ -match $pattern -and (InRace $_)})
}
if($Native -and !$samples){
  $fpsSource = 'native-present-counter'
  $pattern = 'frames presented (\d+), completed (\d+)'
  $samples = @($lines | Where-Object { $_ -match $pattern -and (InRace $_) })
}
if(!$samples){throw 'O log não contém amostras de FPS no intervalo medido.'}
$fps=@($samples | ForEach-Object {[double]::Parse([regex]::Match($_,$pattern).Groups[1].Value,$inv)})
$worst=@($samples | ForEach-Object {[double]::Parse([regex]::Match($_,$pattern).Groups[2].Value,$inv)})
if($fpsSource -eq 'native-present-counter'){
  $fps = @(
    for($i=1; $i -lt $samples.Count; $i++){
      $a = $samples[$i-1]
      $b = $samples[$i]
      $ta = [datetime]::ParseExact($a.Substring(1,23),'yyyy-MM-dd HH:mm:ss.fff',$inv)
      $tb = [datetime]::ParseExact($b.Substring(1,23),'yyyy-MM-dd HH:mm:ss.fff',$inv)
      $frames = [long][regex]::Match($b,$pattern).Groups[1].Value - [long][regex]::Match($a,$pattern).Groups[1].Value
      $frames / ($tb-$ta).TotalSeconds
    }
  )
  if(!$fps){throw 'O Native precisa de dois contadores completos dentro da janela de medição.'}
  $worst = @($lines | Where-Object { $_ -match 'frame interval [\d.]+ ms average, ([\d.]+) ms max' -and (InRace $_) } | ForEach-Object { [double][regex]::Match($_,'frame interval [\d.]+ ms average, ([\d.]+) ms max').Groups[1].Value })
}
$busy=@($lines | Where-Object {$_ -match 'guest gpu busy' -and (InRace $_)} | ForEach-Object {[int]([regex]::Match($_,'guest gpu busy (\d+)%').Groups[1].Value)})
$rows=@(Get-Content $smiFile | ForEach-Object {$c=$_ -split ',\s*';if($c.Count -ge 6){try{[pscustomobject]@{t=[datetime]::ParseExact($c[0].Trim(),'yyyy/MM/dd HH:mm:ss.fff',$inv);w=[double]::Parse($c[1],$inv);clk=[double]$c[2];mem=[double]$c[3];util=[double]$c[4];temp=[double]$c[5];vram=[double]$c[6]}}catch{}}} | Where-Object {$_.t -ge $from -and $_.t -le $end})
function Avg($xs){if(@($xs).Count){[math]::Round((@($xs) | Measure-Object -Average).Average,1)}else{0}}
$cpuRows = @($processSamples | Where-Object { $_.ms -ge $SkipSeconds*1000 -and $_.ms -le $RaceSeconds*1000 })
if($IsolatedDesktop -and ($cpuRows.Count -lt 2 -or $rows.Count -lt 2 -or !$script:windowChecks.minimized)){throw 'Amostras insuficientes de processo, GPU ou janela minimizada.'}
$cpuMsPerSecond = if($cpuRows.Count -ge 2){
    1000 * ($cpuRows[-1].cpu_ms - $cpuRows[0].cpu_ms) / ($cpuRows[-1].ms - $cpuRows[0].ms)
}
$result=[pscustomobject]@{
  ProcessCPUCores=if($null -ne $cpuMsPerSecond){[math]::Round($cpuMsPerSecond / 1000,3)}; ProcessCPUMsPerFrame=if($null -ne $cpuMsPerSecond -and (Avg $fps) -gt 0){[math]::Round($cpuMsPerSecond / (Avg $fps),3)}
  ProcessRAMMiB=Avg ($cpuRows | ForEach-Object { $_.working_set_bytes / 1MB }); GPUBoardVRAMMiB=Avg $rows.vram
  Teste=$Name;Ajustes="$Set $Cvars".Trim();FPS=Avg $fps;FPSmin=if($fps){($fps|Measure-Object -Minimum).Minimum}else{0};PiorQuadro_ms=if($worst){($worst|Measure-Object -Maximum).Maximum}else{$null}
  FonteFPS=$fpsSource;AmostrasFPS=$fps.Count;Watts=Avg $rows.w;ClockGPU=Avg $rows.clk;ClockMem=Avg $rows.mem;UsoGPU=Avg $rows.util;GPUjogo=if($busy.Count){Avg $busy};Temp=Avg $rows.temp;Amostras=$rows.Count;TravouOuFechou=[bool]$crashed;SemFoco=$script:unfocused;Log=$log.Name
}
$result | ConvertTo-Json | Set-Content (Join-Path $out 'result.json') -Encoding UTF8
$result
