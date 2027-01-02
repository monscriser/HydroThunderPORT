#!/usr/bin/env bash
# setup_lab.sh: makes the build folder of the project from nothing, on Ubuntu 24.04 (a PC, WSL or GitHub Actions). See docs/BUILDING.md.
# The SDK, DiligentCore and the compiler come from their public addresses, at fixed versions, or from the folders named in local.sh.
#   native/nxr            the renderer (edit it here, sync_lab.sh takes it over)
#   tools/wsl/native      what changes in the SDK and in Diligent, as patches
#   pgo                   the profiles of the game and of the renderer
# Result: $HTH_LAB (default ~/hth-lab) with sdk, nxr, diligent, app and llvm-mingw. Then build_lab.sh. Nothing of the game is needed.
set -euo pipefail
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
# Folders of one PC (HTH_...), if this one has them; without the file, everything comes from its public address or stays out.
[ ! -f "$repo/tools/wsl/local.sh" ] || . "$repo/tools/wsl/local.sh"
lab=${HTH_LAB:-$HOME/hth-lab}
archive=${HTH_ARCHIVE:-}      # folder with a clone of rexglue-sdk and its submodules
diligent=${HTH_DILIGENT:-}    # DiligentCore with the patches of native/nxr/diligent_patches
diligent_revision=074060cfd1db73064d7a18cf40df86af6531520c
mingw=llvm-mingw-20261006-ucrt-ubuntu-22.04-x86_64 mingw_sha256=5f9c6ed95b2d4bdb2869a488c5fd5857fbdabcf288a0aa3eb1da43f6a08d8ab4
native=$repo/tools/wsl/native
export GIT_CONFIG_COUNT=2 GIT_CONFIG_KEY_0=safe.directory GIT_CONFIG_VALUE_0='*' GIT_CONFIG_KEY_1=core.autocrlf GIT_CONFIG_VALUE_1=false
mkdir -p "$lab"; cd "$lab"

echo "== SDK"
# clone <address> <commit> <folder>: only that commit, with its submodules
clone() {
  rm -rf "$3.new"; git init -q "$3.new"; git -C "$3.new" remote add origin "$1"
  git -C "$3.new" fetch -q --depth 1 origin "$2"; git -C "$3.new" -c advice.detachedHead=false checkout -q FETCH_HEAD
  git -C "$3.new" submodule update -q --init --recursive --depth 1 --jobs 8; mv "$3.new" "$3"
}
[ -d sdk-base ] || if [ -n "$archive" ]; then rsync -a --exclude=/out/ "$archive/rexglue-sdk/" sdk-base/; else
  clone https://github.com/rexglue/rexglue-sdk.git "$(python3 -c "import json;print(json.load(open('$repo/patches/provenance.json'))['sdk']['revision'])")" sdk-base; fi
rm -rf sdk; cp -a sdk-base sdk
revision=$(python3 -c "import json;print(json.load(open('$repo/patches/provenance.json'))['sdk']['revision'])")
test "$(git -C sdk rev-parse HEAD)" = "$revision"
clean() { git -C "$1" config core.autocrlf false; git -C "$1" config core.fileMode true; rm -f "$1/.git/index"; git -C "$1" reset -q --hard; }
clean sdk
git -C sdk submodule foreach --recursive -q 'echo "$toplevel/$sm_path"' | while read -r m; do
  if [ -e "$m/.git" ]; then git -C "$m" config core.autocrlf false; git -C "$m" config core.fileMode true; git -C "$m" reset -q --hard; fi
