import sys;sys.path[:0]=['.','auditoria','deck']
from pairs import orig,hd,flat
from repaint import R
from PIL import Image,ImageDraw
from pathlib import Path
import os
out,save=sys.argv[1:3];L=[n for n in (sys.argv[3:] or [l.split()[0] for l in open('deck/list.txt') if l.strip()]) if os.path.exists(f'{out}/{R[n][4]}.dds')]
C=330;o=Image.new('RGB',(3*C*2,((len(L)+1)//2)*(C+12)));D=ImageDraw.Draw(o)
for i,n in enumerate(L):
    k,f=R[n][1],R[n][4];x=i%2*3*C;y=i//2*(C+12);a=flat(orig(n,k,f));m=min(a.size)*C*2//2048 if 0 else max(24,int(max(a.size)*.32));c=(a.width//5,a.height//5)
    for j,q in enumerate((a,flat(hd(k,f,'pack-v2')),flat(Image.open(f'{out}/{f}.dds')))):
        z=q.width/a.width;o.paste(q.crop(tuple(int(v*z) for v in(*c,c[0]+m,c[1]+m))).resize((C,C),Image.LANCZOS),(x+j*C,y+12))
    D.text((x,y),n,fill='yellow')
o.save(save)
