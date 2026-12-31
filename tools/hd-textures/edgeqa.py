"""Cutouts: brightness of the visible rim against the body next to it, original and rebuilt (a fringe shows as a change)."""
import csv
from pathlib import Path
from multiprocessing import Pool
import numpy as np
from PIL import Image,ImageFilter
P={r[0]:r[1] for r in csv.reader(open('plan.csv',newline=''))}
def rim(im,s):
    a=im.getchannel('A').point(lambda v:255*(v>127)); L=np.asarray(im.convert('RGB').convert('L')).astype(float)
    k=lambda n:np.asarray(a.filter(ImageFilter.MinFilter(2*n+1)))>0
    A=np.asarray(a)>0; e1=k(1*s); e3=k(3*s); r=A&~e1; b=e1&~e3
    return (L[r].mean()-L[b].mean(),r.sum()/s) if r.sum()>200*s and b.sum()>200*s else None
def one(f):
    o=Image.open('all/'+f).convert('RGBA')
    if o.getchannel('A').getextrema()[0]>60: return
    n=Image.open('pack/'+f).convert('RGBA'); s=max(1,n.width//o.width); a,b=rim(o,1),rim(n,s)
    if a and b: return f,P[f],round(a[0],1),round(b[0],1),round(b[0]-a[0],1),s
if __name__=='__main__':
    with Pool(6) as p: R=[r for r in p.map(one,sorted(x.name for x in Path('pack').glob('*.dds')),8) if r]
    d=[r[4] for r in R]; print(len(R),'cutouts; rim change median',np.median(d),'range',min(d),max(d))
    R.sort(key=lambda r:r[4]); [print(r) for r in R[:8]+R[-8:]]
