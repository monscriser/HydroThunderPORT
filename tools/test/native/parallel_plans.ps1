# Windows PowerShell 5.1. Runs one private copy of the game per plan, at the same time. Functional checks only.
# Plans: a text file, one "name:plan" per line (see menu.ps1); "name:plan|;cvar=value" adds settings to that game only. A folder cases/<name> beside it, if any, is copied over
# that game's files first (a save or a configuration). The games are muted in the Windows mixer; audio_meter.ps1 records
# how loud each one is in <case>/sound.csv.
param([Parameter(Mandatory)][string]$Source,[Parameter(Mandatory)][string]$Batch,[Parameter(Mandatory)][string]$Plans,
      [string]$Exe='',[string]$Cvars=';fps_limit=30;video_mode_refresh_rate=30.0',[ValidateRange(2,4)][int]$Players=2)
$ErrorActionPreference='Stop'
$src=(Resolve-Path -LiteralPath $Source).Path
$list=@(Get-Content -LiteralPath $Plans | Where-Object {$_.Trim()})
$extra=Join-Path (Split-Path (Resolve-Path -LiteralPath $Plans).Path) 'cases'
if(!(Test-Path -LiteralPath "$src/ht-bench-only.txt" -PathType Leaf)){throw 'Use a marked test copy'}
if(Get-ChildItem -LiteralPath $src -Recurse -Force -Attributes ReparsePoint | Select-Object -First 1){throw 'Links in the source are not supported'}
if($list.Count -gt 2){throw 'At most two copies at a time'}
if(Get-Process hydrothunder -ErrorAction SilentlyContinue){throw 'Another game session is running'}
if(Test-Path -LiteralPath $Batch){throw 'Choose a new batch folder'}
Add-Type -AssemblyName Microsoft.VisualBasic
Add-Type 'using System;using System.Runtime.InteropServices;public static class HtLink{[DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]public static extern bool CreateHardLink(string name,string file,IntPtr zero);}'
if([Microsoft.VisualBasic.Devices.ComputerInfo]::new().AvailablePhysicalMemory -lt 2.5GB*$list.Count){throw 'Not enough free memory'}
$root=(New-Item -ItemType Directory -Path $Batch).FullName
$jobs=foreach($line in $list){
  $name,$plan=$line.Split(':',2)
  $plan,$own=$plan.Split('|',2)
  $case="$root/$name"
  $dest=New-Item -ItemType Directory "$case/data"
  # Saves and settings are private; the big files the game only reads are one file with several names (hard links).
  foreach($f in Get-ChildItem -LiteralPath $src -Recurse -File -Force){
    $rel=$f.FullName.Substring($src.Length).TrimStart('\')
    if($rel -match '^logs\\' -or $rel -in 'ht-worker.lock','ht_test_input.txt','rex_log.txt'){continue}
    $to="$($dest.FullName)\$rel"
    [void][IO.Directory]::CreateDirectory((Split-Path $to))
    if($f.Length -gt 1MB -and $f.Extension -in '.apf','.fsb','.wmv','.dll','.exe','.xex'){
      if(![HtLink]::CreateHardLink($to,$f.FullName,[IntPtr]::Zero)){throw "Use a batch folder on the drive of the source: $to"}
    } else {Copy-Item -LiteralPath $f.FullName $to}
  }
  # Never write through a link: the name goes first, then the new file.
  if($Exe){Remove-Item -LiteralPath "$dest/hydrothunder.exe" -Force -ErrorAction SilentlyContinue; Copy-Item -LiteralPath $Exe "$dest/hydrothunder.exe"}
  if(Test-Path -LiteralPath "$extra/$name"){
    $from=(Resolve-Path -LiteralPath "$extra/$name").Path
    foreach($f in Get-ChildItem -LiteralPath $from -Recurse -File -Force){
      $to=$dest.FullName+$f.FullName.Substring($from.Length)
      [void][IO.Directory]::CreateDirectory((Split-Path $to))
      if(Test-Path -LiteralPath $to){Remove-Item -LiteralPath $to -Force}
      Copy-Item -LiteralPath $f.FullName $to
    }
  }
  Start-Job -ArgumentList "$PSScriptRoot/menu.ps1",$case,$plan,"$Cvars$own",$Players -ScriptBlock {
    param($menu,$case,$plan,$cvars,$players)
    Set-Location -LiteralPath $case
    $env:HT_TEST_PLAYERS="$players"
    $status=& $menu -Data "$case/data" -Out "$case/result" -Plan $plan -Cvars $cvars -FinishRace -ParallelBench
    $log=Get-Content "$case/data/logs/hydrothunder_001.log" -Raw
    [pscustomobject]@{Case=Split-Path $case -Leaf;Exit=$status;Closed=$log -match 'Title terminated, closing host'
      Errors=[regex]::Matches($log,'\[(error|critical)\]').Count}
  }
}
& "$PSScriptRoot/audio_meter.ps1" -Root $root -Jobs $jobs
$results=@($jobs | Receive-Job | Select-Object Case,Exit,Closed,Errors)
$results | Export-Csv "$root/results.csv" -NoTypeInformation
# The log cannot tell what was on screen: look at the pictures before accepting a run.
$results | Format-Table -AutoSize | Out-String -Width 200
