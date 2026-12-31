#!/usr/bin/env bash
# generate.sh <game folder>: makes the C++ code of the game from your own copy, with the tool of the ReXGlue SDK.
# The folder holds default.xex of the updated game (0.0.2.1), extracted: the launcher leaves it in game_data. After setup_lab.sh, before build_lab.sh.
# Result: $HTH_LAB/generated. That code belongs to the game: keep it to yourself, never in Git.
set -euo pipefail
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd); lab=${HTH_LAB:-$HOME/hth-lab}; game=$(realpath "${1:?folder with default.xex}")
test -f "$game/default.xex"; test ! -e "$lab/generated" || { echo "already there: $lab/generated"; exit 1; }
bash "$repo/tools/wsl/sync_lab.sh"
cc=$lab/llvm-mingw/bin
cmake -S "$lab/app" -B "$lab/codegen" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DREXSDK_DIR=$lab/sdk" "-DHT_GAME_DATA_ROOT=$game" "-DCMAKE_C_COMPILER=$cc/clang" \
  "-DCMAKE_CXX_COMPILER=$cc/clang++" "-DCMAKE_AR=$cc/llvm-ar" "-DCMAKE_RANLIB=$cc/llvm-ranlib" -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld \
  -DREXGLUE_USE_VULKAN=ON -DREXGLUE_USE_D3D12=OFF -DREXGLUE_ENABLE_FIDELITYFX=OFF > "$lab/codegen.log" 2>&1 &&
  ninja -C "$lab/codegen" generate-all >> "$lab/codegen.log" 2>&1 || { tail -30 "$lab/codegen.log"; exit 1; }
test -f "$lab/app/generated-updated/sources.cmake"; mv "$lab/app/generated-updated" "$lab/generated"; echo "GENERATED $lab/generated"
