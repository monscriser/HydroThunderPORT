"""pack/ against the game's originals: tile seams, color and cutout drift. Writes qa.csv; prints what stands out."""
import csv,sys
from pathlib import Path
from multiprocessing import Pool
import numpy as np
from PIL import Image
names={r[0]:r[1] for r in csv.reader(open('plan.csv',newline=''))}
def seam(a):
    # the step across the wrap against the steps next to it, per axis
    o=[]
    for ax in (0,1):
        b=np.moveaxis(a,ax,0); d=lambda i,j: np.abs(b[i]-b[j]).mean()
        o.append((d(0,-1),(d(0,1)+d(1,2)+d(-1,-2)+d(-2,-3))/4))
    return o
def one(f):
    o=Image.open('all/'+f).convert('RGBA'); n=Image.open('pack/'+f).convert('RGBA')
    A=np.asarray(o).astype(float); N=np.asarray(n).astype(float); s=n.width//o.width or 1
    back=np.asarray(n.resize(o.size,Image.BOX)).astype(float)
    vis=A[...,3]>8
    rgb=np.abs(back[...,:3]-A[...,:3])[vis]; dr=rgb.mean() if rgb.size else 0; bias=np.abs((back[...,:3]-A[...,:3])[vis].mean(0)).max() if rgb.size else 0
    cov=abs((N[...,3]>127).mean()-(A[...,3]>127).mean())
    out=[]
    for (w0,i0),(w1,i1) in zip(seam(A[...,:3]),seam(N[...,:3])):
        tiles=w0<2.2*i0+2   # the original repeats without a visible step on this axis
        out.append((tiles,w1,i1,w0)); 
    bad=max([w1-max(3*i1+3,w0*1.25+2) for t,w1,i1,w0 in out if t] or [-99])
    return f,names.get(f,''),n.width,n.height,round(dr,2),round(bias,2),round(cov,4),round(bad,2),len(n.info.get('dds_header','') or '')
if __name__=='__main__':
    fs=sorted(p.name for p in Path('pack').glob('*.dds'))
    with Pool(6) as p: R=p.map(one,fs,8)
    csv.writer(open('qa.csv','w',newline='')).writerows(R)
    print(len(R),'textures; drift median',np.median([r[4] for r in R]),'max',max(r[4] for r in R))
    for t,k,c in (('seam',7,0),('bias',5,3),('cutout',6,.02),('drift',4,9)):
        B=sorted((r for r in R if r[k]>c),key=lambda r:-r[k]); print(t,len(B)); [print('   ',r) for r in B[:14]]
