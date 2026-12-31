#!/usr/bin/env bash
# Linux/WSL: what the memory of the game is made of, in a race, with the draws dropped (nodraw_layer.c) as there is no GPU.
# memory_linux.sh <name> <folder with the recorder build (HT_DIAG_BUILD) and its libraries> [cvars]; FPS=<limit, 0 none>
set -uo pipefail
here=$(dirname "$(realpath "$0")"); name=$1 bin=$2 extra=${3:-}; seed=/mnt/c/Users/Monscriser/Documents/ChatGPT/HydroThunder/e06-hz/f109/seed
b=/var/tmp/hth-cpuab/$name; mkdir -p $b/{home,xdg,settings,app,shots}; cd $b/app
cp $bin/{hydrothunder,librexgpu-native.so,librexgpu-xenos.so,librexruntime.so,libamd_fidelityfx_vk.so} .
test -d /var/tmp/hth-cpuab/game_data || cp -r $seed/game_data /var/tmp/hth-cpuab/game_data
ln -sfn /var/tmp/hth-cpuab/game_data game_data; test -d user_data || cp -r $seed/user_data .
cat > hydrothunder.toml <<T
fps_limit = ${FPS:-30}
vsync = true
ht_game_fullscreen = false
fullscreen = false
window_width = 320
window_height = 180
ht_output_width = 320
log_level = "info"
ht_write_logs = true
ht_shader_precompile = false
ht_import_on_start = false
T
cp hydrothunder.toml $b/settings/
echo '0 0 0 0 0 0 0 0' > ht_test_input.txt
export LD_LIBRARY_PATH=$PWD HOME=$b/home XDG_DATA_HOME=$b/xdg HT_SETTINGS_ROOT=$b/settings VK_ICD_FILENAMES=${ICD:-/usr/share/vulkan/icd.d/lvp_icd.json} SDL_VIDEO_DRIVER=x11 SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
echo "pcm.!default { type null }" > $HOME/.asoundrc
export HT_BOOT_TEST=1 LP_NUM_THREADS=10 HT_TEST_CVARS="ht_write_logs=true;native_x_renderer=true;native_x_renderer_resolution_scale=0.25;native_x_renderer_trace_interval=5;$extra"
if [ -z "${DRAW:-}" ]; then
  mkdir -p /var/tmp/hth-cpuab/layer
  gcc -shared -fPIC -O2 "$here/nodraw_layer.c" -o /var/tmp/hth-cpuab/layer/libnodraw.so
  echo '{"file_format_version":"1.0.0","layer":{"name":"VK_LAYER_HTH_nodraw","type":"GLOBAL","library_path":"./libnodraw.so","api_version":"1.3.0","implementation_version":"1","description":"drops draws","functions":{"vkGetInstanceProcAddr":"nodraw_GetInstanceProcAddr","vkGetDeviceProcAddr":"nodraw_GetDeviceProcAddr"}}}' > /var/tmp/hth-cpuab/layer/nodraw.json
  export VK_LAYER_PATH=/var/tmp/hth-cpuab/layer VK_INSTANCE_LAYERS=VK_LAYER_HTH_nodraw
fi
unset WAYLAND_DISPLAY DISPLAY PULSE_SERVER DBUS_SESSION_BUS_ADDRESS; ulimit -c 0; export b
unshare --mount --propagation private bash -u <<'P'
mount -t tmpfs -o mode=1777 tmpfs /tmp; mkdir -m 1777 /tmp/.X11-unix
Xvfb -displayfd 3 -screen 0 640x360x24 -nolisten tcp 3>"$b/display" >"$b/xlog" 2>&1 & trap 'kill $(jobs -p) 2>/dev/null' EXIT
for i in {1..60}; do test -s $b/display && break; sleep .1; done; export DISPLAY=:$(cat $b/display)
${HEAP_OUT:+env LD_PRELOAD=/var/tmp/hth-cpuab/libheap_owner.so} ./hydrothunder --ht_direct_launch=true --gpu_plugin=native > $b/stdout.log 2>&1 & pid=$!
shot(){ python3 -c 'from PIL import ImageGrab; import sys,os;ImageGrab.grab(xdisplay=os.environ["DISPLAY"]).save(sys.argv[1])' $b/shots/$1.png; }
snap(){ date +%s.%N > $b/$1.time; cat /proc/$pid/task/*/stat > $b/$1.stat 2>/dev/null; grep -ho "renderer: frame [0-9]*:" logs/*.log | tail -1 > $b/$1.frame; }
sleep 8
for i in {1..27}; do k=4096; ((i==3||i==6)) && k=16; echo "$k 0 0 0 0 0 0 0" > ht_test_input.txt; sleep .8; echo '0 0 0 0 0 0 0 0' > ht_test_input.txt; sleep 1.8; done
shot menu; echo '0 255 0 0 0 0 0 0' > ht_test_input.txt; sleep 25; shot r0; [ -n "${HEAP_OUT:-}" ] && { touch $HEAP_OUT.go; sleep 3; }; cat /proc/$pid/smaps > $b/smaps; cat /proc/$pid/smaps_rollup /proc/$pid/status > $b/rollup
kill $pid; sleep 2; kill -9 $pid 2>/dev/null
P
python3 - $b/smaps <<'P'
import re,sys,collections
t=collections.Counter(); an=collections.Counter(); big=[]; name=None
def kind(n,p):
    if n.startswith('[heap]'): return 'malloc heap (main)'
    if n=='' : return 'anonymous'
    if 'hydrothunder' in n and '/' in n: return 'program'
    return re.sub(r'\.so.*','.so',n.split('/')[-1])[:40]
for l in open(sys.argv[1]):
    m=re.match(r'([0-9a-f]+)-([0-9a-f]+) (\S+) \S+ \S+ \S+\s*(.*)',l)
    if m: a,e=int(m[1],16),int(m[2],16); name=m[4].strip(); k=kind(name,m[3]); size=e-a; continue
    if l.startswith('Rss:'):
        v=int(l.split()[1]); t[k]+=v
        if v>8192: big.append((v>>10,size>>20,hex(a),k))
print('total MB',sum(t.values())>>10)
for k,v in t.most_common(14): print(f'  {v>>10:6} {k}')
print('largest: resident MB, size MB, address'); 
for x in sorted(big,reverse=True)[:28]: print('  ',*x)
P
