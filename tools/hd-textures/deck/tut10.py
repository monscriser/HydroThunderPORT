"""tut10.py: the tutorial pictures: the dial, needle and map ring of our own HD HUD and the Title typeface over the scene of the pack, 4 times the game."""
from fit10 import *
from title10 import field
N=['Boost','BoostActivate','BoostJump','Drafting'];K=4
O={n:game('UI/Tutorial/'+n) for n in N};avg=np.mean([O[n] for n in N],0)
def sdf(t):
    f=field(t);ys,xs=np.where(f>40);return f[ys.min():ys.max()+1,xs.min():xs.max()+1]
cov=lambda f,th=127,w=9:((f-th)/w+.5).clip(0,1)
dial=pack('UI/HUD_Speed_Back_Imperial');dc=dial[...,:3].max(2)
stroke=np.clip((dc-105)/70,0,1)*dial[...,3]/255
yy,xx=np.mgrid[:1024,:1024];ring=np.hypot(xx-511,yy-512);stroke[ring<95]=0
yel=lambda a:(a[...,0]+a[...,1])/2-a[...,2]
sheared=lambda x,y,q:[x,y,.1107*q,.1*q,0,.33]
TXT={n:[('Time',[164.05,75.2,.0780,.0690,0,.33],0),('Position',[744.75,75.2,.0780,.0690,0,.33],0),(t,[x,71.7,.1107,.0998,0,.33],1),(p,[834.85,71.55,.1105,.1,0,.33],1),('16',[882.25,75.17,.0770,.0695,0,.33],1),('/',[859.6,75.6,.0770,.0695,0,.33],1),('MPH',[829.65,456.85,.0521,.0468,0,.33],2)]
 for n,t,x,p in(('Boost','1:28',249.35,'16'),('BoostActivate','0:37',246.05,'16'),('BoostJump','1:18',249.35,'16'),('Drafting','1:27',249.2,'12'))}
NEED={'Boost':-55.3,'BoostActivate':15.7,'BoostJump':28.8,'Drafting':6.8}
W,H=1024*K,512*K
def patch(b):x0,y0,x1,y1=b;return (slice(int(y0*K),int(y1*K)),slice(int(x0*K),int(x1*K))),(x1-x0)*K,(y1-y0)*K
nart=np.zeros((1000,120),np.float32);cv2.fillPoly(nart,[np.int32([[41,8],[79,8],[96,978],[88,992],[32,992],[24,978]])],1.);nart=cv2.GaussianBlur(nart,(0,0),2)
ringart=pack('UI/HUD_MapFrame');rs=np.clip((ringart[...,:3].max(2)-110)/70,0,1)*ringart[...,3]/255
DP=[830.45,409.125,.1649,.1649,0,0]
def needle(n):
    a=np.radians(NEED[n]);L=60;c=(830.45+np.sin(a)*22.5,411-np.cos(a)*22.5)
    im=O[n][...,:3].min(2);S,P=solve(nart,im,(776,356,886,470),[*c,.0615,.0615,NEED[n],0],(1,1,1,0,1,0));P[3]=P[2] if 0 else P[3];print(n,'needle',round(S,3),np.round(P,3));return P
def make(n):
    name='UI/Tutorial/'+n;Hd=pack(name);o=O[n];Z=cv2.resize(Hd,(W,H),interpolation=cv2.INTER_CUBIC)
    # 1. layers: (coverage, colour, box) and the zone where the old drawing goes
    kill=np.zeros((H,W),np.float32);L=[]
    def layer(art,P,b,col,op=1,halo=None,grow=1.3):
        s,w,h=patch(b);c=place(art,mat(P,art.shape),w,h,K,b[:2]);r=int(grow*K)*2+1
        if grow:kill[s]=np.maximum(kill[s],cv2.dilate(c,cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(r,r))))
        g=place(halo,mat(P,art.shape),w,h,K,b[:2]) if halo is not None else None;L.append((s,c,col,op,g))
    D=(760,340,900,478)
    s_,w_,h_=patch(D);M=mat(DP,(1024,1024));dcol=np.dstack([place(dial[...,i]*stroke,M,w_,h_,K,D[:2]) for i in range(3)]);ds=place(stroke,M,w_,h_,K,D[:2]);dcol/=np.maximum(ds,1e-3)[...,None]
    hub=((ring<56)*dial[...,3]/255).astype(np.float32);hc=np.dstack([place(dial[...,i]*hub,M,w_,h_,K,D[:2]) for i in range(3)]);hs=place(hub,M,w_,h_,K,D[:2]);hc/=np.maximum(hs,1e-3)[...,None]
    layer(stroke,DP,D,dcol,.93,grow=1.);layer(hub,DP,D,hc,1,grow=1.)
    layer(nart,needle(n),D,np.float32([253,253,253]),1,grow=1.4)
    B=(120,340,270,480);rc=np.median(o[...,:3][np.abs(np.hypot(np.mgrid[:512,:1024][1]-RP[0],np.mgrid[:512,:1024][0]-RP[1])-RP[2]*rr)<.5],0);layer(rs,RP,B,np.minimum(rc*1.35,240),.95,grow=1.2)
    for t,P,kind in TXT[n]:
        f=sdf(t);b=(int(P[0]-f.shape[1]*P[2]/2-14),int(P[1]-22),int(P[0]+f.shape[1]*P[2]/2+14),int(P[1]+22))
        col=np.float32([[236,236,236],[245,190,8],[226,226,226]][kind]);halo=np.clip((f-46)/70,0,1)*.74
        F=cov(f);g_=place(F,mat(P,F.shape),b[2]-b[0],b[3]-b[1],1,b[:2]);q=o[b[1]:b[3],b[0]:b[2],:3];top=g_>.93;col=np.median(q[top],0)*(1.03) if t!="/" else lastc;lastc=col;layer(F,P,b,col,1,halo if kind<2 else None,1.9 if kind<2 else 1.2)
    kk=cv2.resize(kill,(Hd.shape[1],Hd.shape[0]),interpolation=cv2.INTER_AREA);clean=cv2.inpaint((Hd[...,:3]+.5).clip(0,255).astype('u1'),(kk>.12).astype('u1'),4,cv2.INPAINT_TELEA).astype(np.float32)
    m=cv2.GaussianBlur((kk>.12).astype(np.float32),(0,0),.8);m=cv2.resize(m,(W,H),interpolation=cv2.INTER_LINEAR)[...,None];Z[...,:3]=Z[...,:3]*(1-m)+cv2.resize(clean,(W,H),interpolation=cv2.INTER_CUBIC)*m
    for s,c,col,op,g in L:
        q=Z[s][...,:3]
        if g is not None:q=q*(1-g[...,None])+np.float32([14,12,10])*g[...,None]
        c=(c*op)[...,None];Z[s][...,:3]=q*(1-c)+col*c
    return Z.clip(0,255)
rr=float(np.median(np.hypot(*(np.argwhere(rs>.8)-[511.5,511.5]).T)));yr,xr=np.argwhere(rs>.8).mean(0)
s_,RP=solve(rs,avg[...,:3].max(2),(125,345,260,478),[192,411,.165,.165,0,0],(1,1,1,1,0,0))
if __name__=='__main__':
    print('ring',s_,np.round(RP,3),rr)
    for n in sys.argv[1:] or N:save10(make(n),'UI/Tutorial/'+n);print(n,flush=True)
