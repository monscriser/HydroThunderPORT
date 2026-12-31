import sys,csv; sys.path[:0]=['.','auditoria','deck']
from pairs import *
R={r[0]:r for r in csv.reader(open('auditoria/jogo.csv',newline=''))}
out,k,n=sys.argv[1],float(sys.argv[2]),sys.argv[3];b=list(map(int,sys.argv[4].split(','))) if len(sys.argv)>4 else None
o=flat(orig(n,R[n][1],R[n][4]));b=b or(0,0,*o.size);o=o.crop(b).resize((int((b[2]-b[0])*k),int((b[3]-b[1])*k)),Image.BICUBIC);D=ImageDraw.Draw(o)
for v in range(b[0]//20*20,b[2],20):x=(v-b[0])*k;D.line((x,0,x,o.height),fill=(0,160,255));D.text((x+1,0),str(v),fill=(255,0,255))
for v in range(b[1]//10*10,b[3],10):y=(v-b[1])*k;D.line((0,y,8 if v%20 else o.width,y),fill=(0,160,255));D.text((1,y),str(v),fill=(255,0,255))
o.save(out)
