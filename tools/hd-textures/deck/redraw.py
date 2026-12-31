"""redraw.py: letters, numbers and signs drawn again, not enlarged. Two ways:
trace(): the outlines of the game's own picture as smooth curves with a hard edge (coherence shock filter on the original);
type_(): the words set again in the same typeface, each fitted to the place of the game's letters."""
import sys,csv,os
sys.path[:0]=['.','auditoria','deck']
from pathlib import Path
import numpy as np,cv2
from PIL import Image,ImageDraw,ImageFont
from pairs import orig,hd
from ampliar import write_dds
R={r[0]:r for r in csv.reader(open('auditoria/jogo.csv',newline=''))}
F='C:/Windows/Fonts/'
def big(a,k,wrap=False):
    p=8;b=cv2.copyMakeBorder(a,p,p,p,p,cv2.BORDER_WRAP if wrap else cv2.BORDER_REPLICATE);h,w=b.shape[:2]
    b=cv2.resize(b,(w*k,h*k),interpolation=cv2.INTER_CUBIC);return b[p*k:-p*k,p*k:-p*k]
def shock(img,k,rounds=6,blend=.6,sigma=None,start=None):
    """img float32 HxWxC 0..255 at the size of the drawing; k = how many times larger than the game's."""
    sg=sigma or max(3,int(k*1.5))|1;st=sg*2+1
    for i in range(rounds):
        g=cv2.cvtColor(img[...,:3].clip(0,255).astype(np.float32),cv2.COLOR_RGB2GRAY) if img.shape[2]>=3 else img[...,0]
        if img.shape[2]==4:g=g*.5+img[...,3]*.5
        e=cv2.cornerEigenValsAndVecs(g,st,3).reshape(*g.shape,3,2);x,y=e[...,1,0],e[...,1,1]
        gxx=cv2.Sobel(g,cv2.CV_32F,2,0,ksize=sg);gxy=cv2.Sobel(g,cv2.CV_32F,1,1,ksize=sg);gyy=cv2.Sobel(g,cv2.CV_32F,0,2,ksize=sg)
        gvv=x*x*gxx+2*x*y*gxy+y*y*gyy;m=gvv<0
        lo=cv2.erode(img,None);hi=cv2.dilate(img,None)
        t=np.where(m[...,None],hi,lo);img=img*(1-blend)+t*blend
    return img
def trace(n,size=None,rounds=6,soft=.55,grain=.6,pack='pack-v2',wrap=False):
    r=R[n];o=np.asarray(orig(n,r[1],r[4]).convert('RGBA'),np.float32);h,w=o.shape[:2];H=hd(r[1],r[4],pack).convert('RGBA')
    size=size or H.size;k=max(2,round(size[0]/w))
    a=big(o,k,wrap);a=cv2.GaussianBlur(a,(0,0),k*soft);s=shock(a,k,rounds)
    # the paper, dirt and light of the picture, without its letters: only what is weak, away from the edges
    d=np.asarray(H.resize((w*k,h*k),Image.LANCZOS),np.float32);d=d-cv2.GaussianBlur(d,(0,0),k*1.5);edge=cv2.dilate(abs(s[...,:3]-cv2.GaussianBlur(s[...,:3],(0,0),k*.8)).max(2),np.ones((k*2+1,)*2))
    q=np.clip(1-edge/18,0,1)[...,None];s[...,:3]+=np.clip(d[...,:3],-22,22)*q*grain
    if o[...,3].min()==255:s[...,3]=255
    im=Image.fromarray((s+.5).clip(0,255).astype('u1'));return im if im.size==size else im.resize(size,Image.LANCZOS)
