param([ValidateRange(2,4)][int]$PlayerCount = 4, [string[]]$Modes = @('msaa4'), [double]$RenderScale = 1.5, [string]$More = '', [int]$Gas = 255, [switch]$FrameGeneration, [string]$RendererDll = "")
if (Get-Process hydrothunder -ErrorAction SilentlyContinue) { throw 'Uma sessão do jogo já está em execução.' }
$auditRoot = Join-Path $PSScriptRoot ('runs/split-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $auditRoot -ErrorAction Stop | Out-Null
$ErrorActionPreference = 'Stop'
$work = 'C:/Users/Monscriser/Documents/Codex/2026-12-10/cons/work'
$exe = Join-Path $PSScriptRoot 'bin-app/hydrothunder.exe'
$dll = Join-Path $PSScriptRoot 'bin-app/rexgpu-native.dll'
if ($RendererDll) { $dll = (Resolve-Path -LiteralPath $RendererDll -ErrorAction Stop).Path }
$warmCache = Join-Path $work 'hth-e03\e03-pgo-r1\data\cache_windows-native'
$srcData = 'C:/Users/Monscriser/Documents/ChatGPT/HydroThunder/cold-map-20261212-075756/sandboxes/hydroelectric-moving-4-true/data'
$userData = Join-Path $PSScriptRoot 'userdata-full/user_data'
$sdkDllDir = Join-Path $work 'hth-e06\fsr31-native\data'

Add-Type @'
using System;using System.Runtime.InteropServices;
public static class E06Win {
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
  public static System.Diagnostics.Process Launch(string app, string directory, string desktop) {
    var startup = new Startup{cb=Marshal.SizeOf(typeof(Startup)), desktop=desktop, flags=1, show=7};
    var command = new System.Text.StringBuilder("\"" + app + "\" --ht_direct_launch=true --gpu_plugin=native");
    Child child;
    if (!CreateProcess(app, command, IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, directory, ref startup, out child))
      throw new System.ComponentModel.Win32Exception();
    try { return System.Diagnostics.Process.GetProcessById(child.pid); }
    finally { CloseHandle(child.thread); CloseHandle(child.process); }
  }
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern int GetWindowThreadProcessId(IntPtr h, out int pid);
  [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
  [DllImport("user32.dll")] public static extern bool ShowWindowAsync(IntPtr h, int cmd);
  [DllImport("kernel32.dll")] static extern bool SetProcessInformation(IntPtr h, int cls, ref PT info, int size);
  [StructLayout(LayoutKind.Sequential)] public struct PT { public uint Version, ControlMask, StateMask; }
  public static bool NoThrottle(IntPtr h) { var i = new PT{Version=1,ControlMask=1,StateMask=0}; return SetProcessInformation(h, 4, ref i, Marshal.SizeOf(typeof(PT))); }
  public static bool Front(int pid) { int p; GetWindowThreadProcessId(GetForegroundWindow(), out p); return p == pid; }
}
'@

function Run-E06Case([string]$Name, [double]$Scale, [string]$AA, [string]$FG, [string]$FGBy, [int]$Fps) {
    $root = Join-Path $auditRoot $Name
    if (Test-Path -LiteralPath $root) { throw "Sandbox existente: $root" }
    $data = Join-Path $root 'data'
    $out = Join-Path $root 'out'
    $resolvesDir = Join-Path $out 'resolves'
    $settings = Join-Path $root 'settings'
    New-Item -ItemType Directory -Path $resolvesDir, $settings -Force | Out-Null
    New-Item -ItemType Directory -Path $data | Out-Null
    Get-ChildItem -LiteralPath $srcData | Where-Object { $_.Name -notin 'game_data','logs','rex_log.txt','ht_test_input.txt','user_data','cache_windows-native' } | Copy-Item -Destination $data -Recurse
    # The game never writes to game_data: every run hard-links one shared copy instead of spending 0.45 GB.
    $seed = Join-Path $PSScriptRoot 'seed\game_data'
    Get-ChildItem -LiteralPath $seed -Recurse -File | ForEach-Object {
        $link = Join-Path "$data\game_data" $_.FullName.Substring($seed.Length + 1)
        New-Item -ItemType Directory -Force (Split-Path $link) | Out-Null
        New-Item -ItemType HardLink -Path $link -Target $_.FullName | Out-Null
    }
    Copy-Item -LiteralPath $exe -Destination "$data\hydrothunder.exe" -Force
    Copy-Item -LiteralPath $userData -Destination $data -Recurse
    Copy-Item "$PSScriptRoot/bin-app/*" $data -Force
    Copy-Item -LiteralPath $dll -Destination "$data\rexgpu-native.dll" -Force
    foreach ($f in 'amd_fidelityfx_vk.dll','libxess.dll') {
        $src = Join-Path $sdkDllDir $f
        if (Test-Path -LiteralPath $src) { Copy-Item -LiteralPath $src -Destination (Join-Path $data $f) -Force }
    }
    Copy-Item -LiteralPath $warmCache -Destination (Join-Path $data 'cache_windows-native') -Recurse -Force
    @('HT-LS-2','0','2','0','0') | Set-Content -LiteralPath (Join-Path $settings 'lossless-scaling.txt') -Encoding ASCII

    $cfg = Join-Path $data 'hydrothunder.toml'
    $txt = [IO.File]::ReadAllText($cfg)
    foreach ($kv in @{
        ht_game_fullscreen='false'; fullscreen='false'; log_level='"info"';
        ht_write_logs='true'; ht_shader_precompile='false'; ht_import_on_start='false';
        window_width='1280'; window_height='720'; ht_output_width='1280';
        vsync='false';
        video_mode_refresh_rate="$Fps.0";
        fps_limit="$Fps"
    }.GetEnumerator()) {
        $line = "$($kv.Key) = $($kv.Value)"
        if ($txt -match "(?m)^$($kv.Key)\s*=") { $txt = [regex]::Replace($txt, "(?m)^$($kv.Key)\s*=.*$", $line) }
        else { $txt = "$line`n$txt" }
    }
    [IO.File]::WriteAllText($cfg, $txt)

    $winStats = [ordered]@{ minimized = 0; restored = 0; focused = 0 }
    $keep = {
        param($proc)
        if ($proc.HasExited) { return }
        $proc.Refresh()
        $w = [E06Win]::Window($desktop, $proc.Id)
        if ($w -eq [IntPtr]::Zero) { return }
        if ([E06Win]::Front($proc.Id)) { $winStats.focused++; throw "A janela recebeu foco" }
        if ([E06Win]::IsIconic($w)) { $winStats.minimized++ }
        else { $winStats.restored++; [void][E06Win]::ShowWindowAsync($w, 7) }
    }
    $pad = {
        param([int]$b, [int]$rt, [int]$lx = 0)
        [IO.File]::WriteAllText((Join-Path $data 'ht_test_input.txt'), "$b $rt 0 0 $lx 0 0 0")
    }
    $wait = {
        param($proc, [int]$ms)
        $sw = [Diagnostics.Stopwatch]::StartNew()
        while (!$proc.HasExited -and $sw.ElapsedMilliseconds -lt $ms) {
            & $keep $proc
            Start-Sleep -Milliseconds 100
        }
    }

    & $pad 0 0
    $env:HT_TEST_PLAYERS = [string]$PlayerCount
    $env:HT_BOOT_TEST = '1'
    $env:HT_SETTINGS_ROOT = $settings
    $cvars = "ht_write_logs=true;native_x_renderer=true;native_x_renderer_resolution_scale=$Scale;native_x_renderer_antialiasing=$AA;native_x_renderer_views=auto;native_x_renderer_camera_vote=true;native_x_renderer_object_motion=true"
    if ($FG -ne 'off') {
        $genDir = Join-Path $out 'generated'
        New-Item -ItemType Directory -Path $genDir -Force | Out-Null
        $cvars += ";native_x_renderer_frame_log_at=3000;native_x_renderer_frame_log_frames=1;native_x_renderer_dump_upscale=$genDir;native_x_renderer_frame_generation=$FG;native_x_renderer_frame_generation_by=$FGBy;native_x_renderer_frame_generation_unsynced=true;native_x_renderer_dump_generated=$($genDir -replace '\\','/')"
    } else {
        $cvars += ";native_x_renderer_frame_log_at=2640;native_x_renderer_frame_log_frames=1;native_x_renderer_dump_resolves=$($resolvesDir -replace '\\','/')"
    }
    if ($Name -eq 'af1') { $cvars += ';anisotropic_override=1' }
    if ($Name -eq 'af16') { $cvars += ';anisotropic_override=5' }
    if ($More) { $cvars += ';' + $More }
    $env:HT_TEST_CVARS = $cvars

    $desktopName = 'HydroThunderAudit-' + [guid]::NewGuid().ToString('N')
    $desktop = [E06Win]::Desktop($desktopName)
    $p = $null
    try {
        $p = [E06Win]::Launch((Join-Path $data 'hydrothunder.exe'), $data, $desktopName)
        [void][E06Win]::NoThrottle($p.Handle)
        & $wait $p 7000
        foreach ($button in 4096,4096,16) {
            & $pad $button 0
            & $wait $p 150
            & $pad 0 0
            & $wait $p 1000
        }
        & $wait $p 3500
        & $pad 16 0
        & $wait $p 200
        & $pad 0 0
        & $wait $p 2300
        foreach ($button in 2,4096) {
            & $pad $button 0
            & $wait $p 180
            & $pad 0 0
            & $wait $p 650
        }
        foreach ($button in 2,2,2,4096) {
            & $pad $button 0
            & $wait $p 160
            & $pad 0 0
            & $wait $p 380
        }
        & $wait $p 1500
        $extraPad = {
            param([int]$slot, [int]$button)
            $fields = [int[]]::new(16)
            $position = @(0,2,8,12)[$slot]
            $fields[$position] = $button
            [IO.File]::WriteAllText((Join-Path $data 'ht_test_input.txt'), ($fields -join ' '))
        }
        for ($slot=1; $slot -lt $PlayerCount; $slot++) {
            & $extraPad $slot 4096
            & $wait $p 250
            & $pad 0 0
            & $wait $p 400
        }
        for ($i=0; $i -lt 6; $i++) {
            for ($slot=0; $slot -lt $PlayerCount; $slot++) {
                & $extraPad $slot 4096
                & $wait $p 180
                & $pad 0 0
                & $wait $p 200
            }
            & $wait $p 500
        }
        $driving = [int[]]::new(16)
        for ($slot=0; $slot -lt $PlayerCount; $slot++) {
            $driving[@(1,3,9,13)[$slot]]=$Gas
            $driving[@(4,6,10,14)[$slot]]=$(if ($Gas) { if ($slot -eq 0 -and $FG -ne "off") { 3200 } else { @(0,1800,-2000,2400)[$slot] } } else { 0 })
        }
        [IO.File]::WriteAllText((Join-Path $data 'ht_test_input.txt'), ($driving -join ' '))
        $p.Refresh()
        $cpuStart=$p.TotalProcessorTime
        $sampleTime=[Diagnostics.Stopwatch]::StartNew()
        $watts=@()
        $duration = if ($FG -eq "off") { 21000 } else { 29000 }
        while (!$p.HasExited -and $sampleTime.ElapsedMilliseconds -lt $duration) {
            & $wait $p 500
            $sample = & nvidia-smi --query-gpu=power.draw --format=csv,noheader,nounits 2>$null
            $watts += @($sample | Where-Object { $_ -match '^\d+\.\d+$' })
        }
        if ($p.HasExited) { throw "Jogo encerrou com código $($p.ExitCode)" }
        $p.Refresh()
        $cpu=($p.TotalProcessorTime-$cpuStart).TotalSeconds/$sampleTime.Elapsed.TotalSeconds
        [pscustomobject]@{CpuCores=$cpu; PowerW=$watts; Foreground=$winStats.focused; Minimized=$winStats.minimized} | ConvertTo-Json | Set-Content (Join-Path $out 'metrics.json')
        if ($winStats.focused -ne 0) { throw 'Foco indevido' }
    } finally {
        if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }
        [void][E06Win]::CloseDesktop($desktop)
        Copy-Item -LiteralPath (Join-Path $data 'logs/hydrothunder_001.log') -Destination (Join-Path $out 'game.log') -Force -ErrorAction SilentlyContinue
    }

    $log = Join-Path $out 'game.log'
    Write-Host "=== E06 [$Name] scale=$Scale aa=$AA fg=$FG($FGBy) fps=$Fps MIN=$($winStats.minimized) FOC=$($winStats.focused) ==="
}

$generation = if ($FrameGeneration) { "double" } else { "off" }
foreach ($mode in $Modes) {
    Run-E06Case -Name $mode -Scale $RenderScale -AA $mode -FG $generation -FGBy 'fsr' -Fps 60
}