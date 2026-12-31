"""repaint.py <out folder> [name ...]: the materials seen most, with detail of their own size instead of a softer copy.
1 the marks of the game's compression are taken out; 2 the picture is rebuilt by Upscayl (local); 3 detail is painted
along what is drawn there: veins and cracks of wood, straw, layers of stone, grains of sand; 4 the same detail goes into
the relief (normal map), so the light finds it; 5 the tones of the game are put back.   Run from the hd folder."""
import sys,csv,os,shutil
sys.path[:0]=['.','auditoria']
from pathlib import Path
from multiprocessing import Pool
import numpy as np,cv2
from PIL import Image
import hd,normals as N
from ampliar import write_dds
from pairs import orig
R={r[0]:r for r in csv.reader(open('auditoria/jogo.csv',newline=''))}
W=cv2.BORDER_WRAP;cv2.setNumThreads(2)
# name: (kind, strength of the paint, strength of the relief, scale of the detail, cleaning)
J={l.split()[0]:l.split()[1:] for l in open('deck/list.txt') if l.strip() and l[0]!='#'}
def blur(a,s):
    if s<=0:return a
    p=int(s*3)+1;b=cv2.copyMakeBorder(a,p,p,p,p,W);return cv2.GaussianBlur(b,(0,0),s)[p:-p,p:-p]
def unit(a):a=a-a.mean();return a/max(a.std(),1e-6)
def noise(shape,s,seed):return unit(blur(np.random.default_rng(seed).normal(size=shape).astype(np.float32),s))
def along(img,size,sigma):
    """The way of what is drawn, at every point: the main direction of the slopes around it."""
    g=blur(img,1);gx=(np.roll(g,-1,1)-np.roll(g,1,1));gy=(np.roll(g,-1,0)-np.roll(g,1,0))
    a,b,c=blur(gx*gx,sigma),blur(gx*gy,sigma),blur(gy*gy,sigma)
    big=[blur(x,sigma*4)*.15 for x in(gx*gx,gx*gy,gy*gy)];a,b,c=a+big[0],b+big[1],c+big[2]
    # doubled angle, so that opposite ways do not cancel when made larger
    c2,s2=a-c,2*b;n=np.hypot(c2,s2)+1e-6;c2,s2=(cv2.resize(x,size,interpolation=cv2.INTER_LINEAR) for x in(c2/n,s2/n))
    t=np.arctan2(s2,c2)/2+np.pi/2;return np.cos(t).astype(np.float32),np.sin(t).astype(np.float32)
def comb(n,v,steps,step=1.0):
    """The noise drawn out along the way: threads that follow the picture."""
    h,w=n.shape;Y,X=np.mgrid[0:h,0:w].astype(np.float32);acc=n.copy();k=1.0
    for sign in(1,-1):
        x,y=X.copy(),Y.copy();dx,dy=v[0]*sign,v[1]*sign;px,py=dx,dy
        for i in range(steps):
            x+=px*step;y+=py*step;mx,my=np.mod(x,w-1e-3).astype(np.float32),np.mod(y,h-1e-3).astype(np.float32)
            acc+=cv2.remap(n,mx,my,cv2.INTER_LINEAR,borderMode=W)
            nx=cv2.remap(v[0],mx,my,cv2.INTER_NEAREST,borderMode=W);ny=cv2.remap(v[1],mx,my,cv2.INTER_NEAREST,borderMode=W);f=np.where(nx*px+ny*py<0,-1,1).astype(np.float32);px,py=nx*f,ny*f
    return unit(acc)
