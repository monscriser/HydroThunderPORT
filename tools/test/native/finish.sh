# A whole race without a person, up to the results screen: gas, short turns, and the recover button every 7 s (Hydroelectric, about
# 6 minutes). $1: output folder, $2: extra cvars (start with ;). Run in the bench folder that has menu.ps1.
L=""; for i in $(seq 1 11); do for s in 0 -6000 6000 0; do L="$L,G255/$s,w2200,G255/0,w4200,K"; done; L="$L,G255/0,w2500,P"; done
powershell.exe -NoProfile -ExecutionPolicy Bypass -File menu.ps1 -Data runs/dlc/data -Out "$1" -Cvars "$2" -Plan "w7000,A,A,S,w3000,A,w1500,A,w1500,A,w1500,L,w500,A,w1500,A,w9000,A,w700,A,w700,A,w700,A,w5000$L"
