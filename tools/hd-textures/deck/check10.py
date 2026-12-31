"""check10.py: everything in out10 against the game and pack-v2: size, format, mips, alpha, mean difference of the shrunk picture, edges;
writes check10.csv and one before/after sheet per texture in sheets10 (original | pack-v2 | out10, the two places that changed the most, 1:1)."""
from lib10 import *
from multiprocessing import Pool
import struct,glob
def head(p):
    b=open(p,'rb').read(148);h,w=struct.unpack('<II',b[12:20]);m=struct.unpack('<I',b[28:32])[0];f=b[84:88];return w,h,m,(struct.unpack('<I',b[128:132])[0] if f==b'DX10' else f),os.path.getsize(p)
def one(n):
    cv2.setNumThreads(2);f=R[n][4];pn,pp=OUT+'/'+f+'.dds','pack-v2/'+f+'.dds';a,b=head(pn),head(pp)
    o=game(n);A=np.asarray(hd(R[n][1],f,OUT).convert('RGBA'),np.float32);P=pack(n);h,w=o.shape[:2];small=lambda x:cv2.resize(x,(w,h),interpolation=cv2.INTER_AREA)
    a1,p1=small(A),small(P);dm,dp=np.abs(a1-o)[...,:3].mean(),np.abs(p1-o)[...,:3].mean();al=[np.abs(q[...,3]-o[...,3]).mean() for q in(a1,p1)]
    H,W=A.shape[:2];Pu=cv2.resize(P,(W,H),interpolation=cv2.INTER_CUBIC) if P.shape!=A.shape else P;D=np.abs(A-Pu).max(2);edge=max(D[:2].mean(),D[-2:].mean(),D[:,:2].mean(),D[:,-2:].mean())
    if not SH:return [n,f,*a,*b,round(dm,2),round(dp,2),round(al[0],2),round(al[1],2),round(edge,2)]
    k=W/w;c=int(min(150*max(1,w/1024*1.0),w,h));c=max(c,min(w,h,96));E=cv2.boxFilter(cv2.resize(D,(w,h),interpolation=cv2.INTER_AREA),-1,(c,c),borderType=cv2.BORDER_CONSTANT);rows=[];z=max(1,round(600/(c*k)));ou=o
    for i in range(3):
        y,x=np.unravel_index(E.argmax(),E.shape);x0=int(np.clip(x-c//2,0,w-c));y0=int(np.clip(y-c//2,0,h-c));E[max(y0-c//3,0):y0+c+c//3,max(x0-c//3,0):x0+c+c//3]=0
        s=int(c*k*z);v=lambda q,kk:cv2.resize(q[int(y0*kk):int((y0+c)*kk),int(x0*kk):int((x0+c)*kk)],(s,s),interpolation=cv2.INTER_CUBIC)
        rows.append(np.hstack([flat_(v(o,1)),np.zeros((s,6,3)),flat_(v(Pu,k)),np.zeros((s,6,3)),flat_(v(A,k))]))
        if E.max()<=.2:break
    im=pil(np.vstack(rows));im.save('deck/sheets10/'+n.replace('/','_')+'.png');return [n,f,*a,*b,round(dm,2),round(dp,2),round(al[0],2),round(al[1],2),round(edge,2)]
def flat_(q):
    q=q.clip(0,255);a=q[...,3:]/255;return q[...,:3] if a.min()>.98 or a.mean()<.02 else q[...,:3]*a+np.float32([110,60,110])*(1-a)
SH=1
if __name__=='__main__':
    B={R[n][4]:n for n in R};L=sorted(B[os.path.basename(p)[:-4]] for p in glob.glob(OUT+'/*.dds'));w=open('deck/check10.csv','w');w.write('name,file,w,h,mips,fmt,bytes,pack_w,pack_h,pack_mips,pack_fmt,pack_bytes,diff_mine,diff_pack,alpha_mine,alpha_pack,edge_change\n')
    if len(sys.argv)>1:L=[n for n in L if any(a in n for a in sys.argv[1:])]
    with Pool(5) as p:
        for r in p.imap(one,L):w.write(','.join(map(str,r))+'\n');print(*r)
