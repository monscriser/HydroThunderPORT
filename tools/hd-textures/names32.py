"""Names of the 32-bit archive textures, as the renderer makes them -> all32.csv; how many the dump confirms."""
import struct,csv,os; from pathlib import Path; import numpy as np, xxhash; from raw32 import tiled32
D={f[:-4] for f in os.listdir('dump32') if '_argb' in f}; rows=[]
for p in sorted(Path('raw/AkTextureAsset').rglob('*')):
    if not p.is_file(): continue
    d=p.read_bytes(); w,h,l,fmt,_=struct.unpack('>5I',d[:20])
    if fmt!=0x18280186: continue
    b=np.frombuffer(d,'u1',(len(d)-20)//4*4,20).reshape(-1,4)
    if min(w,h)<=16 and l>1: W=max(32,w); H=max(32,h); a=b[:W*H][tiled32(W,H)].reshape(H,W,4)[:h,16:16+w]
    else: a=b[tiled32(w,h)].reshape(h,w,4)
    a=a[:,:,::-1].copy(); n=f'{xxhash.xxh3_64_hexdigest(a.tobytes())}_{w}x{h}_argb'; rows.append((p.relative_to('raw/AkTextureAsset').as_posix(),w,h,l,n,int(n in D)))
csv.writer(open('all32.csv','w',newline='')).writerows(rows)
m={r[4] for r in rows}; print(len(rows),'confirmed',sum(r[5] for r in rows),'dumped',len(D),'unknown',sorted(D-m)[:20])
