P=C:/Users/Monscriser/Documents/ChatGPT/HydroThunder/hd-20261212; T=runs/tracks/area51/logs-moved
until [ -d $T ]; do sleep 5; done; sleep 8
m() { powershell.exe -NoProfile -ExecutionPolicy Bypass -File menu.ps1 -Data runs/dlc/data "$@"; }
A=runs/dlc/data/user_data/0000000000000000/5841096A/00000002/Pack01/Pack01.apf
mv $A runs/dlc/Pack01.apf; echo "--- sem o arquivo"; m -Out runs/dlc/stub -Plan "w9000"; grep -h "ht-content" runs/dlc/data/logs/*.log | cut -c50-220; mv runs/dlc/data/logs runs/dlc/logs-stub; mv runs/dlc/Pack01.apf $A
echo "--- completa"; m -Out runs/dlc/menu -Plan "w7000,A,A,S,w3000,A,w1500,A,w1500,A,w1500,P,R,w500,R,w500,R,w500,R,w500,R,w500,R,w700,P,R,w700,P,R,w700,P,R,w700,P,R,w700,P"; grep -h "ht-content" runs/dlc/data/logs/*.log | cut -c50-220; mv runs/dlc/data/logs runs/dlc/logs-menu
for t in "dlc1|R,R,R,R,R,R,R," "dlc2|R,R,R,R,R,R,R,R," "dlc3|R,R,R,R,R,R,R,R,R,"; do n=${t%%|*}; k=${t#*|}
 m -Out runs/dlc/$n -Cvars ";native_x_renderer_hd_textures=$P/pack-full" -Plan "w7000,A,A,S,w3000,A,w1500,A,w1500,A,w1500,${k}w500,P,A,w1500,A,w9000,A,w700,A,w700,A,w700,A,w5000,P,G255/0,w5000,P,w6000,P,w6000,P,K,G255/3000,w7000,P,G255/-3000,w6000,P,K,G255/0,w9000,P,w8000,P"
 mv runs/dlc/data/logs runs/dlc/$n/logs; cat runs/dlc/$n/logs/*.log > "$TEMP/y.log"; echo "$n replaced $(grep -c 'replaced by' "$TEMP/y.log") dxn $(grep -c '_dxn replaced' "$TEMP/y.log") left out $(grep -c 'left out' "$TEMP/y.log") $(grep -oE 'guest textures [0-9]+ MB' "$TEMP/y.log"|sort -t' ' -k3 -n|tail -1) $(grep -oE '[0-9]+ failed' "$TEMP/y.log"|sort -u|tr '\n' ' ')"
done
