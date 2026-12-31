import sys,csv; sys.path[:0]=['.','auditoria','deck']
from pairs import *
R={r[0]:r for r in csv.reader(open('auditoria/jogo.csv',newline=''))}
out=sys.argv[1];C=[]
for a in sys.argv[2:]:
    d,n,x,y=a.split('@');r=R[n];im=flat(hd(r[1],r[4],d));x,y=int(float(x)*im.width),int(float(y)*im.height);C.append(im.crop((x,y,x+480,y+300)))
s=Image.new('RGB',(1930,((len(C)+3)//4)*304),(30,30,30))
for i,c in enumerate(C):s.paste(c,(i%4*483,i//4*304))
s.save(out)
