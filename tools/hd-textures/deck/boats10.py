"""boats10.py: names, numbers and painted graphics of the boat skins with smooth, hard edges (sharp() of lib10). The whole skin is looked at;
only edges between two clean colours change (gate), metal, dirt and photographs stay the pack's. python boats10.py name ... (or no name: all)"""
from lib10 import *
import csv
def auto(n,s=.33,up=3,lim=45,T=256,ex=()):
    H=pack(n);h,w=H.shape[:2];o=game(n);k=w/o.shape[1];O=H.copy();G=np.zeros((h,w),np.float32)
    f=cv2.GaussianBlur(H,(0,0),k*.3);z=max(int(k*1.1)|1,3);c=(cv2.dilate(f,np.ones((z,z)))-cv2.erode(f,np.ones((z,z)))).max(2);m=np.clip((c-lim)/40,0,1)
    A=H.copy();near=cv2.dilate((m>0).astype('u1'),np.ones((9,9)))
    for y in range(0,h,T):
        for x in range(0,w,T):
            if m[y:y+T,x:x+T].max()<=0:continue
            q=14;P=np.pad(H[max(y-q,0):y+T+q,max(x-q,0):x+T+q],((q-min(y,q),max(0,y+T+q-h)),(q-min(x,q),max(0,x+T+q-w)),(0,0)),mode='edge')
            mk=np.pad(near[max(y-q,0):y+T+q,max(x-q,0):x+T+q],((q-min(y,q),max(0,y+T+q-h)),(q-min(x,q),max(0,x+T+q-w))),mode='edge');mk=cv2.resize(mk,None,fx=up,fy=up,interpolation=0)
            a=sharp(cv2.resize(P,None,fx=up,fy=up,interpolation=cv2.INTER_CUBIC),s*k,up,mask=mk);a=cv2.resize(a,(P.shape[1],P.shape[0]),interpolation=cv2.INTER_AREA)[q:q+T,q:q+T];A[y:y+T,x:x+T]=a[:h-y,:w-x]
    r=np.abs(A-H).max(2);W=(0,0),2.2*k;e=cv2.GaussianBlur(r*(m>0),*W);t=cv2.GaussianBlur(c*(m>0),*W);g=1-np.clip((e/(t+1e-3)-GA)/GB,0,1)
    M=m*g
    for x0,y0,x1,y1 in ex:M[int(y0*k):int(y1*k),int(x0*k):int(x1*k)]=0
    M=cv2.GaussianBlur(cv2.dilate(M,np.ones((3,3))),(0,0),k*.35)[...,None];return (H*(1-M)+A*M).clip(0,255),M[...,0],(e/(t+1e-3))
GA,GB=.165,.07
BOATS=sorted(n for n in R if re.search(r'Boats?/',n) and not re.search(r'(_n|_s|_nrm|_spec|normal|_LOD.*_n)$',n,re.I)) if 0 else []
if __name__=='__main__':
    cv2.setNumThreads(2)
    for n in sys.argv[1:]:a,_,_=auto(n);save10(a,n);print(n,flush=True)
