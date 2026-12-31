"""v10.py out.png W name[:x0,y0,x1,y1]...: rows of original (bicubic) | pack-v2 | out10 (or out9/7) crops, each W wide. Boxes in the game's pixels. Env DIRS=out10,out9 ; COL=vert stacks vertically"""
import sys,os;sys.path[:0]=['.','auditoria','deck']
from redraw import *
from pairs import flat
def pics(n,dirs):
    r=R[n];L=[orig(n,r[1],r[4]).convert('RGBA'),hd(r[1],r[4],'pack-v2').convert('RGBA')]
    for d in dirs:
        p=f'deck/{d}/{r[4]}.dds'
        if os.path.exists(p):
            q=Image.open(p).convert('RGBA')
            if r[1]=='argb':b,g,rr,a=q.split();q=Image.merge('RGBA',(rr,g,b,a))
            L.append(q);break
    return L
def row(spec,W,dirs,vert):
    n,_,b=spec.partition(':');L=pics(n,dirs);w,h=L[0].size;b=tuple(map(float,b.split(','))) if b else (0,0,w,h);H=max(1,int(W*(b[3]-b[1])/(b[2]-b[0])))
    o=Image.new('RGB',(W,(H+2)*len(L)+12) if vert else ((W+4)*len(L),H+14))
    for i,q in enumerate(L):
        z=q.width/w;c=flat(q).crop(tuple(round(v*z) for v in b)).resize((W,H),Image.BICUBIC if i==0 or q.width<W else Image.LANCZOS)
        o.paste(c,(0,12+i*(H+2)) if vert else (i*(W+4),12))
    ImageDraw.Draw(o).text((0,0),spec,fill='yellow');return o
if __name__=='__main__':
    out,W=sys.argv[1],int(sys.argv[2]);dirs=os.environ.get('DIRS','out10,out9,out7').split(',')
    X=[row(s,W,dirs,os.environ.get('COL')=='vert') for s in sys.argv[3:]]
    s=Image.new('RGB',(max(o.width for o in X),sum(o.height for o in X)));y=0
    for o in X:s.paste(o,(0,y));y+=o.height
    s.save(out);print(s.size)
