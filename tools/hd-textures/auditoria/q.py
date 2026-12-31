import sys,csv,os; sys.path.insert(0,'.')
import numpy as np; from PIL import Image,ImageFilter; from pathlib import Path; from multiprocessing import Pool
def arr(im): return np.asarray(im,np.float32)
def up(a,wh): return np.dstack([arr(Image.fromarray(a[...,c]).resize(wh,Image.BICUBIC)) for c in range(a.shape[2])])
def down(a,wh): return np.dstack([arr(Image.fromarray(a[...,c].astype('f4')).resize(wh,Image.BOX)) for c in range(a.shape[2])])
def grad(a): return (abs(np.diff(a,axis=0)).mean()+abs(np.diff(a,axis=1)).mean())
def blur(a): return np.dstack([arr(Image.fromarray(a[...,c].astype('u1')).filter(ImageFilter.GaussianBlur(1.5))) for c in range(a.shape[2])])
def one(r):
    n,k,w,h,f=r
    try:
        if k=='dxn':
            from normals import decode
            o=decode(Path('nrm')/(f+'.dds')); N=Image.open('pack-full/'+f+'.dds'); N=arr(N.convert('RGB'))[...,:2]
        elif k=='argb':
            o=arr(Image.open('argb/'+n.replace('/','__')+'.png').convert('RGBA')); N=arr(Image.open('pack-full/'+f+'.dds').convert('RGBA'))[...,[2,1,0,3]]
            if o.shape[1]!=w: return None
        else: o=arr(Image.open('all/'+f+'.dds').convert('RGBA')); N=arr(Image.open('pack-full/'+f+'.dds').convert('RGBA'))
        H,W=N.shape[:2]; op=o.shape[2]==4 and o[...,3].min()<250
        if o.shape[2]==4:   # what is seen: colour where it is visible, and the cutout
            a,b=o[...,3:]/255,N[...,3:]/255; O=np.dstack([o[...,:3]*a,o[...,3:]]); M=np.dstack([N[...,:3]*b,N[...,3:]])
        else: O,M=o,N
        U=up(O,(W,H)); B=down(M,(o.shape[1],o.shape[0])); d=abs(blur(B.clip(0,255))-blur(O.clip(0,255))).max(2)
        return n,k,f,w,h,W,H,round(W/w,2),round(float(grad(M)/max(grad(U),.05)),3),round(float(abs(B-O).mean()),2),round(float(np.percentile(d,99.5)),1),round(float(d.max()),1),round(float(abs(B.mean((0,1))-O.mean((0,1))).max()),2),round(float(O.std()),1),int(op)
    except Exception as e: return n,k,f,w,h,0,0,0,-1,0,0,0,0,0,repr(e)[:60]
if __name__=='__main__':
    R={}
    for r in csv.reader(open('auditoria/jogo.csv',newline='')):
        if r[5]=='1' and r[1]!='cube': R.setdefault(r[4],(r[0],r[1],int(r[2]),int(r[3]),r[4]))
    with Pool(10) as p: X=[x for x in p.imap_unordered(one,list(R.values()),4) if x]
    csv.writer(open('auditoria/q.csv','w',newline='')).writerows(sorted(X))
    import collections; print(len(X),'errors',[x for x in X if x[8]==-1][:5]); print(collections.Counter((x[1],x[7]) for x in X))
    g=sorted(X,key=lambda x:x[8]); print('gain pct',[round(float(v),2) for v in np.percentile([x[8] for x in X],[1,5,25,50,75,95,99])])
    print('LOWEST GAIN'); [print(x[:1]+x[1:2]+x[3:]) for x in g[:60]]
    print('LOCAL DRIFT'); [print(x[:1]+x[1:2]+x[3:]) for x in sorted(X,key=lambda x:-x[10])[:45]]
    print('COLOR'); [print(x[:1]+x[1:2]+x[3:]) for x in sorted(X,key=lambda x:-x[12])[:12]]
    print('x<2',[(x[0],x[3],x[4],x[5]) for x in X if x[7]<2][:60])
