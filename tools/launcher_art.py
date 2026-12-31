# Fundo e logo do launcher a partir da imagem-alvo do Ian (tira os textos). Uso: launcher_art.py <repo> <saida>
# ui/launcher/background.png = fundo sem textos em 1920x1080; logo.png = logo do launcher.
import sys
import numpy as np
from PIL import Image, ImageFilter
from scipy.sparse import coo_matrix
from scipy.sparse.linalg import splu
from scipy.ndimage import gaussian_filter
r,o=sys.argv[1:3]
a=np.asarray(Image.open(r+'/docs/planejamento-2.0/referencias/launcher-alvo-ian-20261212.webp').convert('RGB')).astype(float)/255
H,W,_=a.shape
def membrane(img,x0,y0,x1,y1,src=None):
    """src + interpolacao suave da diferenca na borda (clonagem de Poisson)."""
    x0,y0,x1,y1=max(x0,0),max(y0,0),min(x1,W),min(y1,H)
    d=img if src is None else img-src
    d=gaussian_filter(d,(2,2,0)) if src is None else d
    h,w=y1-y0,x1-x0; idx=np.arange(h*w).reshape(h,w)
    I,J,V=[],[],[]; diag=np.zeros((h,w)); b=np.zeros((h,w,3))
    for dy,dx in((0,1),(0,-1),(1,0),(-1,0)):
        yy,xx=np.mgrid[0:h,0:w]; ny,nx=yy+dy,xx+dx
        img_in=(ny+y0>=0)&(ny+y0<H)&(nx+x0>=0)&(nx+x0<W)
        ins=(ny>=0)&(ny<h)&(nx>=0)&(nx<w); diag+=img_in
        I.append(idx[ins]);J.append(idx[ny[ins],nx[ins]]);V.append(-np.ones(ins.sum()))
        bd=img_in&~ins; b[bd]+=d[ny[bd]+y0,nx[bd]+x0]
    I.append(idx.ravel());J.append(idx.ravel());V.append(diag.ravel())
    lu=splu(coo_matrix((np.concatenate(V),(np.concatenate(I),np.concatenate(J)))).tocsc())
    s=np.stack([lu.solve(b[...,c].ravel()).reshape(h,w) for c in range(3)],-1)
    if src is not None:s+=src[y0:y1,x0:x1]
    out=img.copy();out[y0:y1,x0:x1]=s;return out
c=a.copy()
c=membrane(c,0,792,W,H)                       # menu de baixo
def agua(img,x0,y0,x1,y1,src,fl,fr,ft,fb):
    """luz suave da vizinhanca x relevo das ondas de outro trecho, com bordas esfumadas."""
    ok=np.ones((H,W));ok[y0+ft:y1-fb,x0+fl:x1-fr]=0
    S=(14,14);w=gaussian_filter(ok,S)+1e-6
    lisa=np.stack([gaussian_filter(img[...,i]*ok,S)/w for i in range(3)],-1)
    base=membrane(lisa,x0+fl,y0+ft,x1-fr,y1-fb)
    rel=(src+.01)/(gaussian_filter(src,(14,14,0))+.01)
    m=np.zeros((H,W));yy,xx=np.mgrid[0:H,0:W]
    def r(d,f): return np.clip(d/f,0,1) if f else np.ones_like(d,float)
    m=r(xx-x0,fl)*r(x1-xx,fr)*r(yy-y0,ft)*r(y1-yy,fb)*(xx>=x0)*(xx<x1)*(yy>=y0)*(yy<y1)
    m=(m*m*(3-2*m))[...,None]
    return img*(1-m)+base*np.clip(rel,.3,3)*m
c=agua(c,1150,596,W,800,np.roll(c,480,1),50,0,55,30)     # JOGAR
xs=np.clip(1290-np.arange(W),0,W-1)
c=agua(c,0,486,640,830,c[:,xs],0,70,50,30)               # bloco "pronto para jogar"
c=membrane(c,1012,14,1655,84)                 # barra do alto
c=membrane(c,24,0,526,122)                    # logo e V2.0
c=membrane(c,22,130,272,188)                  # Novidades
c=np.clip(c,0,1)
# tira os blocos da compressao so onde e escuro e liso
lum=c.mean(-1); det=gaussian_filter(np.abs(lum-gaussian_filter(lum,3)),6)
k=np.clip((.012-det)/.006,0,1)*np.clip((.30-lum)/.1,0,1); k[200:700]=0; k=gaussian_filter(k,4)[...,None]
c=c*(1-k)+gaussian_filter(c,(5,5,0))*k
def up(x,size): return np.stack([np.asarray(Image.fromarray(x[...,i].astype('f4')).resize(size,Image.LANCZOS)) for i in range(x.shape[-1])],-1)
h2=round(W*9/16); y0=(H-h2)//2
big=up(c[y0:y0+h2] if h2<=H else c,(2560,1440))
big+=.45*(big-gaussian_filter(big,(1.2,1.2,0)))
big+=np.random.default_rng(1).uniform(-.5,.5,big.shape)/255
Image.fromarray((np.clip(big,0,1)*255+.5).astype('uint8')).save(o+'/fundo-2560.png')
# logo com transparencia
x0,y0,x1,y1=44,10,376,120
C=a[y0:y1,x0:x1];B=c[y0:y1,x0:x1]
C=up(C,((x1-x0)*3,(y1-y0)*3));B=up(B,((x1-x0)*3,(y1-y0)*3))
m=(C-B).max(-1);t=np.clip((m-.035)/.22,0,1);al=t
F=np.clip((C-(1-al[...,None])*B)/np.maximum(al,.02)[...,None],0,1)
Image.fromarray((np.dstack([F,al]).clip(0,1)*255+.5).astype('uint8'),'RGBA').save(o+'/logo.png')
g=np.clip(c,0,1)**.45
Image.fromarray((g*255).astype('uint8')).save(o+'/claro.png')
