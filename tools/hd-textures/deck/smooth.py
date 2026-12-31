"""smooth.py: the letters of the pack's picture with their outlines drawn again as smooth curves with a hard, clean edge,
at twice its size. Only the lettering (two flat colours that meet); photographs and paper stay."""
import sys;sys.path[:0]=['.','auditoria','deck']
from redraw import *
from blend import PHOTO
def smooth(n,s=1.5,up=2):
    r=R[n];H=np.asarray(hd(r[1],r[4],'pack-v2').convert('RGBA'),np.float32);o=orig(n,r[1],r[4]);h,w=H.shape[:2];k=w/o.size[0]
    size=(w*up,h*up);B=cv2.resize(H,size,interpolation=cv2.INTER_CUBIC);p=16
    a=cv2.copyMakeBorder(B,p,p,p,p,cv2.BORDER_REPLICATE);a=cv2.GaussianBlur(a,(0,0),s*up)
    st=int(up*5)|1
    for i in range(5*up):   # each edge steepened where it is: to its darker side below the middle, to its lighter side above
        g=a[...,0]*.3+a[...,1]*.59+a[...,2]*.11+a[...,3]*.5;g=cv2.GaussianBlur(g,(0,0),up*.9)
        gx=cv2.Sobel(g,cv2.CV_32F,1,0);gy=cv2.Sobel(g,cv2.CV_32F,0,1);xx=cv2.Sobel(g,cv2.CV_32F,2,0);yy=cv2.Sobel(g,cv2.CV_32F,0,2);xy=cv2.Sobel(g,cv2.CV_32F,1,1)
        d=(gx*gx*xx+2*gx*gy*xy+gy*gy*yy)/(gx*gx+gy*gy+1e-3);t=np.tanh(d/6)[...,None]
        lo=cv2.erode(a,np.ones((3,3)));hi=cv2.dilate(a,np.ones((3,3)));a=a+.45*np.where(t>0,(lo-a)*t,(hi-a)*-t)
    a=cv2.GaussianBlur(a,(0,0),up*.32)[p:-p,p:-p]
    F=np.concatenate([H[...,:3],H[...,3:]],2);q=cv2.GaussianBlur(F,(0,0),k*.25);e=int(k*.9)|1
    c=(cv2.dilate(q,np.ones((e,e)))-cv2.erode(q,np.ones((e,e)))).max(2);c=np.clip((c-60)/50,0,1)
    for x0,y0,x1,y1 in PHOTO.get(n,()):c[int(y0*k):int(y1*k),int(x0*k):int(x1*k)]=0
    m=cv2.GaussianBlur(cv2.dilate(c.astype(np.float32),np.ones((3,3))),(0,0),k*.35);m=cv2.resize(m,size,interpolation=cv2.INTER_LINEAR)[...,None]
    return Image.fromarray((B*(1-m)+a*m+.5).clip(0,255).astype('u1'))
if __name__=='__main__':
    for n in sys.argv[1:]:save(smooth(n),n,'deck/out9');print(n,flush=True)
