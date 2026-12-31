"""lib10.py: what the out10 scripts share. Pictures are float32 RGBA; boxes are always in the game's own pixels.
crisp(): letters of the pack's picture drawn again as smooth curves with a hard edge (the approved smooth.py), only inside boxes.
glyphs(): a line of type through any 2x3 matrix, area-sampled. save10(): same name, BC7 and mips as the pack."""
import sys,os;sys.path[:0]=['.','auditoria','deck']
from redraw import *
from pairs import flat
OUT='deck/out10'
def pack(n):r=R[n];return np.asarray(hd(r[1],r[4],'pack-v2').convert('RGBA'),np.float32)
def game(n):r=R[n];return np.asarray(orig(n,r[1],r[4]).convert('RGBA'),np.float32)
def pil(a):return Image.fromarray((a+.5).clip(0,255).astype('u1'))
def save10(a,n):save(pil(a) if not isinstance(a,Image.Image) else a,n,OUT)
def lum(a):return a[...,0]*.3+a[...,1]*.59+a[...,2]*.11+a[...,3]*.5
def shockup(a,s,up,rounds=None):
    a=cv2.GaussianBlur(a,(0,0),s*up)
    for i in range(rounds or 5*up):
        g=cv2.GaussianBlur(lum(a),(0,0),up*.9)
        gx=cv2.Sobel(g,cv2.CV_32F,1,0);gy=cv2.Sobel(g,cv2.CV_32F,0,1);xx=cv2.Sobel(g,cv2.CV_32F,2,0);yy=cv2.Sobel(g,cv2.CV_32F,0,2);xy=cv2.Sobel(g,cv2.CV_32F,1,1)
        d=(gx*gx*xx+2*gx*gy*xy+gy*gy*yy)/(gx*gx+gy*gy+1e-3);t=np.tanh(d/6)[...,None]
        lo=cv2.erode(a,np.ones((3,3)));hi=cv2.dilate(a,np.ones((3,3)));a=a+.45*np.where(t>0,(lo-a)*t,(hi-a)*-t)
    return cv2.GaussianBlur(a,(0,0),up*.32)
def crisp(H,k,boxes,s=None,up=4,lim=60,size=None,src=None):
    """H at pack size, k = pack/game. Every box is worked at up times the pack and put back at the pack's size (size=1) or size times it."""
    s=.375*k if s is None else s;size=size or 1;h,w=H.shape[:2];O=H.copy() if size==1 else cv2.resize(H,(w*size,h*size),interpolation=cv2.INTER_CUBIC);S=H if src is None else src
    for b in boxes:
        ss=b[4] if len(b)>4 else s;x0,y0,x1,y1=[int(round(v*k)) for v in b[:4]];p=12;X0,Y0,X1,Y1=max(x0-p,0),max(y0-p,0),min(x1+p,w),min(y1+p,h)
        c=S[Y0:Y1,X0:X1];q=16;e=cv2.copyMakeBorder(c,q,q,q,q,cv2.BORDER_REPLICATE);B=cv2.resize(e,None,fx=up,fy=up,interpolation=cv2.INTER_CUBIC)
        a=shockup(B,ss,up)[q*up:-q*up,q*up:-q*up];a=cv2.resize(a,((X1-X0)*size,(Y1-Y0)*size),interpolation=cv2.INTER_AREA)
        f=cv2.GaussianBlur(c,(0,0),k*.25);z=int(k*.9)|1;z=max(z,3);m=(cv2.dilate(f,np.ones((z,z)))-cv2.erode(f,np.ones((z,z)))).max(2);m=np.clip((m-lim)/50,0,1)
        g=np.zeros_like(m);g[y0-Y0:y1-Y0,x0-X0:x1-X0]=1;m=cv2.GaussianBlur(cv2.dilate(m*g,np.ones((3,3))),(0,0),k*.35)
        m=cv2.resize(m,(a.shape[1],a.shape[0]),interpolation=cv2.INTER_LINEAR)[...,None];t=O[Y0*size:Y1*size,X0*size:X1*size];t[:]=t*(1-m)+a*m
    return O.clip(0,255)
