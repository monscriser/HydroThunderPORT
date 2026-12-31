#!/usr/bin/env bash
# Linux/WSL only. Use an isolated bench seed, never a personal profile.
# Arguments: staged binaries, test data (game_data + user_data), repository root.
set -euo pipefail
bin=$(realpath "${1:?staged binaries}")
seed=$(realpath "${2:?isolated bench seed}")
repo=$(realpath "${3:?repository}")
if pgrep -x hydrothunder >/dev/null; then echo "Game already running" >&2; exit 1; fi
b=$(mktemp -d /var/tmp/hth-e06-boot.XXXXXXXX)
echo "$b"
mkdir "$b"/{home,xdg,settings,app,shots}
cd "$b/app"
cp "$bin"/{hydrothunder,librexgpu-native.so,librexgpu-xenos.so,librexruntime.so,libamd_fidelityfx_vk.so} .
export LD_LIBRARY_PATH="$PWD"
c++ -std=c++17 -I"$repo/app/src" "$repo/tools/test/native/fg_linux_bridge.cpp" -ldl -o "$b/check"
"$b/check" "$PWD/librexgpu-native.so"
if [[ -n "$(find "$seed"/{game_data,user_data} -type l -print -quit)" ]]; then
  echo "Use an isolated seed without links" >&2
  exit 1
fi
cp -r "$seed"/{game_data,user_data} .
cat > hydrothunder.toml <<'TOML'
fps_limit = 30
video_mode_refresh_rate = 30.0
vsync = false
ht_game_fullscreen = false
fullscreen = false
window_width = 640
window_height = 360
ht_output_width = 640
log_level = "info"
ht_write_logs = true
ht_shader_precompile = false
ht_import_on_start = false
TOML
printf '0 0 0 0 0 0 0 0\n' > ht_test_input.txt
export LD_LIBRARY_PATH="$PWD" HOME="$b/home" XDG_DATA_HOME="$b/xdg" HT_SETTINGS_ROOT="$b/settings"
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json SDL_VIDEO_DRIVER=x11 SDL_AUDIODRIVER=alsa SDL_AUDIO_DRIVER=alsa
echo "pcm.!default { type null }" > "$HOME/.asoundrc"
export HT_BOOT_TEST=1 LP_NUM_THREADS=6
export HT_TEST_CVARS="ht_write_logs=true;native_x_renderer=true;native_x_renderer_resolution_scale=0.5;native_x_renderer_antialiasing=fsr_native;native_x_renderer_views=auto;native_x_renderer_camera_vote=true;native_x_renderer_object_motion=true;native_x_renderer_frame_generation=double;native_x_renderer_frame_generation_unsynced=true;native_x_renderer_dump_generated=$b/shots;native_x_renderer_trace_interval=10"
unset WAYLAND_DISPLAY DISPLAY PULSE_SERVER DBUS_SESSION_BUS_ADDRESS
ulimit -c 0
# WSLg owns the normal X11 directory. Never mount over it in the caller's namespace.
export b
unshare --mount --propagation private bash -eu -o pipefail <<'PRIVATE'
mount -t tmpfs -o mode=1777 tmpfs /tmp
mkdir -m 1777 /tmp/.X11-unix
Xvfb -displayfd 3 -screen 0 960x540x24 -nolisten tcp 3>"$b/display" >"$b/xlog" 2>&1 &
xpid=$!
trap 'kill "$xpid" 2>/dev/null || true' EXIT
for i in {1..60}; do test -s "$b/display" && break; sleep .1; done
test -s "$b/display"
export DISPLAY=:$(cat "$b/display")
timeout -k 4 265 ./hydrothunder --ht_direct_launch=true --gpu_plugin=native > "$b/stdout.log" 2>&1 &
pid=$!
sleep 8
for i in {1..63}; do
  kill -0 "$pid" 2>/dev/null || break
  if ((i<28)); then
    button=4096; if ((i==3 || i==6)); then button=16; fi
    echo "$button 0 0 0 0 0 0 0" > ht_test_input.txt; sleep .85
    echo '0 0 0 0 0 0 0 0' > ht_test_input.txt; sleep 2
  else
    echo "0 255 0 0 $(( (i%3-1)*3800 )) 0 0 0" > ht_test_input.txt; sleep 5
  fi
  if ((i%4==0)); then python3 -c 'from PIL import ImageGrab; import sys,os;ImageGrab.grab(xdisplay=os.environ["DISPLAY"]).save(sys.argv[1])' "$b/shots/display-$i.png" || true; fi
done
status=0
wait "$pid" || status=$?
if [[ $status != 124 ]]; then echo "Unexpected exit $status" >&2; exit 1; fi
PRIVATE
grep -hE 'bridge=v|frame generation \(D123\)|\[error\]' logs/*.log
grep -q 'bridge=v' logs/*.log
grep -q 'Player 1 polled buttons=0 RT=255' logs/*.log
if grep -qE '\[error\]|\[critical\]' logs/*.log; then exit 1; fi
echo "Inspect the captured race and generated images before accepting this run."
