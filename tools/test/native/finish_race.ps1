param([Parameter(Mandatory)][string]$Case,[ValidateRange(0,10)][int]$Rights=0,[ValidateRange(1,100)][int]$Cycles=75)
# Test bench only. Launch with PowerShell 5.1 from the folder containing a private data copy.
# A finish.flag in the new case folder ends the next driving cycle and requests a controlled exit.
if(!(Test-Path data/ht-bench-only.txt)){throw "Use an isolated copy marked ht-bench-only.txt"}
$ErrorActionPreference='Stop'
if((Test-Path $Case) -or (Test-Path data/logs)){throw 'use a new run'}
$c=';fps_limit=30;video_mode_refresh_rate=30.0;ht_perf_log=true;native_x_renderer=true;native_x_renderer_antialiasing=fsr_native;native_x_renderer_views=auto;native_x_renderer_camera_vote=true;native_x_renderer_object_motion=true;native_x_renderer_frame_generation=double;native_x_renderer_frame_generation_unsynced=true'
$p="w7000,A,A,S,w17000,P,A,w1800,P,A,w1800,P,A,w2200,P," + ('R,w450,'*$Rights) + "P,A,w2000,A,w9000,A,w700,A,w700,A,w700,A,w5000,P"
for($i=0;$i -lt $Cycles;$i++){
  $p+=',G255/0,w3000,G255/5000,w1200,G255/0,w3000,G255/-5000,w1200'
  if($i%2 -eq 0){$p+=',P'}
  $p+=',K,CHECK'
}
$p+=',EXIT,N,w800,P,H,w3500,N,w500,P,32768,P,A,w2400'
$status = & "$PSScriptRoot/menu.ps1" -FinishRace -Data data -Out $Case -Plan $p -Cvars $c
Write-Output $status
Move-Item data/logs "$Case/logs"
if($status -notmatch "^exit 0( |$)"){throw "Unexpected exit: $status"}
