#!/usr/bin/env bash
# launcher_photos.sh <name> <tab> <sub> <WxH> <pt|en|es> <plan> : the Linux launcher in a screen of its own. Plan: P photo, w<s>, @x/y click, !scancode, ~n wheel, "text
# $HTH_LAB/stage holds an opened AppImage with the program of the last build (stage_linux.sh).
if [ -z "${INNS:-}" ]; then INNS=1 exec unshare --mount --propagation private bash -c 'mount -t tmpfs -o mode=1777 tmpfs /tmp; mkdir -m 1777 /tmp/.X11-unix; exec bash "$0" "$@"' "$0" "$@"; fi
lab=${HTH_LAB:-/root/hth-lab}; r=/mnt/c/Users/Monscriser/Documents/ChatGPT/HydroThunder/reworked; out=$r/runs/$1; mkdir $out || exit 9
b=$(mktemp -d $lab/ui.XXXXXX); cp -rl $lab/stage/. $b/; ln -s $r/bench-skins/game_data $b/game_data; mkdir -p $b/{home,xdg,settings}; cd $b; rm -f ht_test_*; [ -n "$ACCOUNT" ] && mkdir -p settings/mods && cp $ACCOUNT settings/mods/account.json
{ echo "ht_game_mode = \"${MODE:-reworked}\""; echo "ht_ui_language = \"$5\""; echo 'ht_mod_catalog = "'"${CATALOG:-http://127.0.0.1:18940/catalog.json}"'"'; } > settings/hydrothunder.toml; sed 's/\r$//' $r/bench3-settings/build-version.txt > settings/build-version.txt
export HOME=$b/home XDG_DATA_HOME=$b/xdg HT_SETTINGS_ROOT=$b/settings HT_TEST_LAUNCHER_INPUT=1 VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json LP_NUM_THREADS=2 SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=dummy LD_LIBRARY_PATH=$b HT_LAUNCHER_TAB=$2 HT_LAUNCHER_SUB=$3 HT_LAUNCHER_SIZE=$4
unset WAYLAND_DISPLAY DISPLAY PULSE_SERVER DBUS_SESSION_BUS_ADDRESS; ulimit -c 0
Xvfb -displayfd 3 -screen 0 $4x24 -nolisten tcp 3>$b/display >$b/xlog 2>&1 & xp=$!
for k in {1..60}; do test -s $b/display && break; sleep .1; done; export DISPLAY=:$(cat $b/display)
./hydrothunder --ht_import_on_start=true --ht_write_logs=true > $out/run.log 2>&1 & gp=$!
n=0; k=0; IFS=, read -ra steps <<< "$6"
for s in "${steps[@]}"; do case $s in
 P) python3 -c "from PIL import ImageGrab;ImageGrab.grab(xdisplay='$DISPLAY').save('$out/$(printf %02d $n).png')"; n=$((n+1));;
 w*) sleep ${s:1};;
 *) k=$((k+1)); a=${s:1}; case ${s:0:1} in @) v="click ${a/\// }";; !) v="key $a";; "~") v="wheel $a";; *) v="text $a";; esac; echo "$k $v" > ht_test_keys.txt; sleep .8;;
esac; done
cp settings/hydrothunder.toml $out/; kill $gp; sleep 1; kill -9 $gp 2>/dev/null; kill $xp; [ -f settings/mods/account.json ] && cp settings/mods/account.json $out/; grep -hi "ht-mods\|error\]\|critical\|imgui" $(find $b/settings -name "*.log") | cut -c1-200 | sort -u | head -5; rm -rf $b
