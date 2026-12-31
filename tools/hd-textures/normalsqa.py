import csv,numpy as np
from pathlib import Path
from multiprocessing import Pool
from PIL import Image
from normals import decode,vec,size,blur
def q(r):
    n,f=r; a=vec(decode(Path('nrm')/f)); b=vec(decode(Path('nrm-pack')/f)); h,w=a.shape[:2]; c=size(b,(w,h),Image.BOX); c/=np.linalg.norm(c,axis=2,keepdims=True).clip(1e-6)
    ang=np.degrees(np.arccos((a*c).sum(2).clip(-1,1))); rough=lambda v:float(np.degrees(np.sqrt(((v-v.mean((0,1)))[...,:2]**2).mean())))
    seam=lambda v:max(abs(v[:,0]-v[:,-1]).mean()/1,abs(v[0]-v[-1]).mean()/1)
    return n,f,float(np.median(ang)),float(np.percentile(ang,99)),rough(b)/max(rough(a),.3),seam(a),seam(b)
if __name__=='__main__':
    with Pool(10) as p: o=p.map(q,{r[1]:r for r in csv.reader(open('nrm.csv'))}.values())
    A=np.array([x[2:] for x in o]); print('angle median',np.median(A[:,0]),'worst',A[:,0].max(),'| p99 median',np.median(A[:,1]),'| strength',np.percentile(A[:,2],[1,50,99]))
    print('new seams',[(x[0],float(round(x[5],3)),float(round(x[6],3))) for x in o if x[6]>.05 and x[6]>x[5]*1.3])
    for x in sorted(o,key=lambda x:-x[2])[:8]: print('angle',x[0],x[1],*[round(v,2) for v in x[2:]])
    for x in sorted(o,key=lambda x:-abs(np.log(max(x[4],1e-3))))[:6]: print('strength',x[0],x[1],*[round(v,2) for v in x[2:]])