def ink(text,font,size,track,xs,W,Hh,x,y):
    """The line on a W x Hh picture, its letters' box starting at x,y. Drawn 4 times larger, for clean edges."""
    q=4;f=ImageFont.truetype(F+font,max(4,size*q));xx=0;pad=int(size*q);n=sum(f.getlength(c) for c in text)+track*q*len(text)
    im=Image.new('L',(int(n)+pad*2+8,int(size*q*1.7)+8));D=ImageDraw.Draw(im)
    if abs(track)<1e-3:D.text((pad,0),text,255,font=f)
    else:
        for i,c in enumerate(text):
            D.text((pad+xx,0),c,255,font=f);xx+=(f.getlength(text[i:i+2])-f.getlength(text[i+1:i+2]) if i+1<len(text) else 0)+track*q
    b=im.getbbox();a=np.asarray(im,np.float32)
    M=np.float32([[xs/q,0,x-b[0]*xs/q],[0,1/q,y-b[1]/q]])
    big=cv2.warpAffine(a,np.float32([[xs*2/q,0,(x-b[0]*xs/q)*2],[0,2/q,(y-b[1]/q)*2]]),(int(W*2),int(Hh*2)),flags=cv2.INTER_AREA if 0 else cv2.INTER_LINEAR)
    return cv2.resize(big,(int(W),int(Hh)),interpolation=cv2.INTER_AREA)/255,(b[2]-b[0])*xs/q,(b[3]-b[1])/q
def ncc(a,b):a=a-a.mean();b=b-b.mean();return float((a*b).sum()/np.sqrt((a*a).sum()*(b*b).sum()+1e-6))
def fit(o,text,fonts,box,spaced=False,p=3):
    """Where the game's line is: the typeface, size and place that give the same picture at the game's own size."""
    x0,y0,x1,y1=box;X,Y=int(x0-p),int(y0-p);W,Hh=int(x1-x0+2*p),int(y1-y0+2*p);X=max(X,0);Y=max(Y,0);c=o[Y:Y+Hh,X:X+W]
    Hh,W=c.shape[:2];g=c[...,3:4] if o[...,3].min()<60 and c[...,:3].std()<40 else c[...,:3]
    e=np.median(g.reshape(-1,g.shape[2]),0);v=(g-e).reshape(-1,g.shape[2]);u=np.linalg.svd(v-0*v.mean(0),full_matrices=False)[2][0];t=(v@u).reshape(Hh,W);t=t if abs(t.max())>abs(t.min()) else -t
    t=cv2.resize(t,(W*2,Hh*2),interpolation=cv2.INTER_CUBIC);best=None
    for font in fonts:
        s=(y1-y0)*1.35;P=None
        for _ in range(3):
            _,w,h=ink(text,font,s,0,1,W,Hh,0,0);s*=(y1-y0)/h
        _,w,h=ink(text,font,s,0,1,W,Hh,0,0)
        P=[x0-X,y0-Y,s,((x1-x0)-w)/max(len(text)-1,1) if spaced else 0,1 if spaced else (x1-x0)/w]
        def score(P):
            a,_,_=ink(text,font,P[2]*2,P[3]*2,P[4],W*2,Hh*2,P[0]*2,P[1]*2);return ncc(cv2.GaussianBlur(a,(0,0),1),t)
        S=score(P)
        for k in(1,.5,.25,.12):
            for _ in range(3):
                was=S
                for i,d in((0,.6),(1,.6),(2,.5),(4,.03))+(((3,.25),) if spaced else ()):
                    for q in(k*d,-k*d):
                        while 1:
                            N=list(P);N[i]+=q;z=score(N)
                            if z>S+1e-5:P,S=N,z
                            else:break
                if S-was<1e-4:break
        if best is None or S>best[0]:best=(S,font,P)
    S,font,P=best;return S,font,[P[0]+X,P[1]+Y]+P[2:]
