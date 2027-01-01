#!/usr/bin/env bash
# wayland_fullscreen.sh <name> <librexgpu-native.so> [SWAPHANG_NVIDIA=1]: the game with the swap chain of issue 18 (swaphang_layer.c).
# It simulates what the log of the player shows; it is not that player's driver. ok: it goes on presenting after the layer's turn.
set -uo pipefail
here=$(dirname "$(realpath "$0")"); lab=${HTH_LAB:-/root/hth-lab}; l=$lab/teste18/layer; mkdir -p "$l"
gcc -shared -fPIC -O2 "$here/swaphang_layer.c" -o "$l/libswaphang.so" || exit 9
echo '{"file_format_version":"1.0.0","layer":{"name":"VK_LAYER_HTH_swaphang","type":"GLOBAL","library_path":"./libswaphang.so","api_version":"1.3.0","implementation_version":"1","description":"issue 18","functions":{"vkGetInstanceProcAddr":"swaphang_GetInstanceProcAddr","vkGetDeviceProcAddr":"swaphang_GetDeviceProcAddr"}}}' > "$l/swaphang.json"
export VK_LAYER_PATH=$l VK_INSTANCE_LAYERS=VK_LAYER_HTH_swaphang SWAPHANG_AFTER=${SWAPHANG_AFTER:-40} ${3:-BENCH=1}
SO=$2 MODE=original bash "$here/linux_game.sh" "$1" "sleep ${T:-75}"
