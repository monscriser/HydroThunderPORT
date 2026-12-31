"""uvmax10.py: the UV Max billboard of out9 with the scribbles the upscaler had put in the letters' white bars taken out."""
from lib10 import *
n='Environments/Stadium/Billboard_uvmax';r=R[n];A=np.asarray(hd(r[1],r[4],'deck/out9').convert('RGBA'),np.float32).copy();o=game(n);k=A.shape[1]//512
U=cv2.resize(o,(A.shape[1],A.shape[0]),interpolation=cv2.INTER_CUBIC);s=lambda x:(x-0)*k
BARS=[(341.2,205.9,352.6,210.3),(341.2,212.0,352.6,216.4),(341.2,220.7,352.6,224.9),(365.3,205.9,376.7,210.3),(365.3,212.0,376.7,216.4),(365.3,220.7,376.7,224.9),(344,232.8,374,237.1),(391.5,220.7,415.2,225.2),(395.5,232.8,411.3,237.1),(387,206.0,394.6,210.2),(389.3,212.2,396.6,216.2)]
for x0,y0,x1,y1 in BARS:
    X0,Y0,X1,Y1=[int(round(v*k)) for v in(x0,y0,x1,y1)];c=A[Y0:Y1,X0:X1];i=int(.55*k)
    m=np.zeros(c.shape[:2],np.float32);m[i:-i,i:-i]=1;m=cv2.GaussianBlur(m,(0,0),k*.12)
    src=U[Y0+k:Y1-k,X0+k:X1-k,:3];t=np.linspace(-1,1,src.shape[1]);X=np.linspace(-1,1,c.shape[1])   # a slow left-to-right run of the game's own colour
    row=np.median(src,0);f=np.stack([np.polyval(np.polyfit(t,row[:,q],1),X) for q in range(3)],1)[None].repeat(c.shape[0],0).astype(np.float32)
    inner=np.median(c[i:-i,i:-i,:3].reshape(-1,3),0);f+=np.percentile(c[i:-i,i:-i,:3].reshape(-1,3),70,axis=0)-np.median(f.reshape(-1,3),0);c[...,:3]=c[...,:3]*(1-m[...,None])+f*m[...,None]
save10(A,n);print(A.shape)