def set_(n,lines,size=None,base=None,wear=0,pack='pack-v2'):
    """lines: (text, fonts, box in the game's pixels, spaced)"""
    r=R[n];o=np.asarray(orig(n,r[1],r[4]).convert('RGBA'),np.float32);h,w=o.shape[:2];H=base or hd(r[1],r[4],pack).convert('RGBA');size=size or H.size
    H=np.asarray(H.resize(size,Image.LANCZOS)).copy();k=size[0]/w;only=o[...,3].min()<60 and o[...,3].mean()<150
    todo=[]
    for l in lines:   # first every old line goes, so that none of it is left under its neighbour
        text,fonts,box=l[:3];sp=len(l)>3 and l[3];S,font,P=fit(o,text,fonts,box,sp,1 if box[3]-box[1]<9 else 3);p=6
        X,Y=int((box[0]-p)*k),int((box[1]-p)*k);X,Y=max(X,0),max(Y,0);W,Q=min(int((box[2]+p)*k),size[0])-X,min(int((box[3]+p)*k),size[1])-Y
        a,_,_=ink(text,font,P[2]*k,P[3]*k,P[4],W,Q,P[0]*k-X,P[1]*k-Y);c=H[Y:Y+Q,X:X+W];print(n,text.encode('ascii','replace').decode(),font,'%.3f'%S,flush=True)
        inner=cv2.erode(a,np.ones((max(3,int(k*.5))|1,)*2))>.9;inner=inner if inner.sum()>30 else a>.9;col=np.median(c[inner],0)
        q=c[inner].astype(np.float32);v=q-np.median(c[...,:4].reshape(-1,4),0);u=np.linalg.norm(v[:,:3],axis=1);col=np.median(q[u>=np.quantile(u,.7)],0)   # the ink itself, not its blurred rim
        near=cv2.dilate((a>.2).astype('u1'),cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(int(k*2.4)|1,)*2))
        m=1.2;inb=np.zeros((Q,W),bool);inb[max(0,int((box[1]-m)*k)-Y):int((box[3]+m)*k)-Y,max(0,int((box[0]-m)*k)-X):int((box[2]+m)*k)-X]=1
        if n not in KEEP_ALPHA:
            f=c[...,:3].astype(np.float32);paper=np.median(f[(near==0)&inb],0);v=col[:3]-paper;t=((f-paper)@v)/(v@v)
            old=((t>.22)&inb).astype('u1');near|=cv2.dilate(old,cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(int(k*.9)|1,)*2))
        todo.append((X,Y,W,Q,a,near,col,text))
    if n in KEEP_ALPHA:
        for X,Y,W,Q,a,near,col,text in todo:
            c=H[Y:Y+Q,X:X+W].copy();al=c[...,3].astype(np.float32);rub=cv2.GaussianBlur(np.where(a>.9,np.clip(1-al/255,0,1),0),(0,0),k*.3)
            bad=np.clip((rub-.55)*8,0,1)*cv2.erode((a>.9).astype(np.float32),np.ones((int(k*.6)|1,)*2));al=np.where(near>0,0,al);c[...,3]=np.maximum(al,a*255*(1-bad*wear));H[Y:Y+Q,X:X+W]=c
        return Image.fromarray(H)
    whole=np.zeros(H.shape[:2],'u1')
    for X,Y,W,Q,a,near,col,text in todo:whole[Y:Y+Q,X:X+W]|=near
    d=max(1,int(k/3));sm=cv2.inpaint(H[::d,::d,:3].copy(),whole[::d,::d],3,cv2.INPAINT_TELEA);soft=cv2.GaussianBlur(whole.astype(np.float32),(0,0),1.2)[...,None]
    up=cv2.resize(sm,size,interpolation=cv2.INTER_CUBIC).astype(np.float32);rng=np.random.default_rng(7);gr=(cv2.GaussianBlur(rng.normal(size=H.shape[:2]).astype(np.float32),(0,0),1.1)*8+cv2.GaussianBlur(rng.normal(size=H.shape[:2]).astype(np.float32),(0,0),5)*22)[...,None]
    Z=H.astype(np.float32);Z[...,:3]=Z[...,:3]*(1-soft)+(up+gr*.7)*soft
    for X,Y,W,Q,a,near,col,text in todo:
        A=a[...,None];c=Z[Y:Y+Q,X:X+W];z=c*(1-A)+col*A;z[...,:3]+=gr[Y:Y+Q,X:X+W]*.6*A;Z[Y:Y+Q,X:X+W]=z
    H=(Z+.5).clip(0,255).astype('u1')
    return Image.fromarray(H)
