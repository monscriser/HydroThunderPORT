"""The normal maps the game keeps in DXT1 (x, y, z as RGB), by the same steps; written as BC7."""
import csv,subprocess,numpy as np
from pathlib import Path
from multiprocessing import Pool
from PIL import Image
from normals import B,UP,size,blur
from ampliar import write_dds
def fin(f):
    s=np.asarray(Image.open('all/'+f).convert('RGB'),np.float32)/127.5-1; h,w=s.shape[:2]; im=np.asarray(Image.open('tmp-n1/out/'+f[:-4]+'.png').convert('RGB'),np.float32)[B*4:-B*4,B*4:-B*4]/127.5-1
    m=max(w,h); t=m*2 if m>=512 else min(m*4,1024); wh=(w*t//m,h*t//m); L=np.linalg.norm(s,axis=2)
    big=size(im,wh,Image.BOX); big=big+size(blur(s)-blur(size(big,(w,h),Image.BOX)),wh,Image.BICUBIC)
    o=Image.fromarray(((big+1)*127.5+.5).clip(0,255).astype(np.uint8)).convert('RGBA'); write_dds(o,Path('nrm-pack')/f); return f,round(float(L.mean()),3),round(float(L.std()),3)
if __name__=='__main__':
    n=[r[0] for r in csv.reader(open('plan.csv')) if r[3].startswith('normal in DXT1')]
    for d in ('in','out'): Path('tmp-n1',d).mkdir(parents=True,exist_ok=True)
    for f in n: Image.fromarray(np.pad(np.asarray(Image.open('all/'+f).convert('RGB')),((B,B),(B,B),(0,0)),'wrap')).save('tmp-n1/in/'+f[:-4]+'.png')
    subprocess.run([UP/'bin/upscayl-bin.exe','-i','tmp-n1/in','-o','tmp-n1/out','-s','4','-f','png','-m',UP/'models','-n','high-fidelity-4x'],check=True,capture_output=True)
    with Pool(8) as p:
        for r in p.imap(fin,n): print(*r)
