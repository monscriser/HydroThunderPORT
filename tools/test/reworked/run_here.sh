#!/usr/bin/env bash
# run_here.sh: run_all.sh with the places of this PC (the lab of tools/wsl/setup_lab.sh). As root in the project's WSL.
M=/mnt/c/Users/Monscriser; O="/mnt/e/PROJETOS ANTIGOS/HYDROTHUNDER NATIVO/HydroThunder-oficina"; L=${HTH_LAB:-/root/hth-lab}; W=$L/tests.$$
python3 -c "
from PIL import Image,ImageDraw
i=Image.new('RGBA',(400,300),(0,0,0,0));ImageDraw.Draw(i).ellipse((40,40,360,260),fill=(255,60,0,255));i.save('$W.png')"
python3 -c "
import sys,pathlib,zipfile
for z in pathlib.Path(sys.argv[1]).glob('*.zip'):
    to = pathlib.Path(sys.argv[2], z.stem); to.mkdir(parents=True)
    f = zipfile.ZipFile(z)
    for n in f.namelist():
        if not n.endswith('/'): (to / pathlib.Path(n).name).write_bytes(f.read(n))" "$O/barcos-teste" "$W.kit/BARCOS"
HT_SKINS_GLB="$O/barcos-skins/Kyuubi.glb" HT_SMOKE_GLB="$O/barcos-skins/Brutus.glb" bash "$(dirname "$0")/run_all.sh" $M/Documents/ChatGPT/HydroThunder/reworked/bench-skins/game_data/Base.apf "$O/barcos-teste" \
  $W.kit $M/Documents/ChatGPT/HydroThunder/reworked/bench-skins/user_data_reworked \
  $W.png - $L/sdk $L/llvm-mingw/bin/clang++ $W
rm -rf "$W" "$W.png" "$W.kit"
