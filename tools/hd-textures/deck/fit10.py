"""fit10.py: where a piece of art (type, HUD part, logo) sits in the game's picture: place, size, slant and turn that give the same pixels."""
from lib10 import *
def mat(P,shape):
    x,y,sx,sy,r,sh=P;h,w=shape[:2];c,s=np.cos(np.radians(r)),np.sin(np.radians(r));L=np.float64([[c,-s],[s,c]])@np.float64([[1,-sh],[0,1]])@np.diag([sx,sy])
    return np.hstack([L,(np.float64([x,y])-L@np.float64([w/2,h/2]))[:,None]])
def place(a,M,W,H,z=1,off=(0,0),q=3):
    """art a (HxW or HxWxC float) through M (art px -> game px) on a W x H picture z times the game's size, its corner at off."""
    S=np.float64([[z*q,0,-off[0]*z*q],[0,z*q,-off[1]*z*q],[0,0,1]]);T=(S@np.vstack([M,[0,0,1]]));T[:2,2]+=T[:2,:2]@[.5,.5]-.5;T=T[:2]
    sc=np.sqrt(abs(np.linalg.det(T[:,:2])));b=a if sc>.8 else cv2.GaussianBlur(a,(0,0),.45/sc)
    g=cv2.warpAffine(b,T,(int(W*q),int(H*q)),flags=cv2.INTER_LINEAR);return cv2.resize(g,(int(W),int(H)),interpolation=cv2.INTER_AREA)
def solve(a,t,box,P,free=(1,1,1,1,1,1),blur=.55,steps=(4,2,1,.5,.25,.1),w=None):
    """a: coverage 0..1; t: game-size picture (what is ink is higher); box: game px. Returns score, P."""
    x0,y0,x1,y1=map(int,box);z=2;W,H=(x1-x0)*z,(y1-y0)*z;T=cv2.resize(t[y0:y1,x0:x1],(W,H),interpolation=cv2.INTER_CUBIC)
    # small copy of the art: quick
    sm=max(1,min(P[2],P[3])*z*3);b=a
    k=1.
    if 1/sm>1.5:
        k=int(1/sm);b=cv2.resize(cv2.GaussianBlur(a,(0,0),k*.4),(a.shape[1]//k,a.shape[0]//k),interpolation=cv2.INTER_AREA)
    kx,ky=a.shape[1]/b.shape[1],a.shape[0]/b.shape[0]
    ex=max(a.shape[1]*P[2],a.shape[0]*P[3])
    def sc(P):
        q=list(P);q[2]*=kx;q[3]*=ky;g=cv2.GaussianBlur(place(b,mat(q,b.shape),W,H,z,(x0,y0),1),(0,0),blur*z);return ncc(g,T)
    S=sc(P);P=list(P);D=[.5,.5,P[2]/ex,P[3]/ex,np.degrees(.6/ex),.6/max(a.shape[0]*P[3],4)]
    for k in steps:
        for _ in range(6):
            was=S
            for i in range(6):
                if not free[i]:continue
                for d in(k*D[i],-k*D[i]):
                    while 1:
                        N=list(P);N[i]+=d;v=sc(N)
                        if v>S+1e-6:P,S=N,v
                        else:break
            if S-was<2e-5:break
    return S,P
def type_(text,font,track=0,em=200):
    """Coverage 0..1 of the text's ink, cut to its box (font: file name in Windows/Fonts)."""
    f=ImageFont.truetype(F+font,em);x=em;im=Image.new('L',(int(f.getlength(text)+em*(2+abs(track)*len(text)))+em,em*2));d=ImageDraw.Draw(im)
    if not track:d.text((x,em//4),text,255,font=f)
    else:
        for i,c in enumerate(text):d.text((x,em//4),c,255,font=f);x+=(f.getlength(text[i:i+2])-f.getlength(text[i+1:i+2]) if i+1<len(text) else 0)+track*em
    return np.asarray(im.crop(im.getbbox()),np.float32)/255
def boxP(a,box,rot=0,sh=0):
    """first guess: the art's box laid on box (game px); rot in degrees (90 = reading downwards)."""
    x0,y0,x1,y1=box;w,h=x1-x0,y1-y0
    if abs(rot)%180==90:w,h=h,w
    return [(x0+x1)/2,(y0+y1)/2,w/a.shape[1],h/a.shape[0],rot,sh]
