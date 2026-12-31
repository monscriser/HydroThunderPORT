"""num10.py: numberSequence_d, the stencilled train number, set in DIN (Bahnschrift), figure by figure where the game has it; paint wear and stencil bridges stay."""
from fit10 import *
n='Shared/Decals/numberSequence_d';o=game(n);a=o[...,3]
def din(c,w,wd,em=300,t=5):
    if c=='5':   # the plate's own 5: bar, stem and an open bowl
        u=20;g=np.zeros((44*u,20*u),np.float32);r=lambda x0,y0,x1,y1,v:cv2.rectangle(g,(int(x0*u),int(y0*u)),(int(x1*u)-1,int(y1*u)-1),v,-1)
        def rr(x0,y0,x1,y1,R,v):
            x0,y0,x1,y1,R=[int(q*u) for q in(x0,y0,x1,y1,R)];cv2.rectangle(g,(x0+R,y0),(x1-R-1,y1-1),v,-1);cv2.rectangle(g,(x0,y0+R),(x1-1,y1-R-1),v,-1)
            for X in(x0+R,x1-R-1):
                for Y in(y0+R,y1-R-1):cv2.circle(g,(X,Y),R,v,-1)
        rr(0,16,20,44,9.2,1.);rr(t,21.2,20-t,38.8,min(4.8,9.9-t),0.);r(0,24.8,t+.01,34.6,0.);cv2.fillPoly(g,[np.int32([[0,33*u],[int(t*u)+1,33*u],[int(t*u)+1,int(34.9*u)],[0,int(35.6*u)]])],0.);r(0,0,t,24.8,1.);r(0,0,16.4,5.6,1.);return g
    if c=='7':g=np.zeros((880,400),np.float32);cv2.fillPoly(g,[np.int32([[0,0],[399,0],[399,112],[128,879],[8,879],[270,118],[96,118],[96,188],[0,188]])],1.);return g
    f=ImageFont.truetype(F+'bahnschrift.ttf',em);f.set_variation_by_axes([w,wd]);im=Image.new('L',(em*2,em*2));ImageDraw.Draw(im).text((em//2,em//4),c,255,font=f);return np.asarray(im.crop(im.getbbox()),np.float32)/255
Q=[('1',(21,9,33,53)),('5',(37,9,57,53)),('5',(61,9,82,53)),('5',(98,9,118,53)),('0',(133,8,153,52)),('7',(159,9,179,52)),('8',(183,8,204,52)),('5',(222,16,235,51))]
Hd=pack(n);K=Hd.shape[1]//256;H,W=Hd.shape[:2];z=2;m=np.zeros((H*z,W*z),np.float32)
for c,b in Q:
    best=None
    for w in((400,520,620,700) if c not in '57' else (400,)):
        for wd in((75,88,100) if c not in '57' else (100,)):
            g=din(c,w,wd,t=6.7 if b[0]==222 else 5);S,P=solve(g,a,(b[0]-3,b[1]-4,b[2]+3,b[3]+4),boxP(g,b),(1,1,1,1,0,0),steps=(2,1,.5,.2))
            if best is None or S>best[0]:best=(S,w,wd,P,g)
    S,w,wd,P,g=best;print(c,b,round(S,3),w,wd,np.round(P,3));m=np.maximum(m,place(g,mat(P,g.shape),W*z,H*z,K*z))
print('m',m.max(),m.mean());g=np.ones((40,100),np.float32);S,P=solve(g,a,(204,28,222,41),boxP(g,(208,31.5,219,37)),(1,1,1,1,0,0));print('-',round(S,3),P);m=np.maximum(m,place(g,mat(P,g.shape),W*z,H*z,K*z))
# the stencil's bridges: (h or v, where, from, to), in the game's pixels
BR=[('h',20.4,20,34),('h',39.6,20,34),('h',20.4,36,43),('h',39.6,50,58),('v',44.3,8,17),('v',44.3,23,34),('v',49.7,23,34),('v',44.3,44,54),('v',49.7,44,54),
('h',20.4,60,67),('h',39.6,74,84),('v',69.3,8,17),('v',76.9,8,17),('v',69.3,23,34),('v',74.8,23,34),('v',69.3,44,54),('v',74.8,44,54),
('h',19.5,97,104),('h',39.6,111,120),('v',106.6,8,17),('v',106.6,23,34),('v',111.8,23,34),('v',106.6,44,54),('h',23.1,132,154),('h',39.6,132,154),('v',142.6,8,16),('v',147.6,8,16),('v',142.6,45,54),('v',147.6,45,54),
('v',169.3,8,16),('h',23.2,164,180),('h',39.0,159,180),('h',20.4,182,205),('h',39.6,182,205),('v',191,8,17),('v',195.6,8,17),('v',191,25,34),('v',195.6,25,34),('v',191,44,53),('v',195.6,44,53),('h',23.8,221,227),('h',40,229,236)]
A=Hd[...,3];k3=np.ones((7,7),np.uint8);flat_=cv2.morphologyEx(A,cv2.MORPH_CLOSE,k3);mm=cv2.resize(m,(W,H),interpolation=cv2.INTER_AREA)
d=cv2.distanceTransform((mm>.5).astype('u1'),cv2.DIST_L2,5);do=cv2.distanceTransform((mm<.5).astype('u1'),cv2.DIST_L2,5)
i0=fill(flat_,d>K*1.5)[...,0];ink=cv2.GaussianBlur(fill(flat_,(d>K*.3)&(flat_>i0*.87))[...,0],(0,0),K*.5);back=fill(A,do>K*1.6)[...,0]
grain=A-cv2.GaussianBlur(A,(0,0),K*.5);ink=(ink+np.where((d>K*1.3)&(cv2.erode((flat_>i0*.87).astype('u1'),np.ones((9,9)))>0),np.clip(grain,-10,10),0)).clip(0,255)
z=2;I,B=[cv2.resize(q,(W*z,H*z),interpolation=cv2.INTER_CUBIC) for q in(ink,back)];Y,X=np.mgrid[:H*z,:W*z];Y=(Y+.5)/(K*z);X=(X+.5)/(K*z);g=np.zeros_like(m)
for t,p,u,v in BR:
    c,l=(Y,X) if t=='h' else (X,Y);g=np.maximum(g,np.clip((.3-abs(c-p))*K*z/2+.5,0,1)*((l>u)&(l<v)))
rgb=fill(Hd[...,:3],(d>K*.3)&(flat_>i0*.87)&(Hd[...,1]>205));rgb=cv2.resize(np.where(((do>K*1.6)|(d>K*1.2))[...,None],np.where(do[...,None]>0,rgb,Hd[...,:3]),rgb),(W*z,H*z),interpolation=cv2.INTER_CUBIC)
ro=cv2.resize(fill(Hd[...,:3],do>K*1.6),(W*z,H*z),interpolation=cv2.INTER_CUBIC);ai=I*(1-.5*g)*m;ao=B*(1-m);rgb=(rgb*ai[...,None]+ro*ao[...,None])/np.maximum(ai+ao,1e-3)[...,None]
O=np.dstack([rgb,B*(1-m)+I*(1-.5*g)*m]);save10(O,n)
