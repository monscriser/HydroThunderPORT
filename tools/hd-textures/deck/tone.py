"""tone.py <in> <out> [names]: puts the broad tones of the game back under the repainted detail, so that plain walls,
roads and snow do not get clouds of ours. Snow and rivets keep only part of the detail."""
import sys;sys.path[:0]=['.','auditoria','deck']
from pairs import orig,hd;from repaint import R;from ampliar import write_dds;from PIL import Image
from pathlib import Path
import numpy as np,cv2,os,shutil
from concurrent.futures import ProcessPoolExecutor as X
GRAIN={'SnowDrift':.3,'SnowRocky':.35,'SnowSmooth':.25,'SteelPlate01':.5,'midEast_wall_04':.6}
def G(x,s):q=int(s*3)+1;return cv2.GaussianBlur(cv2.copyMakeBorder(x,q,q,q,q,cv2.BORDER_WRAP),(0,0),s)[q:-q,q:-q]
def band(im,wh):x=np.asarray(im.convert('L').resize(wh,Image.BOX),np.float32);return G(x,1.)-G(x,6.)
def one(a):
    n,i,o=a;f=R[n][4]+'.dds'
    if not os.path.exists(f'{i}/{f}'):return
    b=Image.open(f'{i}/{f}').convert('RGBA');al=b.getchannel('A');b=np.asarray(b.convert('RGB'),np.float32);h,w=b.shape[:2]
    og=orig(n,R[n][1],R[n][4]);O=np.asarray(og.convert('RGB').resize((w,h),Image.BICUBIC),np.float32);k=GRAIN.get(n.split('/')[-1])
    x,y=band(og,og.size),band(Image.fromarray(b.astype('u1')),og.size);kept=float((x*y).sum()/max((x*x).sum(),1e-3))  # how much of the game's own drawing is still there
    v2=hd(R[n][1],R[n][4],'pack-v2').convert('RGB')
    if k or kept<.85:
        g=b-G(b,max(3.*max(w,h)/2048,1.));g=np.clip(g,-26,26);b=np.asarray(v2.resize((w,h),Image.LANCZOS),np.float32)+g*(k or .6);k=1
    s=max(9.*max(w,h)/2048,2);d=G(b-O,s);v=float(np.sqrt((d*d).mean()))
    if v<1.6 and not k:shutil.copyfile(f'{i}/{f}',f'{o}/{f}');return v,n,'%.2f same'%kept
    im=Image.fromarray((b-d+.5).clip(0,255).astype('u1')).convert('RGBA');im.putalpha(al);write_dds(im,Path(o)/f);return v,n,'%.2f %s'%(kept,'rebuilt' if k else 'tones')
if __name__=='__main__':
    i,o=sys.argv[1:3];Path(o).mkdir(exist_ok=True);N=sys.argv[3:] or open('deck/g.txt').read().split();have={R[n][4]+'.dds' for n in N}
    for f in os.listdir(i):
        if not sys.argv[3:] and f not in have:shutil.copyfile(f'{i}/{f}',f'{o}/{f}')
    with X(10) as p:
        for r in p.map(one,[(n,i,o) for n in N]):
            if r:print('%.1f %s %s'%r,flush=True)