def detail(kind,lum,wh,scale,seed):
    """Height of the new detail, about -3..3, and where it is a crack (0..1)."""
    w,h=wh;s=(h,w);z=max(w,h)/2048*scale
    if kind in('wood','straw','ring'):
        L=(16,26) if kind=='straw' else (26,52)
        if kind=='ring':
            Y,X=np.mgrid[0:h,0:w].astype(np.float32);dx,dy=X/w-.46,Y/h-.5;d=np.hypot(dx,dy)+1e-4;v=(-dy/d,dx/d)
        else:
            v=along(lum,(w,h),4 if kind=='wood' else 2.5);f=np.where(v[1]<0,-1,1);keep=.3 if kind=='wood' else .6
            vx,vy=blur(v[0]*f*keep,6*z),np.maximum(abs(v[1]),.0)+1.0;d=np.hypot(vx,vy);v=((vx/d).astype(np.float32),(vy/d).astype(np.float32))
        fine=comb(noise(s,.7*z,seed),v,int(L[0]*z)+4);mid=comb(noise(s,1.8*z,seed+1),v,int(L[1]*z)+4,1.5);wide=comb(noise(s,4*z,seed+2),v,int(L[1]*z)+4,2)
        a=unit(.75*fine+.8*mid+.45*wide)
        if kind=='straw':return a,np.zeros(s,np.float32)
        long=comb(noise(s,1.3*z,seed+3),v,int(80*z)+4,1.5);where=np.clip(noise(s,40*z,seed+4)+.2,0,1);crack=np.clip((-long-1.55)/.7,0,1)*where
        return a,crack
    fbm=unit(sum(noise(s,2**k*z,seed+k)*1.45**k for k in range(5)))
    if kind=='stone':
        n=[noise(s,(5+9*k)*z,seed+10+k) for k in range(3)];ridge=1-np.clip(np.min([abs(x)*(8+5*k) for k,x in enumerate(n)],0),0,1);where=np.clip(noise(s,30*z,seed+20),0,1)
        pits=np.clip(noise(s,1.6*z,seed+21)-1.7,0,1);return unit(fbm-.9*pits),np.zeros(s,np.float32)
    if kind=='sand':
        g=noise(s,.9*z,seed);g2=noise(s,1.9*z,seed+1);stones=np.clip(noise(s,3*z,seed+2)-2.1,0,.8);return unit(.9*g+.7*g2+.25*fbm+2.5*stones),np.zeros(s,np.float32)
    if kind=='worn':  # painted metal: fine scratches one way or another, specks
        v=(np.full(s,.96,np.float32),np.full(s,.28,np.float32));a=comb(noise(s,.8*z,seed),v,30);v=(np.full(s,.35,np.float32),np.full(s,-.94,np.float32));b=comb(noise(s,.8*z,seed+1),v,22);return unit(.4*np.clip(a-1.3,0,3)+.4*np.clip(b-1.4,0,3)+.35*fbm+.25*noise(s,.7*z,seed+3)),np.zeros(s,np.float32)
    return unit(.7*noise(s,.8*z,seed)+.5*fbm),np.zeros(s,np.float32)  # leaf
def clean(im,k):
    a=np.asarray(im.convert('RGB'));p=16;a=cv2.copyMakeBorder(a,p,p,p,p,W)
    if k>0:a=cv2.fastNlMeansDenoisingColored(a,None,k,k*1.5,5,15);a=cv2.bilateralFilter(a,5,10+k*2,1.6)
    return Image.fromarray(a[p:-p,p:-p])
def job(a):return a[0],clean(a[1],a[2])
def lift(todo,tmp,model='high-fidelity-4x'):
    if (tmp/'in').exists():shutil.rmtree(tmp/'in')
    (tmp/'in').mkdir(parents=True)
    for f,im in todo:hd.wrap(im).save(tmp/'in'/(f+'.png'))
    hd.run(tmp/'in',tmp/'out',model)
def tones(small,big,sigma=2.2):
    """The game's own light and colour over areas; the detail in them stays new."""
    s=np.asarray(small,np.float32);b=np.stack([cv2.resize(big[...,c],small.size,interpolation=cv2.INTER_AREA) for c in range(3)],2)
    d=np.stack([blur(s[...,c]-b[...,c],sigma) for c in range(3)],2);return big+cv2.resize(d,(big.shape[1],big.shape[0]),interpolation=cv2.INTER_CUBIC)
