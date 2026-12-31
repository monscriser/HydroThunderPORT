# Windows PowerShell 5.1. Functional checks only, never benchmark simultaneous runs.
param([Parameter(Mandatory)][string]$Source,[Parameter(Mandatory)][string]$Batch,
      [ValidateRange(0,10)][int]$First=2,[ValidateRange(0,10)][int]$Second=4,[switch]$TestNavigation,[switch]$TitleOnly)
if($First -eq $Second){throw "Choose two different track offsets"}
$ErrorActionPreference='Stop'
$src=(Resolve-Path -LiteralPath $Source).Path
if(!(Test-Path -LiteralPath "$src/ht-bench-only.txt" -PathType Leaf) -or
   !(Test-Path -LiteralPath "$src/hydrothunder.exe" -PathType Leaf)){throw 'Use a marked test copy'}
if((Get-Item -LiteralPath $src).Attributes -band [IO.FileAttributes]::ReparsePoint -or
   (Get-ChildItem -LiteralPath $src -Recurse -Force -Attributes ReparsePoint | Select-Object -First 1)){
  throw 'Links in the source are not supported'
}
if(Get-Process hydrothunder -ErrorAction SilentlyContinue){throw 'Another game session is running'}
if(Test-Path -LiteralPath $Batch){throw 'Choose a new batch folder'}
Add-Type -AssemblyName Microsoft.VisualBasic
if([Microsoft.VisualBasic.Devices.ComputerInfo]::new().AvailablePhysicalMemory -lt 6GB){
  throw 'Not enough free memory for this two-game test'
}
$root=(New-Item -ItemType Directory -Path $Batch).FullName
if($root.StartsWith($src.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Keep batch outside the source'}
foreach($i in $First,$Second){
  $dest=New-Item -ItemType Directory "$root/case$i/data"
  Get-ChildItem -LiteralPath $src -Force | Where-Object Name -NotIn 'logs','ht-worker.lock','ht_test_input.txt','rex_log.txt' |
    Copy-Item -Destination $dest.FullName -Recurse
}
$jobs=foreach($i in $First,$Second){
  Start-Job -ArgumentList "$PSScriptRoot/menu.ps1","$root/case$i",$i,$First,([bool]$TestNavigation),([bool]$TitleOnly) -ScriptBlock {
    param($menu,$folder,$turns,$cancelCase,$nav,$title)
    $ErrorActionPreference='Stop'
    Set-Location -LiteralPath $folder
    $c=';fps_limit=30;video_mode_refresh_rate=30.0;native_x_renderer=true;native_x_renderer_antialiasing=fsr_native;native_x_renderer_views=auto'
    if($title){
      $plan='w28000,H,w3600,N,w750,P,D,P'
      if($turns -eq $cancelCase){$plan+=',D,P,U,P'}
      $plan+=',A,P,D,P,B,P,32768,P,A,w2000'
    } else {
      $plan='w33000,A,A,S,w18000,A,w2000,A,w2500,'+('R,w500,'*$turns)+'P,A,w2000,A,w10500,A,w700,A,w700,A,w700,A,w5000'
      $plan+=',G255/0,w5500,G255/5000,w1500,G255/0,w2500,G255/-5000,w1600,P,K,G255/0,w5500,P,N,w500,H,w3600,N,w550,P'
      if($nav){
        # Exercise graphics and audio in a race. Leave the game on its own pause screen.
        $plan+=',512,D,P,A,P,B,P,512,D,P,D,P,32768,P,B,P'
      } elseif($turns -eq $cancelCase){$plan+=',512,P,32768,P,B,P'}
      $plan+=',32768,P,A,w2200'
    }
    $started=[DateTime]::UtcNow
    $status=& $menu -Data "$folder/data" -Out "$folder/result" -Plan $plan -Cvars $c -FinishRace -ParallelBench
    $ended=[DateTime]::UtcNow
    # Read only the completed worker's log. Never capture user paths in the summary.
    $log=Get-Content "$folder/data/logs/hydrothunder_001.log" -Raw
    if($title){
      $cancel=$log -match 'polled buttons=8192 '
      $selection=$log -match 'polled buttons=2 '
      $ok=($cancel -and $selection -and $status -match '^exit 0( |$)' -and $log -match 'Title terminated, closing host' -and $log -notmatch '\[(error|critical)\]')
    } else {
      $cancel=$log -match 'polled buttons=8192 '
      $buttons=@([regex]::Matches($log,'Player 1 polled buttons=([1-9][0-9]*) ') | ForEach-Object {$_.Groups[1].Value})
      $sequence='4096,4096,16,4096,4096,'+('8,'*$turns)+'4096,4096'
      # Input order alone cannot identify a track. Inspect 00.png and 02.png after the run.
      $selection=($buttons -join ',').StartsWith($sequence+',')
      if($nav){
        $selection=$selection -and ($buttons -join ',').EndsWith(',48,512,2,4096,8192,512,2,2,32768,8192,32768,4096')
      }
      $ok=($selection -and $status -match '^exit 0( |$)' -and $log -match 'RT=255' -and
           $log -match 'polled buttons=48 ' -and $log -match 'polled buttons=32768 ' -and
           $cancel -eq ($nav -or $turns -eq $cancelCase) -and $log -match 'Title terminated, closing host' -and
           $log -notmatch '\[(error|critical)\]')
    }
    [pscustomobject]@{Case=$turns;Started=$started;Ended=$ended;Exit=$status;Cancelled=$cancel;Inputs=$selection;LogOK=$ok}
  }
}
$jobs | Wait-Job | Out-Null
$checks=@($jobs | Receive-Job)
$checks | Select-Object Case,Started,Ended,Exit,Cancelled,Inputs,LogOK | Export-Csv "$root/results.csv" -NoTypeInformation
$checks | Format-Table Case,Started,Ended,Exit,Cancelled,Inputs,LogOK -AutoSize
if($checks.Count -ne 2 -or $checks[0].Ended -le $checks[1].Started -or
   $checks[1].Ended -le $checks[0].Started -or $checks.LogOK -contains $false){
  throw 'Review each worker before accepting the batch'
}
