"""Every texture of both archives read straight from the .apf (names may end in a space, which Windows file names cannot) ->
auditoria/jogo.csv: name,kind,w,h,renderer name,in pack; missing ones -> auditoria/orig/<name>.dds"""
import sys,glob,struct,zlib,csv,os,collections; sys.path.insert(0,'.')
import numpy as np,xxhash
from pathlib import Path
from apf import entries; from extrair import tiled; from raw32 import tiled32
K={0x52:('bc1',8,b'DXT1'),0x53:('bc2',16,b'DXT3'),0x54:('bc3',16,b'DXT5'),0x71:('dxn',16,b'ATI2')}
ap=['../e06-hz/f109/seed/game_data/Base.apf']+glob.glob('../e06-hz/f109/seed/user_data/*/*/*/Pack01/Pack01.apf')
pack={f[:-4] for f in os.listdir('pack-full')}; old=set(open('index.csv').read().split(',')); O=Path('auditoria/orig'); O.mkdir(exist_ok=True)
rows=[];cubes={r[0]:r[2] for r in csv.reader(open('cube.csv'))}
def unz(b,n):
    for w in (15,-15,31,47):
        try: r=zlib.decompress(b,w)
        except zlib.error: continue
        if len(r)==n: return r
    return None
for p in ap:
    d=open(p,'rb').read()
    for name,off,full,size,typ,crc,fl in entries(p):
        if typ not in (8,) and 'TextureAsset/' not in name: continue
        if name.startswith('Assets'): continue
        x=open('\\\\?\\'+os.path.abspath('raw')+'\\'+name.replace('/','\\'),'rb').read(); x=x if len(x)==full else None; n=name.split('/',1)[1]
        if x is None: rows.append((n,'UNREADABLE',0,0,'',0)); continue
        if name.startswith('AkCube'): c=cubes.get(n); rows.append((n,'cube',0,0,c or '',int(c in pack))); continue
        w,h,l,f,_=struct.unpack('>5I',x[:20]); k=K.get(f&0xff)
        if f==0x28000102: rows.append((n,'map8',w,h,'',0)); continue
        if not k:
            a=np.frombuffer(x,'u1',(len(x)-20)//4*4,20).reshape(-1,4); rows.append((n,'argb',w,h,'',0)); continue
        s=k[1]//2; a=np.frombuffer(x,'>u2',(len(x)-20)//2,20).astype('<u2'); a=a[:len(a)//s*s].reshape(-1,s); ix=tiled((w+3)//4,(h+3)//4,k[1])
        if ix.max()>=len(a): rows.append((n,k[0]+' SHORT',w,h,'',0)); continue
        y=a[ix].tobytes(); q=f'{xxhash.xxh3_64_hexdigest(y)}_{w}x{h}_{k[0]}'; rows.append((n,k[0],w,h,q,int(q in pack)))
        if q not in pack:
            H=bytearray(128); struct.pack_into('<4s7I',H,0,b'DDS ',124,0x81007,h,w,len(y),0,1); struct.pack_into('<2I4s',H,76,32,4,k[2]); struct.pack_into('<I',H,108,0x1000); (O/(q+'.dds')).write_bytes(bytes(H)+y)
A={r[0]:r[4] for r in csv.reader(open('all32.csv',newline=''))}
rows=[(n,k,w,h,A.get(n,''),int(A.get(n,'') in pack)) if k=='argb' else (n,k,w,h,q,i) for n,k,w,h,q,i in rows]
csv.writer(open('auditoria/jogo.csv','w',newline='')).writerows(rows)
print(len(rows),collections.Counter((r[1],r[5]) for r in rows))
kn={r[0] for r in csv.reader(open('index.csv',newline=''))}; print('never extracted before:',[(r[0],r[1],r[2],r[3],r[4][:8],r[5]) for r in rows if r[0] not in kn and r[1]!='cube'])
allq={r[4] for r in rows}; D={f[:-4] for d in('dump','dump32') for f in os.listdir(d)}; print('seen in game, not in archives',D-allq); print('pack not in archives',pack-allq)
