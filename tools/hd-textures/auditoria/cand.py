"""cand.py make <list> : every listed texture rebuilt by 4 models -> auditoria/cand/<model>/<file>.png (final size, game tones)
cand.py sheet <list> <out> [from to] : game | pack now | 4 models"""
import sys; sys.path[:0]=['.','auditoria']
from pairs import *; from hd import run,wrap,lock,B; from ui32 import solid,edge; from all import pad; import normals as N
M=['ultrasharp-4x','upscayl-standard-4x','high-fidelity-4x','remacri-4x']; C=Path('auditoria/cand')
J={}
for r in csv.reader(open('auditoria/jogo.csv',newline='')): J.setdefault(r[0],r)
def target(n,k,w,h):
    m=max(w,h)
    if k=='dxn': return m*2 if m>=512 else min(m*4,1024)
    if k=='argb' and 'Skybox' not in n and 'Loading' not in n: return m*4
    if m>=2048: return min(m*2,8192)
    if n.endswith('_s') and m<1024: return min(m*2,1024)
    return min(m*4,2048)
def isui(n): return n.startswith('UI/') or '/UI/' in n
def prep(n):
    r=J[n]; im=orig(n,r[1],r[4])
    if r[1]=='bc1': im=pad(im)
    return im
def fin(a):
    n,m=a; r=J[n]; k,w,h,f=r[1],int(r[2]),int(r[3]),r[4]; o=C/m/(f+'.png')
    if o.exists(): return
    t=target(n,k,w,h); wh=(w*t//max(w,h),h*t//max(w,h)); T=C/('t-'+m)
    cr=lambda p:(lambda i:i.crop((B*4,B*4,i.width-B*4,i.height-B*4)))(Image.open(p).convert('RGB'))
    if k=='dxn':
        s=N.decode(Path('nrm' if os.path.exists('nrm/'+f+'.dds') else 'auditoria/orig')/(f+'.dds')); v=np.asarray(cr(T/(f+'.png')),np.float32)/127.5-1; v/=np.maximum(np.linalg.norm(v,axis=2,keepdims=True),1e-6)
        big=N.size(v,wh,Image.BOX); src=N.vec(s); big=big+N.size(N.blur(src)-N.blur(N.size(big,(w,h),Image.BOX)),wh,Image.BICUBIC); sm=N.size(big,(w,h),Image.BOX); ro=lambda q:np.sqrt(((q-q.mean((0,1)))[...,:2]**2).mean())
        if ro(sm)<.92*ro(src): big=big+N.size(src-sm,wh,Image.BICUBIC)
        big/=np.maximum(np.linalg.norm(big,axis=2,keepdims=True),1e-6); Image.fromarray(((big+1)*127.5+.5).clip(0,255).astype('u1')).save(o); return
    im=prep(n); al=im.getchannel('A'); out=lock(vis(im,r),cr(T/(f+'.png')))
    A=lock(al.convert('RGB'),cr(T/(f+'__a.png'))).convert('L') if (T/(f+'__a.png')).exists() else Image.new('L',out.size,al.getextrema()[0])
    if isui(n): a=np.asarray(A).copy(); a[np.asarray(al.filter(ImageFilter.MaxFilter(3)).resize(out.size,Image.NEAREST))==0]=0; A=Image.fromarray(a)
    out.putalpha(A)
    if out.size!=wh: out=Image.merge('RGBA',[c.resize(wh,Image.LANCZOS) for c in out.split()])
    out.save(o)
def vis(im,r): return im.convert('RGB') if r[1]=='bc3' else solid(im)   # in DXT5 alpha is often data: what is under it stays
def make(L,models=M):
    import shutil
    for m in models:
        I=C/'in'
        if I.exists(): shutil.rmtree(I)
        I.mkdir(parents=True); (C/m).mkdir(exist_ok=True); d=0
        for n in L:
            r=J[n]; f=r[4]
            if (C/m/(f+'.png')).exists(): continue
            d+=1; g=edge if isui(n) else wrap
            if r[1]=='dxn': v=((N.vec(N.decode(Path('nrm' if os.path.exists('nrm/'+f+'.dds') else 'auditoria/orig')/(f+'.dds')))+1)*127.5+.5).clip(0,255).astype('u1'); g(Image.fromarray(v)).save(I/(f+'.png')); continue
            im=prep(n); g(vis(im,r)).save(I/(f+'.png')); al=im.getchannel('A')
            if al.getextrema()[0]!=al.getextrema()[1]: g(al.convert('RGB')).save(I/(f+'__a.png'))
        if d: run(I,C/('t-'+m),m)
        with Pool(8) as p: list(p.imap_unordered(fin,[(n,m) for n in L]))
        print(m,d,flush=True)
def row(a):
    n,c=a; r=J[n]; k,f=r[1],r[4]; o=flat(orig(n,k,f)); P=[(1,o)]; X='pack-full/'+f+'.dds'
    P.append(flat(hd(k,f)) if os.path.exists(X) else None)
    for m in M:
        q=C/m/(f+'.png'); P.append(flat(Image.open(q)) if q.exists() else None)
    g=np.asarray(o.convert('L'),np.float32); m=min(c//3,*o.size); g=abs(np.diff(g,axis=1,prepend=g[:,:1])); I=np.pad(g.cumsum(0).cumsum(1),((1,0),(1,0))); S=I[m:,m:]-I[:-m,m:]-I[m:,:-m]+I[:-m,:-m]; y,x=np.unravel_index(S.argmax(),S.shape)
    s=Image.new('RGB',(6*c,c+11)); ImageDraw.Draw(s).text((2,0),n,fill='yellow')
    for i,p in enumerate([o]+P[1:]):
        if p: z=p.width/o.width; s.paste(p.crop((int(x*z),int(y*z),int((x+m)*z),int((y+m)*z))).resize((c,c),Image.BICUBIC if i==0 else Image.LANCZOS),(i*c,11))
    return s
def csheet(L,out,c=160,cols=2):
    with Pool(8) as p: R=p.map(row,[(n,c) for n in L])
    s=Image.new('RGB',(cols*(6*c+8),(len(R)+cols-1)//cols*(c+11)))
    for i,r in enumerate(R): s.paste(r,(i%cols*(6*c+8),i//cols*(c+11)))
    s.save(out)
if __name__=='__main__':
    L=[x for x in Path(sys.argv[2]).read_text().splitlines() if x]
    if sys.argv[1]=='make': make(L)
    else: a,b=(int(sys.argv[4]),int(sys.argv[5])) if len(sys.argv)>4 else (0,999); csheet(L[a:b],sys.argv[3])