def one(a):
    n,out=a;kind,paint,relief,scale,k=J[n][0],*map(float,J[n][1:5]);r=R[n];f=r[4];src=orig(n,r[1],f);w,h=src.size;t=2048;wh=(w*t//max(w,h),h*t//max(w,h));seed=int(f[:6],16)
    rgb=src.convert('RGB');big=hd.crop(Path('deck/tmp/out')/(f+'.png'))
    if big.size!=wh:big=big.resize(wh,Image.LANCZOS)
    big=np.asarray(big,np.float32);lum=cv2.cvtColor(np.asarray(rgb),cv2.COLOR_RGB2GRAY).astype(np.float32)
    H,crack=detail(kind,lum,wh,scale,seed) if scale<2 else [cv2.resize(x,wh,interpolation=cv2.INTER_CUBIC) for x in detail(kind,lum,(wh[0]//(4 if scale>=5 else 2),wh[1]//(4 if scale>=5 else 2)),scale,seed)]
    if scale>=2:H=.88*H+.3*noise((wh[1],wh[0]),.8,seed+77)   # big enough to be seen from where the game looks, and still fine up close
    H=np.clip(H,-3,3)
    y=big.mean(2);mid=(y-blur(y,6))*.55+((y-blur(y,24)).clip(-45,45)*.4 if scale>=2 else 0);big=big+mid[...,None]                       # what is drawn, crisper
    room=np.clip(y/70,.35,1)                                                          # the darkest stays quiet
    big=big*(1+(paint*H*room)[...,None])*(1-(np.clip(crack*paint*4.5,0,.7))[...,None])
    big=np.clip(tones(rgb,big,2.2 if scale<2 else max(rgb.size)/512*14),0,255);A=src.getchannel('A')
    old=Image.open('pack-v2/'+f+'.dds').convert('RGBA').getchannel('A')
    im=Image.fromarray((big+.5).clip(0,255).astype('u1')).convert('RGBA');im.putalpha(old.resize(wh,Image.LANCZOS) if A.getextrema()[0]<255 else Image.new('L',wh,255));write_dds(im,Path(out)/(f+'.dds'))
    nn=next((x for x in((n[:-2]+'_n') if n.endswith('_d') else n+'_n',) if x in R),None)
    if nn and relief>0 and any(os.path.exists(q+'/'+R[nn][4]+'.dds') for q in('nrm','auditoria/orig')) and R[nn][1]=='dxn':
        g=R[nn][4];v=N.vec(N.decode(Path('pack-v2')/(g+'.dds')));base=np.asarray(N.vec(N.decode(Path('nrm' if os.path.exists('nrm/'+g+'.dds') else 'auditoria/orig')/(g+'.dds'))))
        if k>=6:  # the false weave is in the relief too
            v=np.dstack([blur(base[...,c].astype(np.float32),1.0) for c in range(3)])
        v=np.dstack([cv2.resize(v[...,c].astype(np.float32),wh,interpolation=cv2.INTER_CUBIC) for c in range(3)])
        q=(H-crack*3)*relief;dx=(np.roll(q,-1,1)-np.roll(q,1,1))/2;dy=(np.roll(q,-1,0)-np.roll(q,1,0))/2
        b=base;s=np.sign((np.gradient(b[...,0],axis=0)*np.gradient(b[...,1],axis=1)).sum()) or 1
        z=np.maximum(v[...,2],.2);x,y2=v[...,0]/z-dx,v[...,1]/z-s*dy;m=1/np.sqrt(x*x+y2*y2+1);N.write((np.dstack([x*m,y2*m])+1)*127.5,Path(out)/(g+'.dds'))
        return n,wh,'relief',int(s)
    return n,wh
def main(out,names):
    Path(out).mkdir(parents=True,exist_ok=True);names=names or list(J);td=[]
    for n in names:
        im=orig(n,R[n][1],R[n][4])
        if not (Path('deck/tmp/out')/(R[n][4]+'.png')).exists() or '-u' in sys.argv:td.append((R[n][4],im,float(J[n][4])))
    if td:
        with Pool(8) as p:td=p.map(job,td,4)
        lift(td,Path('deck/tmp'))
    with Pool(8) as p:
        for r in p.imap_unordered(one,[(n,out) for n in names]):print(*r,flush=True)
if __name__=='__main__':main(sys.argv[1],[x for x in sys.argv[2:] if x[0]!='-'])
