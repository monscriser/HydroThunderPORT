#!/usr/bin/env bash
# linux_game.sh <name> <plan>: the game of $HTH_LAB/stage (stage_linux.sh) on a private X server and without a graphics card (llvmpipe).
# plan: shell text with `press <pad buttons> <seconds after> [seconds held]`, `hold <the eight fields of ht_test_input.txt>`, `shot` and sleep.
#   SO=<librexgpu-native.so>  another renderer     ARGS="--cvar=value ..."     FPS=<limit>     MODE=original
#   PROFILES=<folder>         where a renderer that records leaves its profile (build_plugin_pgo.sh)
set -uo pipefail
if [ -z "${INNS:-}" ]; then INNS=1 exec unshare --mount --propagation private bash -c 'mount -t tmpfs -o mode=1777 tmpfs /tmp; mkdir -m 1777 /tmp/.X11-unix; exec bash "$0" "$@"' "$0" "$@"; fi
lab=${HTH_LAB:-/root/hth-lab} r=/mnt/c/Users/Monscriser/Documents/ChatGPT/HydroThunder/reworked
out=$r/runs/$1; mkdir "$out" || exit 9
b=$(mktemp -d "$lab/game.XXXXXX"); mkdir "$b"/{app,home,xdg,settings}; cp -r "$lab/stage/." "$b/app/"; cd "$b/app"
[ -e game_data ] || ln -s "$r/bench-skins/game_data" .
[ -z "${SO:-}" ] || cp --remove-destination "$SO" librexgpu-native.so
sed "s/\r\$//;s/^gpu_plugin.*/gpu_plugin = \"native\"/;s/^ht_antialiasing.*/ht_antialiasing = 0/;s/^fps_limit.*/fps_limit = ${FPS:-30}/;s/^hd_textures.*//" "$r/bench-skins/settings/hydrothunder.toml" > ../settings/hydrothunder.toml
export HOME=$b/home XDG_DATA_HOME=$b/xdg HT_SETTINGS_ROOT=$b/settings HT_BOOT_TEST=1 LD_LIBRARY_PATH=$b/app VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
export SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=dummy SDL_AUDIODRIVER=dummy; [ -z "${PROFILES:-}" ] || export LLVM_PROFILE_FILE="$PROFILES/linux-%p.profraw"
unset WAYLAND_DISPLAY DISPLAY PULSE_SERVER DBUS_SESSION_BUS_ADDRESS; ulimit -c 0
Xvfb -displayfd 3 -screen 0 1280x720x24 -nolisten tcp 3>"$b/display" >"$b/xlog" 2>&1 & xp=$!
for k in {1..60}; do test -s "$b/display" && break; sleep .1; done; export DISPLAY=:$(cat "$b/display")
hold() { echo "$*" > i.new; mv i.new ht_test_input.txt; }
press() { hold "$1 0 0 0 0 0 0 0"; sleep "${3:-.5}"; hold "0 0 0 0 0 0 0 0"; sleep "$2"; }
n=0; shot() { python3 -c "from PIL import ImageGrab;ImageGrab.grab(xdisplay='$DISPLAY').save('$out/$(printf %02d $n).png')"; n=$((n+1)); }
hold 0 0 0 0 0 0 0 0
./hydrothunder --ht_direct_launch=true --ht_game_mode=${MODE:-reworked} --ht_write_logs=true ${ARGS:-} > "$out/run.log" 2>&1 & gp=$!
eval "$2"
kill $gp; sleep 2; kill -9 $gp 2>/dev/null; kill $xp
find "$b" -name '*.log' -size +0 -exec cat {} + > "$out/game.log"; grep -i 'error\]\|critical' "$out/game.log" | cut -c1-200 | sort -u | head
rm -rf "$b"
