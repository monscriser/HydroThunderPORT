# pisca.py <filme.raw> <folha.jpg> [limiar]: o que dura 1 a 3 quadros
import sys,numpy as np
from PIL import Image
f=np.memmap(sys.argv[1],np.uint8,'r'); n=len(f)//(480*270*4); f=f[:n*480*270*4].reshape(n,270,480,4)
L=int(sys.argv[3]) if len(sys.argv)>3 else 28
s=np.empty((n,81,240),np.int16)
for i in range(n): s[i]=np.array(f[i,:162:2,::2,1],np.int16)
res=[]
for d in (1,2,3):
  for i in range(d,n-d):
    a,b,c=s[i-d],s[i],s[i+d]
    if abs(int(a.mean())-int(c.mean()))>6: continue
    m=(np.abs(b-a)>L)&(np.abs(b-c)>L)&(np.abs(a-c)<12)
    res.append((int(m.sum()),d,i))
res.sort(reverse=True); print(n,'quadros'); top=[]
for r in res:
  if all(abs(r[2]-u[2])>6 for u in top): top.append(r)
  if len(top)==6: break
print(top)
im=Image.new('RGB',(1920,360*len(top)))
for r,(q,d,i) in enumerate(top):
  for k,j in enumerate((i-d,i,i+d)): im.paste(Image.fromarray(np.array(f[j,:,:,:3])).resize((640,360)),(k*640,r*360))
im.save(sys.argv[2],quality=85)
