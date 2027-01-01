#!/usr/bin/env bash
# build_200.sh [version] [measure]: the packages of Reworked, from the last commit of this repository. Run as root in the project's WSL.
# Everything is compiled by build_lab.sh; the programs of others come from $third, checked by hash.
# measure: only an AppImage that records a play session (app/src/ht_diag.h), never for players.
# Result: $packages/<commit>/, with the ZIP, the AppImage, SHA256.txt and package.json. Nothing is published.
set -euo pipefail
version=${1:-2.0.0}; measure=${2:-}
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
# Folders of one PC (HTH_...), if this one has them; without the file, everything comes from its public address or stays out.
[ ! -f "$repo/tools/wsl/local.sh" ] || . "$repo/tools/wsl/local.sh"
lab=${HTH_LAB:-$HOME/hth-lab}
third=${HTH_THIRD:?folder with the programs of others, listed below with their hashes}
packages=${HTH_PACKAGES:-$lab/packages}
# A worktree made on Windows names its Git folder by a Windows path.
dir=$repo/.git; [ -d "$dir" ] || { dir=$(sed -n 's/\r$//;s/^gitdir: //p' "$dir"); case $dir in [A-Za-z]:*) dir=$(wslpath -u "$dir");; esac; }
# What Git LFS stores in place of a file (this Linux has no git-lfs): its hash and size, so a change still shows.
lfs='f=$(mktemp); cat > $f; printf "version https://git-lfs.github.com/spec/v1\noid sha256:%s\nsize %s\n" $(sha256sum < $f | cut -c1-64) $(stat -c %s $f); rm $f'
git() { command git -c safe.directory='*' -c filter.lfs.clean="$lfs" -c core.autocrlf=true --git-dir="$dir" --work-tree="$repo" -C "$repo" "$@"; }
git rev-parse HEAD > /dev/null

parts=(app native pgo assets licenses ui translations steam_art tools/wsl tools/AppRun tools/recomplauncher/recomplauncher.json tools/hydrothunder.desktop)
test -z "$(git status --porcelain -- "${parts[@]}")" || { git status --short -- "${parts[@]}"; echo "commit these first"; exit 1; }
id=$(git rev-parse --short=10 HEAD)${measure:+-medicao}
test ! -e "$packages/$id" || { echo "already there: $packages/$id"; exit 1; }
HT_ID=$id HT_VERSION=$version HT_MEASURE=$measure bash "$repo/tools/wsl/build_lab.sh" "$([ -n "$measure" ] && echo linux || echo both)"

b=$(mktemp -d "$lab/package.XXXXXX"); trap 'rm -rf "$b"' EXIT; mkdir "$b/windows" "$b/linux"
take() { while read -r hash name; do cp "$third/$1/$name" "$b/$2/"; echo "$hash  $b/$2/$name" | sha256sum -c --quiet; done; }
cp "$lab"/linux/{hydrothunder,ht-import,ht-launcher,librexgpu-native.so} "$lab"/sdk/out/linux-amd64/{librexruntime,librexgpu-xenos}.so "$b/linux/"
"$lab/llvm-mingw/bin/llvm-strip" "$b"/linux/*
# The game keeps its function names and the mark of the compiler: without them Microsoft's automatic model took it for a virus.
cp "$lab/linux/hydrothunder" "$b/linux/"; "$lab/llvm-mingw/bin/llvm-strip" --strip-debug "$b/linux/hydrothunder"
take linux linux <<'LIST'
e56e4bf3bc46199cd79b51d6135a63dba78a25c09e9b579059dd947e6e604c43 xextool-re
f9fd44899091c50199e7b6be99d5403837a7fdc3e488bae0ced28eb0bb4c999c libamd_fidelityfx_vk.so
LIST
if [ -z "$measure" ]; then
  cp "$lab"/windows/{hydrothunder.exe,ht-import.exe,rexgpu-native.dll} "$lab"/sdk/out/win-amd64/{librexruntime,rexgpu-xenos}.dll "$b/windows/"
  cp "$lab/windows/ht-game.exe" "$b/windows/HydroThunder.exe.new"; cp "$lab/windows/ht-launcher.exe" "$b/windows/Launcher-Config.exe"
  "$lab/llvm-mingw/bin/llvm-strip" "$b"/windows/*
  mv "$b/windows/HydroThunder.exe.new" "$b/windows/HydroThunder.exe"  # beside hydrothunder.exe, which only this system tells apart
  take windows windows <<'LIST'
e9b063e6b2a22e54bed5ea56df4bd8a38b9f756f0061b2cf7eab61afdc897bdd xextool-re.exe
81fb50f0866840d7e5a1d35d48cf31adc02f623a61d8b77daf62881e1e59401b libc++.dll
b0636a4281610124704adb2be2edf5642e830d86c68b7f27dbc9c8154705a780 libunwind.dll
a1624cc4238fef046f30c4d80ce3f47be63fc5f5373f49e3ee9edb9960f54c78 amd_fidelityfx_vk.dll
251659dd84a3e84de67c886a4186e01f3eca49b00641906fe38bb6b807e5d5b7 libxess.dll
LIST
fi
# enhanced-shaders.bin: what a start with the effects on writes in an empty cache ("ahead: done, 408 materials made"). Made again when the
# text of ht_fx_shaders.h or ht_fx_materials.inc changes: with an old one the game still runs, and compiles for minutes (then "known" is not 408).
# 5841096A.pipelines: tools/shaders/merge_pipelines.py --effects, from play on the 11 tracks with the effects on and off. Made again with it. When only the text of the effects changed: tools/shaders/move_pipelines.py.
for system in windows linux; do take . $system <<'LIST'
363decde613a772512846e93da3787adb04875ec9d7579ee775ca39ea856000e 5841096A.pipelines
44936b1b353cb11fd9d0851c3b159ddcc2c1d4e40bce797b045dcfef35973121 enhanced-shaders.bin
LIST
done
GIT_DIR=$dir GIT_WORK_TREE=$repo python3 "$repo/tools/wsl/package_200.py" "$b/out" --version "$version" --id "$id" $([ -n "$measure" ] || echo "--windows $b/windows") --linux "$b/linux" --runtime "$third/carregador.AppImage"
mkdir -p "$packages/$id"; cp "$b"/out/{*.AppImage,SHA256.txt,package.json} "$packages/$id/"; [ -n "$measure" ] || cp "$b"/out/*.zip "$packages/$id/"
(cd "$packages/$id" && sha256sum -c SHA256.txt)
