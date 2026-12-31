"""txt.py <pack> <out.png> <cell> name... : game's own | ours, whole picture each"""
import sys,csv; sys.path[:0]=['.','auditoria','deck']
from pairs import *
R={r[0]:r for r in csv.reader(open('auditoria/jogo.csv',newline=''))}
d,out,c=sys.argv[1],sys.argv[2],int(sys.argv[3]);N=sys.argv[4:]
def fit(im,c):
    s=c/max(im.size);return im.resize((max(1,int(im.width*s)),max(1,int(im.height*s))),Image.LANCZOS)
C=[]
for n in N:
    r=R[n]
    try:C.append((n,fit(flat(orig(n,r[1],r[4])),c),fit(flat(hd(r[1],r[4],d)),c)))
    except Exception as e:print(n,e)
cols=max(1,2000//(2*c+6));y=0;x=0;hh=0;P=[]
for t in C:
    if x==cols:x=0;y+=hh+14;hh=0
    P.append((x*(2*c+6),y,t));hh=max(hh,t[1].height,t[2].height);x+=1
s=Image.new('RGB',(cols*(2*c+6),y+hh+14),(30,30,30));D=ImageDraw.Draw(s)
for x,y,(n,a,b) in P:D.text((x,y),n,fill='yellow');s.paste(a,(x,y+12));s.paste(b,(x+c,y+12))
s.save(out);print(s.size)
