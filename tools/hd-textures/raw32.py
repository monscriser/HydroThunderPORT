"""Archive textures in 32 bits (8_8_8_8) -> argb/<name>.png, and what each one is like (raw32.csv)."""
import struct,csv,math
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
def tiled32(w,h):
    y,x=np.mgrid[:h,:w]; p=(w+31)&~31
    macro=((x>>5)+(y>>5)*(p>>5))<<9; micro=((x&7)+((y&0xE)<<2))<<2
    off=macro+((micro&~0xF)<<1)+(micro&0xF)+((y&1)<<4)
    return ((((off&~0x1FF)<<3)+((y&16)<<7)+((off&0x1C0)<<2)+(((((y&8)>>2)+(x>>3))&3)<<6)+(off&0x3F))>>2).ravel()
if __name__=='__main__':
    o=Path('argb'); o.mkdir(exist_ok=True); rows=[]
    for p in sorted(Path('raw').rglob('*')):
        if not p.is_file() or 'Cube' in str(p): continue
        d=p.read_bytes(); w,h,l,fmt,n=struct.unpack('>5I',d[:20])
        if fmt!=0x18280186: 
            if fmt&0xff not in(0x52,0x53,0x54,0x71): print('other',p,w,h,l,hex(fmt))
            continue
        b=np.frombuffer(d,'u1',(len(d)-20)//4*4,20).reshape(-1,4); name=p.relative_to('raw/AkTextureAsset').as_posix()
        a=None; kind='linear'
        ix=tiled32(w,h); lin=b[:w*h].reshape(h,w,4)
        rough=lambda z:np.abs(np.diff(z.astype(int),axis=1)).mean()+np.abs(np.diff(z.astype(int),axis=0)).mean()
        a=lin
        if ix.max()<len(b):
            t=b[ix].reshape(h,w,4)
            if rough(t)<rough(lin): a,kind=t,'tiled'
        im=a[:,:,[1,2,3,0]]; Image.fromarray(im).save(o/(name.replace('/','__')+'.png'))
        rows.append((name,w,h,l,kind,len(np.unique(im[:,:,3])),round(rough(a),2),len(b)-w*h))
    csv.writer(open('raw32.csv','w',newline='')).writerows(rows); print(len(rows)); 
    for r in rows: print(*r)
