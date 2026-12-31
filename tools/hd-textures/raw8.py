"""Minimaps (8 bits) and reflection cubes (DXT1) of the archives, decoded: png8/, pngcube/."""
import struct,io
from pathlib import Path
import numpy as np
from PIL import Image
from extrair import tiled
def tiled8(w,h):
    y,x=np.mgrid[:h,:w]; p=(w+31)&~31
    macro=((x>>5)+(y>>5)*(p>>5))<<7; micro=(x&7)+((y&0xE)<<2); off=macro+((micro&~0xF)<<1)+(micro&0xF)+((y&1)<<4)
    return (((off&~0x1FF)<<3)+((y&16)<<7)+((off&0x1C0)<<2)+(((((y&8)>>2)+(x>>3))&3)<<6)+(off&0x3F)).ravel()
def maps():
    for p in sorted(Path('raw/AkTextureAsset').rglob('*')):
        if p.is_file():
            d=p.read_bytes(); w,h,l,f,_=struct.unpack('>5I',d[:20])
            if f==0x28000102: yield p.relative_to('raw/AkTextureAsset').as_posix(),w,h,l,np.frombuffer(d,'u1',-1,20)[tiled8(w,h)].reshape(h,w)
def bc1(x,w,h):
    H=bytearray(128); struct.pack_into('<4s7I',H,0,b'DDS ',124,0x81007,h,w,len(x),0,1); struct.pack_into('<2I4s',H,76,32,4,b'DXT1'); struct.pack_into('<I',H,108,0x1000); return Image.open(io.BytesIO(bytes(H)+x)).convert('RGB')
def cubes():
    for p in sorted(Path('raw/AkCubeTextureAsset').rglob('*')):
        if p.is_file():
            d=p.read_bytes(); w,l,f,n,_=struct.unpack('>5I',d[:20]); b=np.frombuffer(d,'>u2',-1,len(d)-n if len(d)-n<=20 else 20).astype('<u2').reshape(-1,4); s=w*w//16; ix=tiled(w//4,w//4,8)
            yield p.relative_to('raw/AkCubeTextureAsset').as_posix(),w,l,len(b)*8,[b[i*s:][ix].tobytes() for i in range(6)]
if __name__=='__main__':
    M=list(maps()); s=Image.new('L',(1500,560))
    for i,(n,w,h,l,a) in enumerate(M): s.paste(Image.fromarray(a).resize((245,245),Image.BOX),(i%6*250,i//6*280)); print(n,w,h,len(np.unique(a)),round(float(((a>0)&(a<255)).mean()),4))
    s.save('z1.png')
    C=list(cubes()); t=Image.new('RGB',(6*100*2+20,12*104))
    for i,(n,w,l,z,F) in enumerate(C):
        for k,x in enumerate(F): t.paste(bc1(x,w,w).resize((100,100)),(i%2*620+k*100,i//2*104))
    t.save('z2.png'); print([c[0] for c in C])