done
clean_apply() { git -C "$1" apply --whitespace=nowarn "${@:3}" "$2"; }
clean_apply sdk "$native/rexglue.diff"
cp -a "$repo/sdk-extra/." sdk/
clean_apply sdk/thirdparty/FFmpeg "$native/ffmpeg.diff"
clean_apply sdk "$native/native-sdk.diff"
# This one is against the untouched commit: it holds the earlier changes of the same files.
grep '^+++ b/' "$native/ally-fixes-sdk-full.diff" | sed 's/^+++ b.//; s/\t.*//' | (cd sdk && xargs git checkout -q HEAD --)
clean_apply sdk "$native/ally-fixes-sdk-full.diff"
for f in audio-memory timer-sleep image-jpeg; do clean_apply sdk "$native/$f.diff"; done
python3 - "$native/live-settings.diff" > live-sdk.diff <<'P'
import re, sys
part = re.split(r'(?m)^(?=--- a/)', open(sys.argv[1], encoding='utf-8', newline='').read())
sys.stdout.write(''.join(p.replace('/sdk/src/', '/src/') for p in part if p.startswith('--- a/sdk/')))
P
clean_apply sdk "$lab/live-sdk.diff"
clean_apply sdk "$native/memory-sdk.diff"
clean_apply sdk "$native/idle-wakes.diff"   # the waits of the window, asleep
clean_apply sdk "$native/asleep-waits.diff"   # waits for several objects and for the GPU, asleep until told (off)
clean_apply sdk "$native/audio-count.diff"   # what the sound card asked for and the game did not have

echo "== Diligent"
if [ -n "$diligent" ]; then rsync -a --delete --exclude=/.git/ "$diligent/" diligent/
  # That folder is shared: the patches of this project alone are not in it.
  [ -f diligent/Graphics/GraphicsEngineVulkan/include/SPIRVPack.hpp ] || patch -s -p1 -d diligent < "$repo"/native/nxr/diligent_patches/0013-*.patch
else
  [ -d diligent-base ] || clone https://github.com/DiligentGraphics/DiligentCore.git $diligent_revision diligent-base
  rsync -a --delete --exclude=/.git diligent-base/ diligent/
  # The three patches of Diligent's own SuperResolution are for games that use it; this one does not.
  for f in "$repo"/native/nxr/diligent_patches/*.patch; do case $f in *SuperResolution*) ;; *) patch -s -p1 -d diligent < "$f" ;; esac; done
fi
patch -s -p1 -d diligent/Graphics/GraphicsEngineVulkan/src < "$native/ally-fixes-diligent.diff"
python3 - "$native/lean-draws.diff" > lean-diligent.diff <<'P'
import re, sys
part = re.split(r'(?m)^(?=--- a/)', open(sys.argv[1], encoding='utf-8', newline='').read())
sys.stdout.write(''.join(p.replace('/diligent-core/', '/') for p in part if p.startswith('--- a/diligent-core/')))
P
patch -s -p1 -d diligent < lean-diligent.diff
patch -s -p1 -d diligent < "$native/memory-diligent.diff"   # large resources in pages of their own
patch -s -p1 -d diligent < "$native/wayland-fullscreen-diligent.diff"   # a swap chain that never frees an image (issue 18)

echo "== compiler"
[ -x llvm-mingw/bin/clang ] || if [ -n "${HTH_LLVM_MINGW:-}" ]; then cp -a "$HTH_LLVM_MINGW" llvm-mingw; else
  curl -fsSL -o mingw.tar.xz "https://github.com/mstorsjo/llvm-mingw/releases/download/20261006/$mingw.tar.xz"
  echo "$mingw_sha256  mingw.tar.xz" | sha256sum -c --quiet; tar xf mingw.tar.xz; mv $mingw llvm-mingw; rm mingw.tar.xz
fi
# The names of the Windows headers are written with capitals in the sources.
{   headers=llvm-mingw/x86_64-w64-mingw32/include
  grep -rhoE --include=*.{h,hpp,c,cpp,inl} '#\s*include\s*<[A-Za-z0-9_]+\.[hH]>' "$repo/native/nxr/src" "$repo/app/src" diligent/Platforms diligent/Graphics diligent/Common sdk/src sdk/include sdk/thirdparty | sed -E 's/.*<([^>]+)>.*/\1/' | sort -u | tr -d '\r' | while IFS= read -r h; do
    [ "$h" = "${h,,}" ] || [ -e "$headers/$h" ] || [ ! -e "$headers/${h,,}" ] || ln -s "${h,,}" "$headers/$h"; done; }
ln -sfn libshlwapi.a llvm-mingw/x86_64-w64-mingw32/lib/libShlwapi.a
bash "$repo/tools/wsl/sync_lab.sh"
echo "LAB OK $lab"
