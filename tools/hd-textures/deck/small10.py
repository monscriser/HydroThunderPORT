"""small10.py: the tiny texts of the boats that the upscaler had garbled, set in type exactly over the game's own letters.
Fitted on one skin of the family; stamped on the others only where the game's picture has the same text there. Runs after run10.py, on out10."""
from fit10 import *
import glob
J=[ # family, base skin, text, fonts, box (game px), rot, dark ink?
('Cutthroat','Boats/Cutthroat','3543000-34',('impact.ttf','ariblk.ttf','framd.ttf'),(642,128,654,188),-90,1),
('MissB','Boats/MissB','3456-5445\n65484-000',('arialbd.ttf','ariblk.ttf','verdanab.ttf','arial.ttf'),(580,614,593,654.6),90,0),
('MissB','Boats/MissB','3456-5445\n65484-000',('arialbd.ttf','ariblk.ttf','verdanab.ttf','arial.ttf'),(697,615,710,655),-90,0)]
def art(t,f,tr):
    if '\n' not in t:return type_(t,f,tr,120)
    L=[type_(x,f,tr,120) for x in t.split('\n')];h=L[0].shape[0];L[1]=cv2.resize(L[1],(int(L[0].shape[1]*1.055),L[1].shape[0]),interpolation=cv2.INTER_AREA);g=int(h*.13);a=np.zeros((2*h+g,max(x.shape[1] for x in L)),np.float32)
    for i,x in enumerate(L):y=i*(h+g);a[y:y+x.shape[0],:x.shape[1]]=x[:h]
    return a
TIGHT={'HIGH VOLTAGE':0,'WARNING':0}
J+=[] if 1 else [('Razorback','Boats/Razorback','HIGH VOLTAGE',('arialbd.ttf','framd.ttf','arial.ttf'),(442,48.6,474,53.6),180,1),('Razorback','Boats/Razorback','WARNING',('arialbd.ttf','framd.ttf','ariblk.ttf'),(443.6,56,471.5,61),180,1)]
J+=[('Vector','Boats/Vector','R-2300',('arialbd.ttf','framd.ttf','ariblk.ttf'),(606,723,619,751),78,0),('Vector','Boats/Vector','R-2300',('arialbd.ttf','framd.ttf','ariblk.ttf'),(615,914,627,944),97,0)]
def shot(o,box,p=3):x0,y0,x1,y1=box;return int(x0-p),int(y0-p),int(x1+p+1),int(y1+p+1)
def fit(j,verbose=1):
    fam,base,t,fonts,box,rot,dark=j;o=lum(game(base));T=255-o if dark else o;b=None
    for f in fonts:
        for tr in(0,.04,.09):
            a=art(t,f,tr);S,P=solve(a,T,shot(o,box,TIGHT.get(t,1)),boxP(a,box,rot if rot not in(78,97) else 90),blur=.6,steps=(2,1,.5,.2))
            if rot in(78,97):
                P0=boxP(a,box,90);P0[4]=rot;S,P=solve(a,T,shot(o,box,2),P0,blur=.6,steps=(3,1,.5,.2))
            if b is None or S>b[0]:b=(S,P,a,f,tr)
    print(fam,repr(t),round(b[0],3),b[3],b[4],np.round(b[1],3).tolist(),flush=True);return b
