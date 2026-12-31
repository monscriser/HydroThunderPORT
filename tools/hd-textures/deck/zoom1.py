import sys,csv; sys.path[:0]=['.','auditoria','deck']
from pairs import *
R={r[0]:r for r in csv.reader(open('auditoria/jogo.csv',newline=''))}
# name x y w h (fractions)
d=sys.argv[1];out=sys.argv[2];T=[]
for a in sys.argv[3:]:
    n,b=a.split('@');x,y,w,h=map(float,b.split(','));r=R[n]
    im=flat(hd(r[1],r[4],d));o=flat(orig(n,r[1],r[4]))
    def cut(im):return im.crop((int(x*im.width),int(y*im.height),int((x+w)*im.width),int((y+h)*im.height)))
    c=cut(im);k=480/c.width;S=(480,int(c.height*k));T.append((n+' %dx%d'%im.size,cut(o).resize(S,Image.NEAREST),c.resize(S,Image.LANCZOS)))
P=[];x=y=hh=0
for t in T:
    if x>=1900:x=0;y+=hh+14;hh=0
    P.append((x,y,t));hh=max(hh,t[1].height);x+=970
s=Image.new('RGB',(1940,y+hh+14),(30,30,30));D=ImageDraw.Draw(s)
for x,y,(n,a,b) in P:D.text((x,y),n,fill='yellow');s.paste(a,(x,y+12));s.paste(b,(x+482,y+12))
s.save(out);print(s.size)
