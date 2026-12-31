"""led10.py: signs made of lamps, drawn again from their geometry: every square lamp of Warning_LED_failure and every round dot of
Numbers is measured on the game's picture and drawn exactly there."""
from fit10 import *
def spread(p,L):  # 1-D coverage of [a,b) on pixels 0..L
    a,b=p;i=np.arange(L);return np.clip(np.minimum(i+1,b)-np.maximum(i,a),0,1)
def led(K=4):
    n='Shared/Signage/Warning_LED_failure';o=game(n);g=o[...,:3].max(2);H,W=g.shape;z=6
    lm=cv2.GaussianBlur(cv2.dilate(g,np.ones((7,7))),(0,0),1.);g=np.where(lm>90,g/np.maximum(lm,1)*255,0);G=cv2.resize(g,(W*z,H*z),interpolation=cv2.INTER_CUBIC);N,lab,st,_=cv2.connectedComponentsWithStats((G>128).astype('u1'),connectivity=4)
    B=[]
    for x,y,w,h,a in st[1:]:
        if a<4*z*z and not((x==0 or x+w==W*z) and h>=4*z):continue
        B.append((x/z,y/z,(x+w)/z,(y+h)/z))
    B=np.array(B);sz=B[:,2:]-B[:,:2];print(len(B),'lamps',np.percentile(sz,[1,50,99],axis=0).round(2).tolist())
    big=[b for b,s in zip(B,sz) if s.max()>9];print('odd',np.round(big,1)[:20])
    out=np.zeros((H*K,W*K,3),np.float32)
    # lamps of a row (and of a column of the upper sign) share their edges: noise of the compression goes
    def group(v,tol=.9):
        o_=np.argsort(v);r=np.empty(len(v));s=[o_[0]]
        for i in o_[1:]:
            if v[i]-v[s[-1]]>tol*.5:r[s]=np.median(v[s]);s=[i]
            else:s.append(i)
        r[s]=np.median(v[s]);return r
    for part in(B[:,1]<128,B[:,1]>=128):
        for c in range(4):B[part,c]=group(B[part,c])
    for x0,y0,x1,y1 in B:
        X0,Y0,X1,Y1=[int(v) for v in(x0*K-1,y0*K-1,x1*K+2,y1*K+2)];X0=max(X0,0);Y0=max(Y0,0);X1=min(X1,W*K);Y1=min(Y1,H*K)
        c=np.median(o[int(y0+1.5):max(int(y1-.9),int(y0+1.5)+1),int(x0+1.5):max(int(x1-.9),int(x0+1.5)+1),:3].reshape(-1,3),0)
        if x0<=0:c=np.median(o[int(y0+1.5):max(int(y1-.9),int(y0+1.5)+1),0,:3],0);c=c*255/max(c.max(),1)   # the lamps the border cuts
        m=np.outer(spread((y0*K-Y0,y1*K-Y0),Y1-Y0),spread((x0*K-X0,x1*K-X0),X1-X0))[...,None];s=out[Y0:Y1,X0:X1];s[:]=np.maximum(s,m*c)
    save10(np.dstack([out,np.full(out.shape[:2],255,np.float32)]),n)
def dots(K=2):
    n='Shared/Signage/Numbers';o=game(n);a=o[...,3]/255;Hd=pack(n);H,W=a.shape;D=[];yy,xx=np.mgrid[:H,:W]
    r=8.1;k=np.zeros((21,21),np.float32);q=np.mgrid[-10:11,-10:11];k=np.clip(r+.5-np.hypot(*q),0,1).astype(np.float32);k/=k.sum();c=cv2.filter2D(a,-1,k)
    pat={270:["110"],}
    # columns of dots: one lattice per digit, the rows common to all
    best=max(((sum(c[int(round(y0+i*p)),260:1200].sum() for i in range(11)),y0,p) for y0 in np.arange(40,47,.25) for p in np.arange(16.6,17.6,.05)));y0,p=best[1:];print('rows',y0,p)
    for x0,x1 in((275,340),(460,575),(660,780),(858,975),(1065,1180)):
        b=max(((sum(c[int(round(y0+i*p)),int(round(x))] for i in range(11) for x in np.arange(s,x1-6,p)),s) for s in np.arange(x0+4,x0+24,.25)));s=b[1]
        if x0==275:s=288.2
        else:
            e=np.where(c[:,x0:x1].max(0)>.8)[0];s=x0+e.min()+0
            s=min(np.arange(s-2,s+8,.25),key=lambda s:-sum(c[int(round(y0+i*p)),int(round(s+j*p))] for i in range(11) for j in range(6)))
        for i in range(11):
            t=''
            for j in range(3 if x0==275 else 6):
                v=c[int(round(y0+i*p)),int(round(s+j*p))];t+='#' if v>.55 else '.'
                if v>.55:D.append((s+j*p,y0+i*p))
            print(t,end=' ')
        print(round(s,2))
    z=K*3;m=np.zeros((H*z,W*z),np.float32);Y,X=np.ogrid[:H*z,:W*z]
    for x,y in D:
        x_,y_=int(x*z),int(y*z);w=int(9.5*z);s=(slice(y_-w,y_+w),slice(x_-w,x_+w));d=np.hypot(Y[s[0]]-(y+.5)*z,X[:,s[1]]-(x+.5)*z);m[s]=np.maximum(m[s],np.clip(8.25*z-d+.5,0,1))
    m=cv2.resize(m,(W*K,H*K),interpolation=cv2.INTER_AREA);gl=np.minimum(cv2.GaussianBlur(m,(0,0),3.6*K)*.68+cv2.GaussianBlur(m,(0,0),1.3*K)*.3,.9);near=1-m
    al=np.maximum(m,gl);al[al<.012]=0
    q=cv2.resize(al,(W,H),interpolation=cv2.INTER_AREA);far=(cv2.dilate(cv2.resize(m,(W,H),interpolation=cv2.INTER_AREA),np.ones((9,9)))>0)
    print('glow at 2,4,6 px, game',[round(float(np.median(a[(dd:=cv2.distanceTransform((cv2.resize(m,(W,H),interpolation=cv2.INTER_AREA)<.5).astype('u1'),cv2.DIST_L2,5)).round()==v])),3) for v in(1,2,3,4,6,8)],'mine',[round(float(np.median(q[dd.round()==v])),3) for v in(1,2,3,4,6,8)])
    rgb=cv2.resize(Hd[...,:3],(W*K,H*K),interpolation=cv2.INTER_CUBIC);save10(np.dstack([rgb,al*255]),n)
if __name__=='__main__':led();dots()
