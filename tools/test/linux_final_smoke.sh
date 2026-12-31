#!/usr/bin/env bash
# Validate the original 1.3.0 PGO AppImage on an isolated software Vulkan display.
# Usage: linux_final_smoke.sh APPIMAGE GAME_DATA CONFIG SAVE_FIXTURE|- OUT [race_lifecycle.py options]
set -euo pipefail
script=$(realpath "$0")
if [[ ${1:-} != --inside ]]; then
    if (( $# < 5 )); then
        echo 'Uso: linux_final_smoke.sh APPIMAGE GAME_DATA CONFIG SAVE_FIXTURE|- OUT [opções do ciclo de corrida]' >&2
        exit 2
    fi
    image=$(realpath -e "$1")
    data=$(realpath -e "$2")
    config=$(realpath -e "$3")
    saves=$4
    if [[ "$saves" != - ]]; then saves=$(realpath -e "$saves"); fi
    out=$(realpath -m "$5")
    shift 5
    test -f "$data/Base.apf"
    mkdir "$out"
    stage=$(mktemp -d /var/tmp/hth-e01-linux.XXXXXXXX)
    printf '%s\n' "$stage" > "$out/stage.txt"
    cp -- "$image" "$stage/HydroThunder.AppImage"
    cd "$stage"
    printf '34a4c29605119215e196547271f1b95dbfc481287a1e734808db5bdc6893f3c9  HydroThunder.AppImage\n' |
        sha256sum -c | tee "$out/hash.txt"
    chmod u+x HydroThunder.AppImage
    ./HydroThunder.AppImage --appimage-extract > "$out/extract.log"
    cd squashfs-root/usr/bin
    cp -a "$data" game_data
    if [[ "$saves" == - ]]; then mkdir user_data; clean_profile=1
    else cp -a "$saves" user_data; clean_profile=0
    fi
    sha256sum hydrothunder ./*.so* > "$out/binaries.txt"
    ldd ./hydrothunder > "$out/ldd.txt"
    if grep -q 'not found' "$out/ldd.txt"; then exit 1; fi
    mkdir "$stage/"{settings,xdg,home}
    python3 - "$config" <<'PY'
from pathlib import Path
import re
import sys

config = Path(sys.argv[1]).read_text(encoding="utf-8-sig")
for key, value in {
    "ht_perf_log": "true", "ht_write_logs": "true", "ht_game_fullscreen": "false",
    "fullscreen": "false", "ht_import_on_start": "false", "window_width": "960",
    "window_height": "540", "ht_output_width": "960", "log_level": '"warn"',
}.items():
    config, changed = re.subn(rf"(?m)^{key}\s*=.*$", f"{key} = {value}", config)
    if not changed:
        config += f"\n{key} = {value}\n"
Path("hydrothunder.toml").write_text(config, encoding="utf-8")
PY
    cp hydrothunder.toml "$out/config.toml"
    exec env -u WAYLAND_DISPLAY -u DISPLAY -u PULSE_SERVER -u DBUS_SESSION_BUS_ADDRESS \
        xvfb-run -a -s '-screen 0 960x540x24 -nolisten tcp' \
        bash "$script" --inside "$stage" "$out" "$clean_profile" "$@"
fi

stage=$2
out=$3
clean_profile=$4
shift 4
[[ "$stage" == /var/tmp/hth-e01-linux.* && -x "$stage/squashfs-root/AppRun" ]]
root="$stage/squashfs-root"
bin="$root/usr/bin"
export HOME="$stage/home" XDG_DATA_HOME="$stage/xdg" HT_SETTINGS_ROOT="$stage/settings"
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json SDL_VIDEO_DRIVER=x11 SDL_AUDIODRIVER=dummy
export HT_BOOT_TEST=1 LP_NUM_THREADS=4 HT_TEST_CVARS='ht_perf_log=true;ht_write_logs=true;log_level=warn'
# Two llvmpipe runs exhausted this WSL VM. Hold the lock until the game exits.
lock="/var/tmp/hth-e01-lavapipe-$UID"
mkdir -m 700 "$lock" 2>/dev/null || [[ -d "$lock" && -O "$lock" && ! -L "$lock" ]]
exec 9<"$lock"
if ! flock -n 9; then echo 'Outra execução da bancada Vulkan por software está ativa.' >&2; exit 1; fi
cd "$bin"
pad() {
    printf '%s %s 0 0 %s 0 0 0\n' "$1" "$2" "$3" > ht_test_input.new
    mv ht_test_input.new ht_test_input.txt
}
pad 0 0 0
launch="$XDG_DATA_HOME/HydroThunderRecompiled/logs/appimage-launch.log"
game="$bin/logs/hydrothunder_001.log"
nice -n 12 "$root/AppRun" --ht_direct_launch=true &
pid=$!
hud_pid=
cleanup() {
    result=$?
    if [[ -n "$hud_pid" ]]; then
        kill -TERM "$hud_pid" 2>/dev/null || true
        wait "$hud_pid" 2>/dev/null || true
    fi
    pad 0 0 0
    kill -TERM "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    if [[ -f "$launch" ]]; then cp "$launch" "$out/appimage-launch.log"; fi
    if [[ -f "$game" ]]; then cp "$game" "$out/game.log"; fi
    printf '%s\n' "$result" > "$out/exit-code.txt"
}
trap cleanup EXIT
capture() {
    python3 - "$out/$1.png" <<'PY'
from PIL import ImageGrab
import os
import sys

ImageGrab.grab(xdisplay=os.environ["DISPLAY"]).save(sys.argv[1])
PY
}

deadline=$((SECONDS + 90))
until grep -qs 'integration input enabled' "$game"; do
    kill -0 "$pid"
    if (( SECONDS >= deadline )); then echo 'Controle virtual não inicializou.' >&2; exit 1; fi
    sleep 1
done
race='\[ht-perf\].*draws=[1-9][0-9]{3}.* zpd=[1-9][0-9]'
race_evidence=
if (( clean_profile )); then
    python3 "$(dirname "$script")/race_hud.py" "$out/hud" --timeout 195 &
    hud_pid=$!
fi
for ((i=0; i<90; i++)); do
    if (( i == 3 || (clean_profile && i % 12 == 8) )); then pad 16 0 0
    else pad 4096 0 0
    fi
    sleep .25
    pad 0 0 0
    sleep 1.8
    kill -0 "$pid"
    if grep -qsE "$race" "$game"; then race_evidence=draws_zpd; break; fi
    if [[ -s "$out/hud/hud.json" ]] &&
        tail -70 "$game" | grep -E '\[ht-perf\].*draws=[1-9][0-9]{3}' >/dev/null; then
        race_evidence=hud
        break
    fi
done
capture scene
if [[ -z "$race_evidence" ]]; then echo 'A bancada não identificou a corrida.' >&2; exit 1; fi
printf '%s\n' "$race_evidence" > "$out/race-evidence.txt"

lifecycle() {
    local child
    child=$(pgrep -P "$pid" -x hydrothunder)
    python3 "$(dirname "$script")/race_lifecycle.py" --sandbox "$bin" \
        --pid "$child" --log "$game" --output "$out/lifecycle" "$@"
}
for ((i=1; i<=$#; i++)); do
    if [[ "${!i}" == --mode=finish ]] ||
        [[ "${!i}" == --mode && $i -lt $# && "${@:i+1:1}" == finish ]]; then
        # Leave the throttle untouched before replaying a full race.
        lifecycle "$@"
        exit
    fi
done

pad 0 255 0
deadline=$((SECONDS + 45))
until grep -qs 'Player 1 polled buttons=0 RT=255' "$game"; do
    kill -0 "$pid"
    if (( SECONDS >= deadline )); then echo 'O jogo não leu o acelerador.' >&2; exit 1; fi
    sleep .25
done
sleep 10
pad 0 0 0
capture race
printf 'PASS: runtime, evidência de corrida (%s) e acelerador virtual\n' "$race_evidence" | tee "$out/smoke.txt"

if (( $# )); then
    lifecycle "$@"
fi