def stamp(A,o,b,box,dark,k,T_=''):
    x0,y0,x1,y1=shot(o,box,3);p=TIGHT.get(T_,3);W,H=(x1-x0),(y1-y0);z=4;m1=place(b[2],mat(b[1],b[2].shape),W,H,1,(x0,y0));g=lum(o)[y0:y1,x0:x1];u=3-p;c_=lambda q:q[u:q.shape[0]-u,u:q.shape[1]-u];s=ncc(c_(cv2.GaussianBlur(m1,(0,0),.6)),c_(255-g if dark else g))
    if s<.72:return s
    m=place(b[2],mat(b[1],b[2].shape),W*k*z,H*k*z,k*z,(x0,y0));C=A[y0*k:y1*k,x0*k:x1*k];l=lum(C)
    mm=cv2.resize(m,(W*k,H*k),interpolation=cv2.INTER_AREA);out_=cv2.distanceTransform((mm<.1).astype('u1'),cv2.DIST_L2,5)>1.3*k*.75
    hull=cv2.dilate((mm>.1).astype('u1'),np.ones((int(2.5*k)|1,)*2))>0;e=lum(C);bgv=np.median(e[hull&(out_)]) if (hull&out_).any() else np.median(e[out_])
    B=fill(C,out_);ink=C[(mm>.85)];q=np.argsort(lum(ink));ink=np.median(ink[q[:max(3,len(q)//3)]] if dark else ink[q[-max(3,len(q)//3):]],0)
    near=np.clip(cv2.GaussianBlur((~out_).astype(np.float32),(0,0),.6)*1.2,0,1)[...,None];N=C*(1-near)+B*near;N=N*(1-mm[...,None])+ink*mm[...,None];N[...,3]=C[...,3];A[y0*k:y1*k,x0*k:x1*k]=N;return s
def label(z=40,kind=0):
    """the high voltage label, 35 x 15.3 of the game's pixels, upright: 1 = orange plate, 0 = dark."""
    a=np.ones((int(15.3*z),35*z),np.float32);r=lambda x0,y0,x1,y1,v:cv2.rectangle(a,(int(x0*z),int(y0*z)),(int(x1*z)-1,int(y1*z)-1),v,-1)
    if kind:r(1.8,.3,33.4,7.9,0.);r(3.0,1.5,32.4,6.2,1.)   # the Banshee's: the frame reaches the plate's edge
    else:r(1.5,1.2,33.5,8.9,0.);r(3.1,2.3,31.9,7.8,1.)
    for t,f,b in (('WARNING','arialbd.ttf',(4.0,2.3,31.4,5.4)),('HIGH VOLTAGE','framd.ttf',(1.9,9.1,33.4,13.3))) if kind else (('WARNING','arialbd.ttf',(4.0,3.2,31.0,6.9)),('HIGH VOLTAGE','framd.ttf',(1.4,10.4,33.6,14.1))):
        x0,y0,x1,y1=[int(v*z) for v in b];g=type_(t,f,0,200);a[y0:y1,x0:x1]-=cv2.resize(g,(x1-x0,y1-y0),interpolation=cv2.INTER_AREA)
    return a
LAB=[('Razorback','Boats/Razorback',(440.7,48,475.7,63.3),180),('Banshee','Boats/Banshee',(174,854.1,189,887.9),90),('Banshee','Boats/Banshee',(254,852.1,269,885.7),-90)]
def fitlabel(j):
    fam,base,b,rot=j;a=label(kind=fam=='Banshee');S,P=solve(a,lum(game(base)),shot(None,b,0),boxP(a,b,rot),(1,1,1,1,0,0) if fam=='Razorback' else (0,)*6,blur=.6,steps=(4,2,1,.5));print('label',base,round(S,3),np.round(P,3).tolist(),flush=True);return S,P,a
def stamplabel(A,o,j,f,k):
    x0,y0,x1,y1=shot(o,j[2],3);W,H=x1-x0,y1-y0;M=mat(f[1],f[2].shape);one=np.ones_like(f[2]);m1=place(f[2],M,W,H,1,(x0,y0));p1=place(one,M,W,H,1,(x0,y0))>.98
    s=ncc(cv2.GaussianBlur(m1,(0,0),.6)[p1][None],lum(o)[y0:y1,x0:x1][p1][None])
    if s<.38:return s
    C=A[y0*k:y1*k,x0*k:x1*k];g=lambda q:cv2.resize(place(q,M,W*k*4,H*k*4,k*4,(x0,y0)),(W*k,H*k),interpolation=cv2.INTER_AREA);m,p=g(f[2]),g(one);px=C[p>.98];q=np.argsort(lum(px));n=len(q)//6
    hi,lo=np.median(px[q[-n*2:]],0),np.median(px[q[:n]],0);D=lo+(hi-lo)*(m/np.maximum(p,1e-3)).clip(0,1)[...,None];N=C*(1-p[...,None])+D*p[...,None];N[...,3]=C[...,3];C[:]=N;return s
if __name__=='__main__':
    only=sys.argv[1:];fams={}
    for j in J:
        if not only or j[0] in only:fams.setdefault(j[0],[]).append((j,fit(j)))
    names=[l.strip() for l in open('deck/tmp10/boats.txt')]
    labs={}
    for j in LAB:
        if not only or j[0] in only:labs.setdefault(j[0],[]).append((j,fitlabel(j)));fams.setdefault(j[0],[])
    for fam,L in fams.items():
        for n in names:
            if not re.search('/'+fam+'(X?_|$)',n):continue
            r=R[n];A=np.asarray(hd(r[1],r[4],OUT).convert('RGBA'),np.float32).copy();o=game(n);k=A.shape[1]//o.shape[1];S=[stamp(A,o,b,j[4],j[6],k,j[2]) for j,b in L]
            Q=[stamplabel(A,o,j,f,k) for j,f in labs.get(fam,[])]
            if max(S+[0])>=.72 or max(Q+[0])>=.38:save10(A,n)
            print(n,np.round(S,2).tolist(),np.round(Q,2).tolist(),flush=True)
