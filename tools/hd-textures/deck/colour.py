import sys,re,csv,colorsys;sys.path[:0]=['.','auditoria']
from pathlib import Path
from PIL import Image
from ampliar import write_dds
J={r[4]:r for r in csv.reader(open('auditoria/jogo.csv',newline=''))}
log=open('../reworked/runs/hdE/game.log',errors='replace').read()
F=[m for m in dict.fromkeys(re.findall(r'\[nxr-hd\] (\S+) replaced',log)) if re.search('_bc[13]$',m)]
o=Path('deck/colours');o.mkdir(exist_ok=True)
for i,f in enumerate(F):
    w,h=map(int,f.split('_')[1].split('x'));c=tuple(int(255*x) for x in colorsys.hsv_to_rgb(i*.381966%1,1 if i%2 else .6,1))
    a=Image.open('pack-v2/'+f+'.dds').convert('RGBA').resize((max(w,4),max(h,4))).getchannel('A');im=Image.new('RGBA',a.size,c+(255,));im.putalpha(a);write_dds(im,o/(f+'.dds'));print(i,J.get(f,['?'])[0],f[:8],c)
