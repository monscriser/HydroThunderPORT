param([string]$Case,[int]$Rights)
$ErrorActionPreference='Stop'
if((Test-Path $Case) -or (Test-Path data/logs)){throw 'use a new run'}
$c=';fps_limit=30;video_mode_refresh_rate=30.0;ht_perf_log=true;native_x_renderer=true;native_x_renderer_antialiasing=fsr_native;native_x_renderer_views=auto;native_x_renderer_camera_vote=true;native_x_renderer_object_motion=true;native_x_renderer_frame_generation=double;native_x_renderer_frame_generation_unsynced=true'
$p="w7000,A,A,S,w17000,P,A,w1800,P,A,w1800,P,A,w2200,P," + ('R,w450,'*$Rights) + "P,A,w2000,A,w9000,A,w700,A,w700,A,w700,A,w5000,P"
for($i=0;$i -lt 4;$i++){
  $p+=',G255/0,w3000,G255/5000,w1200,G255/0,w3000,G255/-5000,w1200,K'
  if($i%2 -eq 1){$p+=',P'}
}
$shots=New-Item -ItemType Directory -Path "$Case/shots"
$c+=';native_x_renderer_dump_generated='+$shots.FullName.Replace('\','/')
& ./menu.ps1 -Data data -Out $Case -Plan $p -Cvars $c
Move-Item data/logs "$Case/logs"