KEEP_ALPHA={'Environments/City/Freewaysign_text'}
ARB=['arialbd.ttf'];AR=['arial.ttf','arialbd.ttf'];CB=['calibrib.ttf'];C=['calibri.ttf']
TYPE={
'Shared/Signage/Warning_signs':[('TOXIC RISK',['Swis721 BlkCn BT Black.ttf','Swis721 Cn BT Bold.ttf','framd.ttf'],(24,170,99,182)),('Warning',ARB,(190,178,296,203)),('Laser Hazard',ARB,(186,206,299,219)),
 ('DANGER',AR+['verdana.ttf','tahoma.ttf','framd.ttf'],(371,186,458,205)),('KEEP OUT!',ARB,(345,233,492,253)),('DANGER',AR+['verdana.ttf','tahoma.ttf','framd.ttf'],(371,289,458,307)),('HIGH VOLTAGE',ARB,(337,336,499,351)),('44000 Volts',ARB,(369,361,466,373)),
 ('DANGER',AR+['verdana.ttf','tahoma.ttf','framd.ttf'],(371,411,458,429)),('Fast moving',ARB,(348,453,487,475)),('currents',ARB,(369,482,464,498))],
'Shared/Signage/Restricted':[('RESTRICTED AREA',C,(23,21,489,49),1),('NO TRESPASSING',CB,(30,81,481,111),1),('*BEYOND THIS',CB,(20,128,232,145),1),('POINT',CB,(82,150,171,166),1),('*PHOTOGRAPHY IS',CB,(31,204,207,215),1),('PROHIBITED',CB,(63,218,175,229),1),
 ('WARNING',CB,(311,142,468,160),1),('U.S. AIRFORCE INSTALLATION',CB,(306,169,473,177),1),('IT IS UNLAWFUL TO ENTER THIS',CB,(313,178,466,185),1),('INSTALLATION WITHOUT THE',CB,(320,186,459,193),1),('WRITTEN PERMISSION OF THE',CB,(316,194,462,201),1),('INSTALLATION COMMANDER',CB,(320,202,458,209),1),('USE OF DEADLY FORCE',CB,(325,219,453,227),1),('AUTHORIZED',CB,(352,228,427,236),1)],
'Powerups/Boost_decal':[('WARNING!!',['ariblk.ttf'],(195,293,304,306)),('Contents under pressure. And are',AR,(167,310,332,320)),('highly flammable. And poisonous.',AR,(168,322,331,333)),('Staring directly at Boost',AR,(173,334,289,345)),('TM',AR,(289,333,298,339)),('flame',AR,(300,334,327,343)),('may cause temporary blindness.',AR,(171,346,328,356)),('Do not taunt the boost.',AR,(194,358,305,367))],
'Environments/City/Freewaysign_text':[('Central District',ARB,(10,6,152,21)),('Interstate 42',ARB,(10,31,126,46)),('Industrial Dr.',ARB,(10,56,131,71)),('Capital Expwy',ARB,(10,81,144,100)),('Downtown',ARB,(10,106,109,121)),('\u00bd',ARB,(197,6,213,21)),('1\u00be',ARB,(187,31,213,46)),('2\u00bc',ARB,(186,56,213,71)),('3',ARB,(203,81,212,95)),('3\u00bd',ARB,(186,106,213,121)),
 ('EXIT ONLY',ARB,(256,8,348,22)),('Through traffic',ARB,(255,31,397,50)),('keep right',ARB,(255,56,351,75))],
}
def save(im,n,out='deck/out7'):
    Path(out).mkdir(exist_ok=True)
    if R[n][1]=='argb':r,g,b,a=im.convert('RGBA').split();im=Image.merge('RGBA',(b,g,r,a))
    write_dds(im,Path(out)/(R[n][4]+'.dds'))
if __name__=='__main__':
    for n in sys.argv[1:]:
        save(set_(n,TYPE[n],wear=1) if n in TYPE else trace(n),n);print(n,flush=True)
