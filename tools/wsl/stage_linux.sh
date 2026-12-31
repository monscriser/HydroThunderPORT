#!/usr/bin/env bash
# stage_linux.sh: $HTH_LAB/stage as an opened AppImage with what build_lab.sh made last, to run the program without packing it.
set -euo pipefail
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd); lab=${HTH_LAB:-/root/hth-lab}; s=$lab/stage; mkdir -p "$s"
if [ ! -e "$s/xextool-re" ]; then  # the files nobody compiles here, from a package that was tested
  package=${HTH_PACKAGE:-$(ls -t /mnt/c/Users/Monscriser/Documents/ChatGPT/HydroThunder/pacotes-reworked/*/*.AppImage | head -1)}
  t=$(mktemp -d "$lab/open.XXXXXX"); (cd "$t"; cp "$package" a; chmod +x a; ./a --appimage-extract > /dev/null)
  root=$(dirname "$(find "$t" -name xextool-re | head -1)"); cp -a "$root/." "$s/"; rm -rf "$t"
fi
for f in "$lab"/linux/{hydrothunder,ht-import,ht-launcher,librexgpu-native.so} "$lab"/sdk/out/linux-amd64/{librexruntime,librexgpu-xenos}.so; do cp --remove-destination "$f" "$s/"; done
for d in ui translations licenses steam_art; do cp -r --remove-destination "$repo/$d" "$s/"; done
