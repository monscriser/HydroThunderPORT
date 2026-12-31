"""lf.py: how far the broad tones of each repainted texture went from the game's own."""
import sys;sys.path[:0]=['.','auditoria','deck']
from pairs import orig;from repaint import R;from PIL import Image
import numpy as np,cv2,os
from concurrent.futures import ProcessPoolExecutor as X
def one(n):
    f=f'deck/out6/{R[n][4]}.dds'
    if not os.path.exists(f):return
    a=np.asarray(orig(n,R[n][1],R[n][4]).convert('RGBA'),np.float32);b=np.asarray(Image.open(f).convert('RGBA').resize(a.shape[1::-1],Image.BOX),np.float32)
    m=a[...,3:]>128;m=m if m.mean()>.05 else m|True;s=max(a.shape)/48;w=cv2.GaussianBlur(m.astype('f4')[...,None],(0,0),s)[...,None]+1e-3
    d=(cv2.GaussianBlur((b-a)[...,:3]*m,(0,0),s)/w)*m;return float(np.sqrt((d*d).sum()/m.sum()/3)),n
if __name__=='__main__':
    with X(6) as p:L=sorted((x for x in p.map(one,open('deck/g.txt').read().split()) if x),reverse=True)
    for v,n in L[:60]:print('%.1f %s'%(v,n))
    print(len(L),'median',L[len(L)//2][0])