def glyphs(text,font,W,H,M,track=0,em=200):
    """Coverage 0..1 on W x H of the text; M maps font units (em pixels, box of the ink starting at 0,0) to the picture."""
    f=ImageFont.truetype(font if ':' in font or '/' in font else F+font,em);d=ImageDraw.Draw(Image.new('L',(1,1)))
    if track:
        x=0;pos=[]
        for i,c in enumerate(text):pos.append(x);x+=f.getlength(text[i:i+2])-f.getlength(text[i+1:i+2])+track*em if i+1<len(text) else f.getlength(c)
        W0=int(x)+em
    else:W0=int(f.getlength(text))+em
    im=Image.new('L',(W0,em*2));d=ImageDraw.Draw(im)
    if track:
        for c,x in zip(text,pos):d.text((em//2+x,em//4),c,255,font=f)
    else:d.text((em//2,em//4),text,255,font=f)
    b=im.getbbox();im=im.crop(b);a=np.pad(np.asarray(im,np.float32),2);M=np.float32(M).copy();M[:,2]-=M[:,:2]@np.float32([2,2])
    z=4;S=np.float32([[z,0,0],[0,z,0]]);M3=np.vstack([M,[0,0,1]]);T=(np.float32([[z,0,z/2-.5],[0,z,z/2-.5],[0,0,1]])@np.float32(M3))[:2]
    sc=np.sqrt(abs(np.linalg.det(T[:,:2])))
    if sc<.6:a=cv2.GaussianBlur(a,(0,0),.35/sc)
    g=cv2.warpAffine(a,T,(W*z,H*z),flags=cv2.INTER_LINEAR);return cv2.resize(g,(W,H),interpolation=cv2.INTER_AREA)/255,(b[2]-b[0],b[3]-b[1])
def fill(X,w,first=1.2,last=60):
    """X where w is 1; elsewhere what the nearest good pixels say (normalised blurs, from fine to coarse)."""
    X=X if X.ndim==3 else X[...,None];w=w.astype(np.float32);O=X*w[...,None];have=w.copy();s=first
    while s<last:
        a=cv2.GaussianBlur(X*w[...,None],(0,0),s);a=a[...,None] if a.ndim==2 else a;b=cv2.GaussianBlur(w,(0,0),s);new=(have<.5)&(b>.02)
        O[new]=(a/np.maximum(b,1e-6)[...,None])[new];have[new]=1;s*=1.7
    if (have<.5).any() and w.sum():O[have<.5]=(X*w[...,None]).sum((0,1))/w.sum()
    return O
def relayer(C,masks,rim,grain=0,soft=0):
    """C: a piece of the pack (HxWxC). masks: coverages 0..1 from the outermost layer in (outline, letter ...), each inside the one before.
    Every layer keeps its own pixels where they are farther than rim from any border; near a border they are continued from there. Then the
    layers are put together again with the exact borders."""
    L=[np.ones(C.shape[:2],np.float32)]+list(masks);D=[]
    for m in L[1:]:
        q=(m>.5).astype('u1');D.append(np.maximum(cv2.distanceTransform(q,cv2.DIST_L2,5),cv2.distanceTransform(1-q,cv2.DIST_L2,5)) if q.any() else np.full(q.shape,1e6))
    out=None
    for i,m in enumerate(L):
        inside=(m>.5) if i else np.ones(m.shape,bool)
        for r in L[i+1:]:inside&=r<=.5
        far=np.min(D,0);r=rim if np.isscalar(rim) else rim[i]
        own=inside&(far>r)
        while own.sum()<.12*max(inside.sum(),1) and r>.4:r*=.75;own=inside&(far>r)
        F=fill(C,own)
        w=cv2.GaussianBlur(own.astype(np.float32),(0,0),.8)[...,None]*own[...,None];F=F if soft==0 else F
        out=F if out is None else out*(1-m[...,None])+F*m[...,None]
    return out
import ctypes
DLL=ctypes.CDLL(os.path.abspath('deck/c10/sharp.dll')) if os.path.exists('deck/c10/sharp.dll') else None
def sharp(a,s,up,rounds=None,mask=None):
    """shockup without coloured fringes: every pixel takes the colour that lies one step to its own side of the edge, all channels together."""
    a=cv2.GaussianBlur(a,(0,0),s*up);h,w=a.shape[:2]
    if DLL:   # same thing in C (c10/sharp.c)
        mask=np.full((h,w),1,np.uint8) if mask is None else mask;b=np.ascontiguousarray(a,np.float32);b=np.dstack([b]+[b[...,:1]*0]*(4-b.shape[2])) if b.shape[2]<4 else b.copy();mk=np.ascontiguousarray(mask,np.uint8);DLL.sharp(b.ctypes.data_as(ctypes.c_void_p),mk.ctypes.data_as(ctypes.c_void_p),h,w,4,rounds or 6*up,ctypes.c_float(up*.9));a=b[...,:a.shape[2]]
        return cv2.GaussianBlur(a,(0,0),up*.32)
    Y,X=np.mgrid[:h,:w].astype(np.float32);G=[]
    for i in range(rounds or 6*up):
        q=cv2.GaussianBlur(a,(0,0),up*.9);b=None
        for c in range(q.shape[2]):
            g=q[...,c];gx=cv2.Sobel(g,cv2.CV_32F,1,0);gy=cv2.Sobel(g,cv2.CV_32F,0,1);xx=cv2.Sobel(g,cv2.CV_32F,2,0);yy=cv2.Sobel(g,cv2.CV_32F,0,2);xy=cv2.Sobel(g,cv2.CV_32F,1,1)
            m=gx*gx+gy*gy;d=(gx*gx*xx+2*gx*gy*xy+gy*gy*yy)/(m+1e-3);n=np.sqrt(m)+1e-3
            if b is None:b=[m,d,gx/n,gy/n]
            else:
                z=m>b[0];b=[np.where(z,u,v) for u,v in zip((m,d,gx/n,gy/n),b)]
        t=np.tanh(b[1]/6);sg=-np.sign(t);a=a+(.6*np.abs(t))[...,None]*(cv2.remap(a,X+sg*b[2],Y+sg*b[3],cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE)-a)
    return cv2.GaussianBlur(a,(0,0),up*.32)
def redo(H,k,boxes,s=.42,up=4,lim=45,o=None,mix=0.,size=1):
    """crisp() with sharp(). boxes in game px, optional 5th value = its own s (in game px). o: the game's picture; mix: how much of it (instead of the pack) says where edges are."""
    h,w=H.shape[:2];O=H.copy() if size==1 else cv2.resize(H,(w*size,h*size),interpolation=cv2.INTER_CUBIC)
    U=H if not mix else H*(1-mix)+mix*cv2.resize(o,(w,h),interpolation=cv2.INTER_CUBIC)
    for b in boxes:
        ss=(b[4] if len(b)>4 else s)*k;x0,y0,x1,y1=[int(round(v*k)) for v in b[:4]];x0,y0,x1,y1=max(x0,0),max(y0,0),min(x1,w),min(y1,h);p=12
        X0,Y0,X1,Y1=max(x0-p,0),max(y0-p,0),min(x1+p,w),min(y1+p,h);c=U[Y0:Y1,X0:X1];q=12;e=cv2.copyMakeBorder(c,q,q,q,q,cv2.BORDER_REPLICATE)
        a=sharp(cv2.resize(e,None,fx=up,fy=up,interpolation=cv2.INTER_CUBIC),ss,up)[q*up:-q*up,q*up:-q*up];a=cv2.resize(a,((X1-X0)*size,(Y1-Y0)*size),interpolation=cv2.INTER_AREA)
        f=cv2.GaussianBlur(c,(0,0),k*.3);z=max(int(k*1.1)|1,3);m=(cv2.dilate(f,np.ones((z,z)))-cv2.erode(f,np.ones((z,z)))).max(2);m=np.clip((m-lim)/40,0,1)
        g=np.zeros_like(m);g[y0-Y0:y1-Y0,x0-X0:x1-X0]=1;m=cv2.GaussianBlur(cv2.dilate(m*g,np.ones((3,3))),(0,0),k*.35);m=cv2.resize(m,(a.shape[1],a.shape[0]),interpolation=cv2.INTER_LINEAR)[...,None]
        t=O[Y0*size:Y1*size,X0*size:X1*size];t[:]=t*(1-m)+a*m
    return O.clip(0,255)
