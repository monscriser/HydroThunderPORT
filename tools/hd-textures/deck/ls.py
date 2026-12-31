import sys;sys.path[:0]=['.','auditoria','deck']
from redraw import *
from pairs import flat
out,save_,C=sys.argv[1],sys.argv[2],int(sys.argv[3]);L=sys.argv[4:];rows=[]
for n in L:
    r=R[n];a=flat(orig(n,r[1],r[4]));W=[a,flat(hd(r[1],r[4],'pack-v2')),flat(Image.open(f'{out}/{r[4]}.dds'))]
    if r[1]=='argb':W[2]=Image.merge('RGB',W[2].split()[::-1])
    h=int(C*a.height/a.width);o=Image.new('RGB',(C*3,h+12))
    for j,q in enumerate(W):o.paste(q.resize((C,h),Image.LANCZOS),(j*C,12))
    ImageDraw.Draw(o).text((0,0),n,fill='yellow');rows.append(o)
s=Image.new('RGB',(C*3,sum(o.height for o in rows)));y=0
for o in rows:s.paste(o,(0,y));y+=o.height
s.save(save_)
