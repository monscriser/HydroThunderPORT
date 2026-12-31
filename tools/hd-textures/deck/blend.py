"""blend.py: the letters drawn again (trace) over the picture's own painting: only where the game's picture has the hard,
two-coloured edges of lettering; photographs (PHOTO, in the game's pixels) stay as they were."""
import sys;sys.path[:0]=['.','auditoria','deck']
from redraw import *
PHOTO={'Environments/City/Ad_billboard_beeritos':[(50,28,120,200),(190,70,300,180)],'Environments/City/Ad_billboard_xbla':[(0,0,250,256),(385,205,512,256)],
'Environments/Stadium/Billboard_hydrob':[(0,95,512,185)],'Environments/Stadium/Billboard_uvmax':[(0,60,330,256)],'Shared/Racing/Scoreboard':[(0,0,512,200)],'Environments/Stadium/Billboard_vu':[(0,60,60,80)]}
def blend(n):
    r=R[n];t=trace(n,rounds=8);T=np.asarray(t.convert('RGBA'),np.float32);H=np.asarray(hd(r[1],r[4],'pack-v2').convert('RGBA').resize(t.size,Image.LANCZOS),np.float32)
    o=np.asarray(orig(n,r[1],r[4]).convert('RGBA'),np.float32);k=T.shape[1]/o.shape[1]
    v=np.maximum(o.max(2)-0,0);q=o.copy();q[...,3]*=.8
    c=(cv2.dilate(q,np.ones((3,3)))-cv2.erode(q,np.ones((3,3)))).max(2);c=np.clip((c-55)/45,0,1);c=cv2.dilate(c.astype(np.float32),np.ones((5,5)))
    for x0,y0,x1,y1 in PHOTO.get(n,()):c[y0:y1,x0:x1]=0
    m=cv2.GaussianBlur(cv2.resize(c,t.size,interpolation=cv2.INTER_LINEAR),(0,0),k*.8)[...,None]
    return Image.fromarray((H*(1-m)+T*m+.5).clip(0,255).astype('u1'))
if __name__=='__main__':
    for n in sys.argv[1:]:save(blend(n),n,'deck/out9');print(n,flush=True)
