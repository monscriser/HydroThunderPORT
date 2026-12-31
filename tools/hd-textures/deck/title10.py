"""title10.py: the game's own Title typeface (fonts/Title.bin: a distance-field atlas with metrics), drawn at any size and slant.
field(text): one row of the text as a distance field, 1 em = EM pixels, baseline at y=BASE. shape(): coverage through a matrix."""
from lib10 import *
import struct
_d=open('fonts/Title.bin','rb').read();_n=struct.unpack('>I',_d[12:16])[0];G={}
for i in range(_n):
    e=struct.unpack('>I10f',_d[16+i*44:60+i*44]);G[chr(e[0])]=e[1:]
_p=16+_n*44+8;A=np.frombuffer(_d,np.uint8,512*512,_p).reshape(512,512).astype(np.float32)
EM=400;BASE=400
def field(t):
    W=int(sum(G[c][8] for c in t)*EM+EM*.8);F=np.zeros((int(EM*1.4),W),np.float32);x=.2;P=[]
    for c in t:
        if G[c][1]-G[c][0]<1e-3:x+=G[c][8];continue
        u0,u1,v0,v1,x0,x1,y0,y1,adv,_=G[c];g=A[round(v0*512):round(v1*512),round(u0*512):round(u1*512)]
        w,h=round((x1-x0)*EM),round((y1-y0)*EM);b=cv2.GaussianBlur(cv2.resize(cv2.copyMakeBorder(g,2,2,2,2,cv2.BORDER_REPLICATE),None,fx=16,fy=16,interpolation=cv2.INTER_CUBIC),(0,0),6)[32:-32,32:-32]
        b=cv2.resize(b,(w,h),interpolation=cv2.INTER_AREA);X=round((x+x0)*EM);Y=BASE+round(y0*EM);s=F[max(Y,0):Y+h,X:X+w];s[:]=np.maximum(s,b[max(-Y,0):max(-Y,0)+s.shape[0],:s.shape[1]]);P.append(x);x+=adv
    return F
if __name__=='__main__':
    print(np.unique(A)[[0,1,2,-3,-2,-1]],len(np.unique(A)))
    f=field('Time 1:28 MPH 16/16');print(f.shape);v=f.max()
    Image.fromarray(np.vstack([f/v*255,((f/v-.5)*30+.5).clip(0,1)*255,((f/v-.55)*30+.5).clip(0,1)*255]).astype('u1')).resize((1500,int(1500*f.shape[0]*3/f.shape[1]))).save('deck/tmp10/ti.png')
