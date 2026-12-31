#!/usr/bin/env bash
# build_plugin_pgo.sh gen | use <windows|linux> <folder of *.profraw>: the renderer's profile, of real races. Run as root in WSL.
#
# gen compiles the renderer that records (it writes the profile every 100 frames, as the game leaves without running the exit
# handlers) and leaves it in $HTH_LAB/libs/gen. Put it in a copy of the game, start it with LLVM_PROFILE_FILE=<folder>/x-%p.profraw
# HT_PROFILE_FROM=<seconds from the first frame to the race> and race on two tracks (Linux without a card: tools/test/native/linux_game.sh).
# Without HT_PROFILE_FROM the pipelines compiled at the start weigh more than the race: 7% slower instead of 8% faster (25/12/2026).
# use merges the records into pgo/renderer-<system>.profdata, which build_lab.sh uses from then on. Commit that file.
# Each system has its own: the names and the inlining differ.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); lab=${HTH_LAB:-/root/hth-lab}
if [ "${1:?gen or use}" = gen ]; then
  RENDERER=GEN bash "$here/build_lab.sh" both rexgpu-native
  mkdir -p "$lab/libs/gen"; cp -p "$lab/linux/librexgpu-native.so" "$lab/windows/rexgpu-native.dll" "$lab/libs/gen/"
else
  "$lab/llvm-mingw/bin/llvm-profdata" merge -o "$here/../../pgo/renderer-$2.profdata" "$3"/*.profraw
  ls -la "$here/../../pgo"
fi
