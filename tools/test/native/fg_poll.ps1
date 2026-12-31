# Run from an isolated bench with test data in ./data, using Windows PowerShell 5.1.
param([Parameter(Mandatory)][string]$Case,[ValidateSet("false","true")][string]$Unsync="false")
$Rights=3
$ErrorActionPreference='Stop'
if((Test-Path $Case) -or (Test-Path data/logs)){throw 'use a new run'}
$c=';fps_limit=30;video_mode_refresh_rate=30.0;ht_perf_log=true;native_x_renderer=true;native_x_renderer_antialiasing=fsr_native;native_x_renderer_views=auto;native_x_renderer_camera_vote=true;native_x_renderer_object_motion=true;native_x_renderer_frame_generation=double;native_x_renderer_frame_generation_unsynced='+$Unsync
$p="w7000,A,A,S,w17000,P,A,w1800,P,A,w1800,P,A,w2200,P," + ('R,w450,'*$Rights) + "P,A,w2000,A,w9000,A,w700,A,w700,A,w700,A,w5000,P"
$p+=',G140/0,w10500,P'
for($i=0;$i -lt 10;$i++){$p+=",T$i,w350"}
& "$PSScriptRoot/menu.ps1" -Data data -Out $Case -Plan "$p,P" -Cvars $c
if (!(Test-Path "$Case/T9/times.csv")) { throw "Missing steering sample" }
Move-Item data/logs "$Case/logs"
