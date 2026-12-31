param([string[]]$Cases, [string]$Extra='', [int]$Seconds=40, [int]$At=2700, [int]$Fps=60, [switch]$Drive, [string]$Bin='bin', [switch]$Dump, [hashtable]$Toml=@{}, [string]$App='')
# Case: name|antialiasing|scale|extra cvars (k=v;k=v). Minimized, on a desktop of its own.
if (Get-Process hydrothunder -ErrorAction SilentlyContinue) { throw 'Uma sessão do jogo já está em execução.' }
$auditRoot = Join-Path $PSScriptRoot ('runs/' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $auditRoot -ErrorAction Stop | Out-Null
$ErrorActionPreference = 'Stop'
$work = 'C:/Users/Monscriser/Documents/Codex/2026-12-10/cons/work'
$exe = Join-Path $PSScriptRoot "$Bin/hydrothunder.exe"
$dll = Join-Path $PSScriptRoot "$Bin/rexgpu-native.dll"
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

function Run-E06Case([string]$Name, [double]$Scale, [string]$AA, [string]$More, [int]$Fps) {
    $root = Join-Path $auditRoot $Name
    if (Test-Path -LiteralPath $root) { throw "Sandbox existente: $root" }
    $data = Join-Path $root 'data'
    $out = Join-Path $root 'out'
    $resolvesDir = Join-Path $out 'resolves'
    $settings = Join-Path $root 'settings'
    New-Item -ItemType Directory -Path $resolvesDir, $settings -Force | Out-Null
    New-Item -ItemType Directory -Path $data | Out-Null
    Get-ChildItem -LiteralPath $srcData | Where-Object { $_.Name -notin 'game_data','logs','rex_log.txt','ht_test_input.txt','ht_test_capture.txt','user_data','cache_windows-native' } | Copy-Item -Destination $data -Recurse
    # The game never writes to game_data: every run hard-links one shared copy instead of spending 0.45 GB.
    $seed = Join-Path $PSScriptRoot 'seed\game_data'
    Get-ChildItem -LiteralPath $seed -Recurse -File | ForEach-Object {
        $link = Join-Path "$data\game_data" $_.FullName.Substring($seed.Length + 1)
        New-Item -ItemType Directory -Force (Split-Path $link) | Out-Null
        New-Item -ItemType HardLink -Path $link -Target $_.FullName | Out-Null
    }
    Copy-Item -LiteralPath $userData -Destination $data -Recurse
    Copy-Item -LiteralPath $exe -Destination "$data\hydrothunder.exe" -Force
    Copy-Item -LiteralPath $dll -Destination "$data\rexgpu-native.dll" -Force
    Copy-Item -LiteralPath $warmCache -Destination (Join-Path $data 'cache_windows-native') -Recurse -Force
    @('HT-LS-2','0','2','0','0') | Set-Content -LiteralPath (Join-Path $settings 'lossless-scaling.txt') -Encoding ASCII

    $cfg = Join-Path $data 'hydrothunder.toml'
    $txt = [IO.File]::ReadAllText($cfg)
    foreach ($kv in @{
        ht_game_fullscreen='false'; fullscreen='false'; log_level='"info"';
        ht_write_logs='true'; ht_shader_precompile='false'; ht_import_on_start='false';
        window_width='1920'; window_height='1080'; ht_output_width='1920';
        vsync='false';
        video_mode_refresh_rate="$Fps.0";
        fps_limit="$Fps"
    }.GetEnumerator()) {
        $line = "$($kv.Key) = $($kv.Value)"
        if ($txt -match "(?m)^$($kv.Key)\s*=") { $txt = [regex]::Replace($txt, "(?m)^$($kv.Key)\s*=.*$", $line) }
        else { $txt = "$line`n$txt" }
    }
    # App: a folder with the program and its libraries; its image options then come from the settings file (name|-|-|k=v;k=v)
    if ($App) {
        Copy-Item (Join-Path $PSScriptRoot "$App/*") $data -Force
        foreach ($kv in $More.Split(';')) { $k, $v = $kv.Split('='); $txt = [regex]::Replace($txt, "(?m)^$k\s*=.*\r?\n", ''); $txt = "$k = $v`n$txt" }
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
    $env:HT_BOOT_TEST = '1'
    $env:HT_SETTINGS_ROOT = $settings
    $cvars = "ht_write_logs=true;native_x_renderer=true;native_x_renderer_resolution_scale=$($Scale.ToString([Globalization.CultureInfo]::InvariantCulture));native_x_renderer_antialiasing=$AA;native_x_renderer_views=auto;native_x_renderer_camera_vote=true;native_x_renderer_object_motion=true"
    if ($App) { $cvars = "ht_write_logs=true"; $More = "" }
    $cvars += $Extra + $(if ($More) { ';' + $More })
    if ($Dump) { $cvars += ";native_x_renderer_frame_log_at=$At;native_x_renderer_dump_resolves=$($resolvesDir -replace '\\','/')" }
    $env:HT_TEST_CVARS = $cvars

    $desktopName = 'HydroThunderAudit-' + [guid]::NewGuid().ToString('N')
    $desktop = [E06Win]::Desktop($desktopName)
    $p = $null
    try {
        $p = [E06Win]::Launch((Join-Path $data 'hydrothunder.exe'), $data, $desktopName)
        [void][E06Win]::NoThrottle($p.Handle)
        & $wait $p 7000
        $logFile = Join-Path $data 'logs\hydrothunder_001.log'
        for ($i = 0; $i -lt 33 -and !$p.HasExited; $i++) {
            & $pad $(if ($i -eq 2) { 16 } else { 4096 }) 0
            & $wait $p 150
            & $pad 0 0
            & $wait $p 1000
            if (Test-Path -LiteralPath $logFile) {
                $ok = Select-String -Path $logFile -Pattern 'occlusion queries: [1-9]\d* begun' -Quiet -ErrorAction SilentlyContinue
                if ($ok) { break }
            }
        }
        if ($p.HasExited) { throw "O jogo encerrou antes da corrida. Código $($p.ExitCode)." }
        if (!$ok -and !(Select-String -Path $logFile -Pattern 'AMD.s .* frame interpolation' -Quiet)) {
            throw 'O log não registrou uma cena 3D.'
        }
        $cpuStart = $p.TotalProcessorTime
        $watts = @()
        $durationMs = $Seconds * 1000
        $sw2 = [Diagnostics.Stopwatch]::StartNew()
        while (!$p.HasExited -and $sw2.ElapsedMilliseconds -lt $durationMs) {
            $phase = [int][Math]::Floor($sw2.Elapsed.TotalSeconds) % 4
            $lx = if ($phase -eq 1) { 6000 } elseif ($phase -eq 3) { -6000 } else { 0 }
            if ($Drive) { & $pad 0 255 $lx } else { & $pad 0 0 }
            & $wait $p 500
            $sample = & nvidia-smi --query-gpu=power.draw --format=csv,noheader,nounits 2>$null
            $watts += @($sample | Where-Object { $_ -match '^\d+\.\d+$' })
        }
        $p.Refresh()
        if ($p.HasExited) { throw 'O jogo encerrou durante a captura' }
        $cpu = ($p.TotalProcessorTime - $cpuStart).TotalSeconds / $sw2.Elapsed.TotalSeconds
        [pscustomobject]@{ Mode=$Name; CpuCores=$cpu; PowerW=$watts; Minimized=$winStats.minimized; Restored=$winStats.restored; Foreground=$winStats.focused } | ConvertTo-Json | Set-Content (Join-Path $out 'metrics.json')
    } finally {
        if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }
        [void][E06Win]::CloseDesktop($desktop)
        Copy-Item -LiteralPath (Join-Path $data 'logs/hydrothunder_001.log') -Destination (Join-Path $out 'game.log') -Force -ErrorAction SilentlyContinue
    }

    $log = Join-Path $out 'game.log'
    Write-Host "=== E06 [$Name] scale=$Scale aa=$AA fps=$Fps MIN=$($winStats.minimized) FOC=$($winStats.focused) ==="
}

foreach ($c in ($Cases -join ",").Split(",")) {
    $f = $c.Split('|')
    try { Run-E06Case -Name $f[0] -Scale ([double]::Parse($(if ($App) { '0' } else { $f[2] }),[Globalization.CultureInfo]::InvariantCulture)) -AA $f[1] -More $f[3] -Fps $Fps }
    catch { Write-Warning ("{0} falhou. {1}" -f $f[0], $_.Exception.Message) }
}
Write-Host $auditRoot
