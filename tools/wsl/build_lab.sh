#!/usr/bin/env bash
# build_lab.sh [windows|linux|both] [target...]: compiles the working copy of this repository in the build folder (setup_lab.sh).
# Only what changed is compiled. Without targets: the game, the importer, the launcher and the libraries.
#   RENDERER=GEN        the renderer that records its profile (build_plugin_pgo.sh); as a rule it is compiled with the one in pgo/
#   HT_ID, HT_VERSION   written in the program; HT_MEASURE=1 records a play session (app/src/ht_diag.h)
# Results: $HTH_LAB/{windows,linux}; the libraries of the SDK in $HTH_LAB/sdk/out/{win,linux}-amd64.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); repo=$(cd "$here/../.." && pwd); lab=${HTH_LAB:-$HOME/hth-lab}
# Folders of one PC (HTH_...), if this one has them; without the file, everything comes from its public address or stays out.
[ ! -f "$repo/tools/wsl/local.sh" ] || . "$repo/tools/wsl/local.sh"
system=${1:-both}; [ $# = 0 ] || shift
# None of these is needed for the open parts: the game's code, made from your own copy (generate.sh), and the libraries of Intel, NVIDIA and AMD.
generated=${HTH_GENERATED:-} xess=${HTH_XESS:-} dlss=${HTH_DLSS:-} abseil=${HTH_ABSEIL:-} fsr=${HTH_FSR:-}
exec 9> "$lab/.building"; flock 9          # one build at a time
bash "$here/sync_lab.sh"
[ -d "$lab/generated" ] || [ -z "$generated" ] || rsync -a "$generated/" "$lab/generated/"
[ -z "$dlss" ] || rsync -rc "$dlss/" "$lab/dlss/"
[ -d "$lab/abseil" ] || [ -z "$abseil" ] || rsync -a --exclude=/.git "$abseil/" "$lab/abseil/"
rsync -rc "$repo/pgo/" "$repo/tools/windows-toolchain.cmake" "$lab/pgo/"
export HT_LLVM_MINGW_ROOT=$lab/llvm-mingw
one() {
  local build=$lab/$1 log=$lab/$1.log target renderer=${RENDERER:-USE} profile=$lab/pgo/renderer-$1.profdata; shift
  [ -s "$profile" ] || [ "$renderer" != USE ] || renderer=OFF
  target=("$@"); mkdir -p "$build"
  local options=(-DCMAKE_BUILD_TYPE=Release "-DREXSDK_DIR=$lab/sdk" "-DHT_GENERATED_DIR=$lab/generated" "-DHT_NXR_TRACE_DIR=$lab/nxr"
    "-DNATIVE_X_RENDERER_DILIGENT_DIR=$lab/diligent" -DREXGLUE_USE_VULKAN=ON
    -DREXGLUE_USE_D3D12=OFF -DREXGLUE_ENABLE_FIDELITYFX=OFF -DHT_PGO=USE "-DHT_RENDERER_PGO=$renderer" "-DHT_RENDERER_PROFILE=$profile" "-DHT_BUILD_ID=${HT_ID:-}" "-DHT_BUILD_VERSION=${HT_VERSION:-}"
    "-DHT_DIAG=$([ -n "${HT_MEASURE:-}" ] && echo ON || echo OFF)")
  [ ! -d "$lab/abseil" ] || options+=("-DFETCHCONTENT_SOURCE_DIR_ABSEIL-CPP=$lab/abseil")
  local game=(hydrothunder); [ -f "$lab/generated/sources.cmake" ] || { game=(); echo "without the game's code: everything but the game itself"; }
  if [ "$build" = "$lab/windows" ]; then
    [ -z "$fsr" ] || { mkdir -p "$build/_deps/fidelityfx"; cp -u "$fsr" "$build/_deps/fidelityfx/"; }
    [ -z "$xess" ] || options+=("-DHT_NXR_XESS_INCLUDE_DIR=$xess")
    [ ! -d "$lab/dlss" ] || options+=("-DHT_NXR_DLSS_DIR=$lab/dlss")
    options+=("-DCMAKE_TOOLCHAIN_FILE=$lab/pgo/windows-toolchain.cmake" "-DHT_PGO_PROFILE=$lab/pgo/hydrothunder-windows.profdata" "-DDILIGENT_CLANG_RELEASE_COMPILE_OPTIONS=-mssse3")
    [ ${#target[@]} -gt 0 ] || target=("${game[@]}" ht-import ht-launcher ht-game rexgpu-native rexgpu-xenos)
  else
    options+=("-DCMAKE_C_COMPILER=$lab/llvm-mingw/bin/clang" "-DCMAKE_CXX_COMPILER=$lab/llvm-mingw/bin/clang++"
      "-DCMAKE_AR=$lab/llvm-mingw/bin/llvm-ar" "-DCMAKE_RANLIB=$lab/llvm-mingw/bin/llvm-ranlib"
      -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON
      -DCMAKE_POSITION_INDEPENDENT_CODE=ON "-DHT_PGO_PROFILE=$lab/pgo/hydrothunder-linux.profdata")
    [ ${#target[@]} -gt 0 ] || target=("${game[@]}" ht-import ht-launcher rexgpu-native rexgpu-xenos)
  fi
  cmake -S "$lab/app" -B "$build" -G Ninja "${options[@]}" > "$log" 2>&1 &&
    nice ninja -C "$build" -j "${JOBS:-9}" -k 40 "${target[@]}" >> "$log" 2>&1 ||
    { grep -E "FAILED:|error:|CMake Error" -A3 "$log" | cut -c1-300 | head -${LINES_SHOWN:-60}; echo "$build FAILED"; return 1; }
  echo "$build OK"
}
code=0
case $system in
  both) one windows "$@" & a=$!; one linux "$@" & b=$!; wait $a || code=1; wait $b || code=1 ;;
  windows|linux) one "$system" "$@" || code=1 ;;
  *) echo "windows, linux or both"; exit 2 ;;
esac
echo "rc $code"; exit $code
