"""32-bit textures (interface, loading screens, two skies) -> pack32/. The renderer keeps them as B, G, R, A."""
import csv,sys,re,shutil,os
from hd import *
KEEP=re.compile(r'Sell_|Menuback_Main|UI/Loading|Skybox')   # trial screens, an old mock-up, the blurred backdrops (false detail) and two skies (no gain)
R=[r for r in csv.reader(open('all32.csv',newline='')) if not KEEP.search(r[0])]
T=Path('tmp32'); MODEL='upscayl-standard-4x'
def src(r):
    import struct; from raw32 import tiled32
    d=Path('raw/AkTextureAsset',r[0]).read_bytes(); w,h,l=(int(x) for x in r[1:4]); b=np.frombuffer(d,'u1',(len(d)-20)//4*4,20).reshape(-1,4)
    a=b[:1024][tiled32(32,32)].reshape(32,32,4)[:h,16:16+w] if min(w,h)<=16 and l>1 else b[tiled32(w,h)].reshape(h,w,4)
    return Image.fromarray(a[:,:,[1,2,3,0]].copy())
def solid(im):
    """The visible colour carried under what is fully transparent: otherwise the upscaler draws a line along the rim."""
    a=np.asarray(im).astype(np.float32); v=a[...,3]>0
    if v.all() or not v.any(): return im.convert('RGB')
    c=np.where(v[...,None],a[...,:3],0); w=v.astype(np.float32); D=((0,1),(0,-1),(1,0),(-1,0),(1,1),(1,-1),(-1,1),(-1,-1))
    def sh(z,d):
        z=np.roll(z,d,(0,1)); 
        if d[0]: z[0 if d[0]>0 else -1]=0
        if d[1]: z[:,0 if d[1]>0 else -1]=0
        return z
    while (w==0).any():
        t=sum(sh(c,d) for d in D); k=sum(sh(w,d) for d in D); n=(w==0)&(k>0); c[n]=t[n]/k[n][:,None]; w[n]=1
    return Image.fromarray(c.round().astype('u1'))
def edge(im):  # interface pictures do not repeat: their own edge goes around, not the opposite side
    return Image.fromarray(np.pad(np.asarray(im),((B,B),(B,B),(0,0)),'edge'))
def make(r):
    im=src(r); s=r[4]; big=(im.width*4,im.height*4)
    f=wrap if 'Skybox' in r[0] else edge
    o=lock(solid(im),crop(T/'out'/f'{s}.png')); al=im.getchannel('A')
    A=lock(al.convert('RGB'),crop(T/'out'/f'{s}__a.png')).convert('L') if (T/'out'/f'{s}__a.png').exists() else Image.new('L',big,al.getextrema()[0])
    a=np.asarray(A).copy(); z=np.asarray(al.resize(big,Image.NEAREST)); near=np.asarray(al.filter(ImageFilter.MaxFilter(3)).resize(big,Image.NEAREST)); a[near==0]=0; q=np.asarray(o).copy(); q[near==0]=np.asarray(im.convert('RGB').resize(big,Image.NEAREST))[near==0]; o=Image.fromarray(q)
    o.putalpha(Image.fromarray(a)); cap=8192 if max(im.size)>=4096 else 4096 if max(im.size)>=2048 else 4096
    if max(o.size)>cap: k=max(o.size)//cap; o=Image.merge('RGBA',[c.resize((o.width//k,o.height//k),Image.LANCZOS) for c in o.split()])
    return o
def fin(r):
    o=make(r); p=Path('png32')/(r[0].replace('/','__')+'.png'); o.save(p)
    b,g,rr,a=o.split()[2],o.split()[1],o.split()[0],o.split()[3]; write_dds(Image.merge('RGBA',(b,g,rr,a)),Path('pack32')/(r[4]+'.dds')); return r[0],o.size
if __name__=='__main__':
    shutil.rmtree(T,ignore_errors=True); (T/'in').mkdir(parents=True); Path('png32').mkdir(exist_ok=True); Path('pack32').mkdir(exist_ok=True); seen=set(); Q=[]
    for r in R:
        if r[4] in seen: continue
        seen.add(r[4]); Q.append(r); im=src(r); f=wrap if 'Skybox' in r[0] else edge; f(solid(im)).save(T/'in'/(r[4]+'.png')); al=im.getchannel('A')
        if al.getextrema()[0]!=al.getextrema()[1]: f(al.convert('RGB')).save(T/'in'/(r[4]+'__a.png'))
    run(T/'in',T/'out',MODEL)
    with Pool(8) as p: n=sum(1 for _ in p.imap_unordered(fin,Q))
    print(n,sum(x.stat().st_size for x in Path('pack32').iterdir())>>20,'MB')
