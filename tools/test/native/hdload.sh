# $1: label, $2: extra cvars. A menu-to-race run; what the HD replacements took.
H=C:/Users/Monscriser/Documents/ChatGPT/HydroThunder/hd-20261212
cp bin-app/rexgpu-native.dll runs/dlc/data/
powershell.exe -NoProfile -ExecutionPolicy Bypass -File menu.ps1 -Data runs/dlc/data -Out runs/argb/$1 -Cvars ";native_x_renderer_hd_textures=$H/pack-full$2" -Plan "w7000,A,A,S,w3000,A,w1500,A,w1500,A,w1500,A,w1500,A,w9000,A,w700,A,w700,A,w700,A,w5000,G255/0,w5000,P"
mv runs/dlc/data/logs runs/argb/$1/logs; echo "== $1"; cat runs/argb/$1/logs/*.log | grep -E "replacements, " | cut -c13-24,60-220; cat runs/argb/$1/logs/*.log | grep -oE '[0-9]+ failed|left out' | sort | uniq -c
