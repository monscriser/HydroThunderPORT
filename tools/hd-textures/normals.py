"""Normal maps (DXN, two channels) rebuilt in HD: normals.py extract | test | build | qa

The picture the upscaler sees is the whole vector (x, y, z as RGB). What comes back is taken as a direction again, the
game's own slopes are put back at its own size, and z is dropped: the game rebuilds it."""
import sys,struct,csv,subprocess,shutil
from pathlib import Path
from multiprocessing import Pool
import numpy as np, xxhash
from PIL import Image,ImageFilter
B=16; UP=Path(r'C:\Program Files\Upscayl\resources')
def bc4(u):                                   # n x 8 bytes -> n x 16 values 0..255
    a,b=u[:,0].astype(np.float32),u[:,1].astype(np.float32); p=np.zeros((len(u),8),np.float32); p[:,0]=a; p[:,1]=b; m=a>b
    for i in range(6): p[:,i+2]=((6-i)*a+(i+1)*b)/7
    for i in range(4): p[~m,i+2]=(((4-i)*a+(i+1)*b)/5)[~m]
    p[~m,6]=0; p[~m,7]=255; bits=sum(u[:,2+i].astype(np.uint64)<<np.uint64(8*i) for i in range(6))
    return np.stack([p[np.arange(len(u)),(bits>>np.uint64(3*i)&np.uint64(7)).astype(int)] for i in range(16)],1)
