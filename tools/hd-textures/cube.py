"""Reflection cubes, 4x -> packcube/<hash>_<w>x<w>_cube.dds (BC7). Each face is upscaled with what surrounds it on the cube, and the
two sides of every edge are blended, so no seam shows."""
import struct,shutil,csv,sys
from hd import *; from raw8 import cubes,bc1; from ampliar import mips; import bc7,xxhash
P=16; FE=4  # border for the upscaler, and the blend at an edge, in the game's texels
def direction(f,u,v):
    o=np.ones_like(u); return np.stack([(o,-v,-u),(-o,-v,u),(u,o,v),(u,-o,-v),(u,-v,o),(-u,-v,-o)][f],-1)
def locate(d):
    """Direction -> face, u, v (Direct3D's cube)."""
    x,y,z=d[...,0],d[...,1],d[...,2]; a=np.abs(d); m=a.argmax(-1); f=m*2+(np.take_along_axis(d,m[...,None],-1)[...,0]<0); k=a.max(-1)
    u=np.choose(f,(-z,z,x,x,x,-x))/k; v=np.choose(f,(-y,-y,z,-z,-y,-y))/k; return f,u,v
def bil(img,x,y):
    h,w=img.shape[:2]; x=np.clip(x,0,w-1); y=np.clip(y,0,h-1); i=np.minimum(x.astype(int),w-2); j=np.minimum(y.astype(int),h-2); a=(x-i)[...,None]; b=(y-j)[...,None]
    return (img[j,i]*(1-a)+img[j,i+1]*a)*(1-b)+(img[j+1,i]*(1-a)+img[j+1,i+1]*a)*b
def grid(w,p):
    t=(np.arange(-p,w+p)+.5)/w*2-1; return np.meshgrid(t,t)
def padded(F):
    """Six (w,w,3) faces -> six with P texels of their neighbours around."""
    w=F[0].shape[0]; u,v=grid(w,P); R=[]
    for f in range(6):
        g,s,t=locate(direction(f,u,v)); o=np.zeros(u.shape+(3,),np.float32)
        for n in range(6): m=g==n; o[m]=bil(F[n],((s+1)/2*w-.5)[m],((t+1)/2*w-.5)[m])
        o[P:-P,P:-P]=F[f]; R.append(o)
    return R
def blend(B,w,k):
    """Upscaled padded faces -> faces; near an edge each side takes part of the other's view of it."""
    W=w*k; u,v=grid(W,0); R=[]; T=lambda c:(c+1)/2*W-.5+P*k
    for f in range(6):
        o=B[f][P*k:-P*k,P*k:-P*k].copy(); d=direction(f,u,v); near=1-np.maximum(abs(u),abs(v)); z=near<2*FE/w
        a=d[z]; idx=np.abs(a).argmax(-1); s=a.copy(); s[np.arange(len(s)),idx]=0; n2=np.abs(s).argmax(-1); g=n2*2+(a[np.arange(len(a)),n2]<0)
        # the same direction on the neighbour's plane
        k2=np.abs(a[np.arange(len(a)),n2]); x,y,zz=a.T; su=np.choose(g,(-zz,zz,x,x,x,-x))/k2; sv=np.choose(g,(-y,-y,zz,-zz,-y,-y))/k2
        c=np.zeros((len(a),3),np.float32); [c.__setitem__(g==n,bil(B[n],T(su[g==n]),T(sv[g==n]))) for n in range(6)]
        q=(.5*(1-near[z]/(2*FE/w)))[:,None]; o[z]=o[z]*(1-q)+c*q; R.append(o)
    return R
def seam(F):
    """Mean step across the cube's edges, against the step one texel inside."""
    w=F[0].shape[0]; e=1+1/w; t=(np.arange(w)+.5)/w*2-1; A=[];I=[]
    for f in range(6):
        for s in(-1,1):
            for h in(0,1):
                u,v=(np.full(w,s*e),t) if h else (t,np.full(w,s*e)); g,x,y=locate(direction(f,u,v)); j=np.arange(w); p=0 if s<0 else w-1; q=1 if s<0 else w-2
                a=F[f][j,p] if h else F[f][p,j]; b=F[f][j,q] if h else F[f][q,j]
                n=np.stack([F[G][min(max(int((Y+1)/2*w),0),w-1),min(max(int((X+1)/2*w),0),w-1)] for G,X,Y in zip(g,x,y)]); A.append(abs(a-n).mean()); I.append(abs(a-b).mean())
    return float(np.mean(A)),float(np.mean(I))
def dds(F,path):
    L=[[bc7.encode(l) for l in mips(x)] for x in F]; W=F[0].width
    H=[124,0xA1007,W,W,len(L[0][0]),0,len(L[0])]+[0]*11+[32,4,struct.unpack('<I',b'DX10')[0]]+[0]*5+[0x401008,0xFE00,0,0,0]+[98,3,4,1,0]
    path.write_bytes(b'DDS '+struct.pack('<36I',*H)+b''.join(b for l in L for b in l))
if __name__=='__main__':
    O=Path('packcube'); O.mkdir(exist_ok=True); T=Path('tmpcube'); shutil.rmtree(T,ignore_errors=True); (T/'in').mkdir(parents=True); C=[c for c in cubes() if 'Proxy' not in c[0]]; rows=[]
    S={c[0]:[np.asarray(bc1(x,c[1],c[1]),np.float32) for x in c[4]] for c in C}
    for n,F in S.items():
        for i,p in enumerate(padded(F)): Image.fromarray(np.clip(p+.5,0,255).astype('u1')).save(T/'in'/f"{n.replace('/','__')}__{i}.png")
    run(T/'in',T/'out','upscayl-standard-4x'); sh=Image.new('RGB',(1640,4*412)); r=0
    for n,w,l,z,X in C:
        F=S[n]; B=[]
        for i,p in enumerate(padded(F)):
            q=Image.open(T/'out'/f"{n.replace('/','__')}__{i}.png").convert('RGB'); B.append(np.asarray(lock(Image.fromarray(np.clip(p+.5,0,255).astype('u1')),q),np.float32))
        G=blend(B,w,4); name=f"{xxhash.xxh3_64_hexdigest(b''.join(X))}_{w}x{w}_cube"; a,b=seam(F),seam(G); rows.append((n,w,name)); print(n,name,'game edge/inside %.1f/%.1f'%a,'hd %.1f/%.1f'%b)
        I=[Image.fromarray(np.clip(g+.5,0,255).astype('u1')).convert('RGBA') for g in G]; dds(I,O/(name+'.dds'))
        if n in('Asgard/Temple','City_night','Babylon/Outside','Hydro/Outside'): 
            sh.paste(Image.fromarray(F[3].astype('u1')).resize((408,408),Image.BICUBIC),(0,r*412)); sh.paste(I[3].convert('RGB').resize((408,408),Image.LANCZOS),(410,r*412)); sh.paste(Image.fromarray(F[2].astype('u1')).resize((408,408),Image.BICUBIC),(820,r*412)); sh.paste(I[2].convert('RGB').resize((408,408),Image.LANCZOS),(1230,r*412)); r+=1
    sh.save('z.png'); csv.writer(open('cube.csv','w',newline='')).writerows(rows)
