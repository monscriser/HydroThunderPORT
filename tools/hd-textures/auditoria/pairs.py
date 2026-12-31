import sys,csv,os; sys.path[:0]=['.','auditoria']
from q import *; from PIL import ImageDraw; import ui32
A32={r[4]:r for r in csv.reader(open('all32.csv',newline=''))}
def orig(n,k,f):
    if k=='dxn':
        from normals import decode; o=decode(Path('nrm' if os.path.exists('nrm/'+f+'.dds') else 'auditoria/orig')/(f+'.dds')); return Image.fromarray(np.dstack([o,np.full(o.shape[:2],255)]).round().astype('u1'))
    if k=='argb': return ui32.src(A32[f])
    return Image.open(('all/' if os.path.exists('all/'+f+'.dds') else 'auditoria/orig/')+f+'.dds').convert('RGBA')
def hd(k,f,d='pack-full'):
    N=Image.open(f'{d}/{f}.dds')
    if k=='dxn': a=np.asarray(N.convert('RGB')).copy(); a[...,2]=255; return Image.fromarray(a)
    N=N.convert('RGBA')
    if k=='argb': r,g,b,a=N.split(); N=Image.merge('RGBA',(b,g,r,a))
    return N
def flat(im,c=(110,60,110)):
    im=im.convert('RGBA'); b=Image.new('RGBA',im.size,c+(255,)); b.alpha_composite(im); return b.convert('RGB')
def pair(a):
    n,k,f,c,d=a
    o=flat(orig(n,k,f)); N=flat(hd(k,f,d)); s=N.width/o.width; m=min(c/s*1.0,min(o.size)); m=max(int(m),8)
    if min(o.size)*s<=c*1.3 and max(o.size)/min(o.size)<=1.5: box=(0,0,*o.size)
    else:
        g=np.asarray(o.convert('L'),np.float32); g=abs(np.diff(g,axis=1,prepend=g[:,:1])); I=np.pad(g.cumsum(0).cumsum(1),((1,0),(1,0)))
        S=I[m:,m:]-I[:-m,m:]-I[m:,:-m]+I[:-m,:-m]; y,x=np.unravel_index(S.argmax(),S.shape); box=(x,y,x+m,y+m)
    q=o.crop(box).resize((c,c),Image.BICUBIC); w=N.crop(tuple(int(v*s) for v in box)).resize((c,c),Image.LANCZOS); return n,q,w
def sheet(rows,out,c=160,cols=6,d='pack-full'):
    with Pool(10) as p: R=p.map(pair,[(*r,c,d) for r in rows],4)
    L=(len(R)+cols-1)//cols; s=Image.new('RGB',(cols*(2*c+4),L*(c+12)),(30,30,30)); D=ImageDraw.Draw(s)
    for i,(n,a,b) in enumerate(R): x,y=i%cols*(2*c+4),i//cols*(c+12); s.paste(a,(x,y+11)); s.paste(b,(x+c,y+11)); D.text((x,y),n[-46:],fill='yellow')
    s.save(out)
if __name__=='__main__':
    X=[r for r in csv.reader(open('auditoria/q.csv',newline=''))]
    lo=sorted(X,key=lambda r:float(r[8]))
    if sys.argv[1]=='low': sheet([(r[0],r[1],r[2]) for r in lo[int(sys.argv[2]):int(sys.argv[3])]],sys.argv[4])
    if sys.argv[1]=='drift': sheet([(r[0],r[1],r[2]) for r in sorted(X,key=lambda r:-float(r[10]))[:60]],sys.argv[4])
    if sys.argv[1]=='all':
        V=sorted((r[0],r[1],r[2]) for r in X); a,b=int(sys.argv[2]),int(sys.argv[3]); sheet(V[a:b],sys.argv[4],120,8)