def decode(path):                             # -> h x w x 2 floats 0..255
    d=path.read_bytes(); h,w=struct.unpack_from('<2I',d,12); off=148 if d[84:88]==b'DX10' else 128; n=max(w//4,1)*max(h//4,1)
    u=np.frombuffer(d,np.uint8,n*16,off).reshape(-1,16); o=np.empty((h,w,2),np.float32)
    for c in (0,1): o[...,c]=bc4(u[:,c*8:c*8+8]).reshape(h//4,w//4,4,4).swapaxes(1,2).reshape(h,w)
    return o
def enc4(v):                                  # n x 16 -> n x 8
    hi=np.ceil(v.max(1)).clip(0,255); lo=np.floor(v.min(1)).clip(0,255); best=None
    for inset in (0,1/32,1/16):
        e=(hi-lo)*inset; a=np.round(hi-e); b=np.round(lo+e); same=a<=b; a=np.where(same,np.minimum(b+1,255),a); b=np.where(same&(a<=b),a-1,b)
        p=np.stack([a,b]+[((6-i)*a+(i+1)*b)/7 for i in range(6)],1); q=abs(v[:,:,None]-p[:,None,:]); ix=q.argmin(2); er=(q.min(2)**2).sum(1)
        if best is None: best=[er,a,b,ix]
        else:
            m=er<best[0]
            for k,x in enumerate((er,a,b,ix)): best[k][m]=x[m]
    _,a,b,ix=best; bits=np.zeros(len(v),np.uint64)
    for i in range(16): bits|=ix[:,i].astype(np.uint64)<<np.uint64(3*i)
    o=np.empty((len(v),8),np.uint8); o[:,0]=a; o[:,1]=b
    for i in range(6): o[:,2+i]=(bits>>np.uint64(8*i)&np.uint64(255)).astype(np.uint8)
    return o
def bc5(v):
    h,w=v.shape[:2]; v=np.pad(v,((0,-h%4),(0,-w%4),(0,0)),'edge'); H,W=v.shape[:2]
    return np.concatenate([enc4(v[...,c].reshape(H//4,4,W//4,4).swapaxes(1,2).reshape(-1,16)) for c in (0,1)],1).tobytes()
def vec(v): xy=v/127.5-1; return np.dstack([xy,np.sqrt(np.maximum(0,1-(xy**2).sum(2)))])
def write(xy,path):
    L=[]; v=vec(xy)
    while 1:
        L.append(bc5((v[...,:2]+1)*127.5)); h,w=v.shape[:2]
        if h==w==1: break
        if h>1: v=(v[0::2]+v[1::2])/2
        if w>1: v=(v[:,0::2]+v[:,1::2])/2
        n=np.linalg.norm(v,axis=2,keepdims=True); v=v/np.maximum(n,1e-6)
    h,w=xy.shape[:2]; H=[124,0xA1007,h,w,len(L[0]),0,len(L)]+[0]*11+[32,4,struct.unpack('<I',b'DX10')[0]]+[0]*5+[0x401008,0,0,0,0]+[83,3,0,1,0]
    path.write_bytes(b'DDS '+struct.pack('<36I',*H)+b''.join(L))
def size(a,wh,f): return np.dstack([np.asarray(Image.fromarray(a[...,c].astype(np.float32)).resize(wh,f)) for c in range(a.shape[2])])
def blur(a): return np.dstack([np.asarray(Image.fromarray(a[...,c].astype(np.float32),'F').resize((max(a.shape[1]//2,1),max(a.shape[0]//2,1)),Image.BOX).resize((a.shape[1],a.shape[0]),Image.BICUBIC)) for c in range(a.shape[2])])
def extract():
    from extrair import tiled
    o=Path('nrm'); o.mkdir(exist_ok=True); rows=[]
    for p in sorted(Path('raw').rglob('*')):
        if not p.is_file() or 'Cube' in str(p): continue
        d=p.read_bytes(); w,h,l,fmt,n=struct.unpack('>5I',d[:20])
        if fmt&0xff!=0x71: continue
        b=np.frombuffer(d,'>u2',(len(d)-20)//2,20).astype('<u2'); b=b[:len(b)//8*8].reshape(-1,8); ix=tiled(w//4,h//4,16)
        if ix.max()>=len(b): print('short',p,w,h); continue
        x=b[ix].tobytes(); f=f'{xxhash.xxh3_64_hexdigest(x)}_{w}x{h}_dxn.dds'; rows.append((p.relative_to('raw').as_posix().split('/',1)[1],f))
        H=bytearray(128); struct.pack_into('<4s7I',H,0,b'DDS ',124,0x81007,h,w,len(x),0,1); struct.pack_into('<2I4s',H,76,32,4,b'ATI2'); struct.pack_into('<I',H,108,0x1000); (o/f).write_bytes(bytes(H)+x)
    csv.writer(open('nrm.csv','w',newline='')).writerows(rows); print(len(rows),len({r[1] for r in rows}))
def finish(a):
    f,tmp,pack=a; s=decode(Path('nrm')/f); h,w=s.shape[:2]; im=np.asarray(Image.open(Path(tmp)/'out'/(f[:-4]+'.png')).convert('RGB'),np.float32)
    im=im[B*4:-B*4,B*4:-B*4]; m=max(w,h); t=m*2 if m>=512 else min(m*4,1024); wh=(w*t//m,h*t//m)
    v=im/127.5-1; v/=np.maximum(np.linalg.norm(v,axis=2,keepdims=True),1e-6); big=size(v,wh,Image.BOX)
    src=vec(s); d=blur(src)-blur(size(big,(w,h),Image.BOX)); big=big+size(d,wh,Image.BICUBIC)      # the game's own slopes
    small=size(big,(w,h),Image.BOX); rough=lambda q:np.sqrt(((q-q.mean((0,1)))[...,:2]**2).mean())
    if rough(small)<.92*rough(src): big=big+size(src-small,wh,Image.BICUBIC)      # fine grain the upscaler smoothed away
    big/=np.maximum(np.linalg.norm(big,axis=2,keepdims=True),1e-6); big[...,2]=np.maximum(big[...,2],0)
    write((big[...,:2]+1)*127.5,Path(pack)/f); return f,wh
def build(names,pack,model):
    tmp=Path('tmp-nrm-'+model); (tmp/'in').mkdir(parents=True,exist_ok=True); (tmp/'out').mkdir(exist_ok=True); Path(pack).mkdir(exist_ok=True)
    for f in names:
        v=((vec(decode(Path('nrm')/f))+1)*127.5+.5).clip(0,255).astype(np.uint8); Image.fromarray(np.pad(v,((B,B),(B,B),(0,0)),'wrap')).save(tmp/'in'/(f[:-4]+'.png'))
    subprocess.run([UP/'bin/upscayl-bin.exe','-i',tmp/'in','-o',tmp/'out','-s','4','-f','png','-m',UP/'models','-n',model],check=True,capture_output=True)
    with Pool(10) as p: print(sum(1 for _ in p.imap_unordered(finish,[(f,str(tmp),pack) for f in names])),'written',pack)
if __name__=='__main__':
    rows=list(csv.reader(open('nrm.csv'))) if Path('nrm.csv').exists() else []
    if sys.argv[1]=='extract': extract()
    if sys.argv[1]=='test':
        pick=[r[1] for r in rows if any(k in r[0] for k in ('N_Viking_n','BrickOld_n','C_Dock_wooden_n','Cliff_lumpy_n','Rimsnbolts_a_n','RunicWarning_n'))]
        for m in sys.argv[2:]: build(pick,'nrm-'+m,m)
    if sys.argv[1]=='finish':
        with Pool(10) as p: print(sum(1 for _ in p.imap_unordered(finish,[(f,'tmp-nrm-high-fidelity-4x','nrm-pack') for f in sorted({r[1] for r in rows})])),'finished')
    if sys.argv[1]=='build': build(sorted({r[1] for r in rows}),sys.argv[3],sys.argv[2])
