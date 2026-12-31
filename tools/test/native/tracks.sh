i=0
for t in "hydro|L," "monstros|R," "tsunami|R,R," "babilonia|R,R,R," "paris|R,R,R,R," "seul|R,R,R,R,R," "area51|R,R,R,R,R,R,"; do n=${t%%|*}; k=${t#*|}
 powershell.exe -NoProfile -ExecutionPolicy Bypass -File menu.ps1 -Out runs/tracks/$n -Cvars ";native_x_renderer_hd_textures=C:/Users/Monscriser/Documents/ChatGPT/HydroThunder/hd-20261212/pack-full" -Plan "w7000,A,A,S,w3000,A,w1500,A,w1500,A,w1500,${k}w500,A,w1500,A,w9000,A,w700,A,w700,A,w700,A,w5000,P,G255/0,w5000,P,w6000,P,w6000,P,K,G255/3000,w7000,P,G255/-3000,w6000,P,K,G255/0,w9000,P,w8000,P"
 mkdir -p runs/tracks/$n/logs; cp runs/tracks/data/logs/* runs/tracks/$n/logs/; mv runs/tracks/data/logs runs/tracks/$n/logs-moved
 cat runs/tracks/$n/logs/*.log > "$TEMP/x.log"; echo "$n replaced $(grep -c 'replaced by' "$TEMP/x.log") dxn $(grep -c '_dxn replaced' "$TEMP/x.log") left out $(grep -c 'left out' "$TEMP/x.log") unread $(grep -c 'could not be read' "$TEMP/x.log") scales $(grep -c 'two scales' "$TEMP/x.log") $(grep -oE 'guest textures [0-9]+ MB' "$TEMP/x.log"|sort -t' ' -k3 -n|tail -1) $(grep -oE 'device memory [0-9]+ MB' "$TEMP/x.log"|tail -1) $(grep -oE '[0-9]+ failed' "$TEMP/x.log"|sort -u|tr '\n' ' ')"
done
