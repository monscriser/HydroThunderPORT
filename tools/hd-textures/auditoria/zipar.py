import os,zipfile,hashlib,json
from concurrent.futures import ThreadPoolExecutor
import sys;R,O=sys.argv[1:]  # <pack> <new folder>
os.makedirs(O)
fs=sorted(os.listdir(R));N=3;parts=[[] for _ in range(N)];sz=[0]*N
for f in sorted(fs,key=lambda f:-os.path.getsize(os.path.join(R,f))):
    i=sz.index(min(sz));parts[i].append(f);sz[i]+=os.path.getsize(os.path.join(R,f))
def mk(i):
    n=f'HydroThunder-HD-Textures-parte{i+1}de{N}.zip';p=os.path.join(O,n)
    with zipfile.ZipFile(p,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
        for f in sorted(parts[i]):
            zi=zipfile.ZipInfo('hd_textures/'+f,(2026,12,26,0,0,0));zi.compress_type=zipfile.ZIP_DEFLATED;zi.external_attr=0o644<<16
            z.writestr(zi,open(os.path.join(R,f),'rb').read())
    with zipfile.ZipFile(p) as z:   # every byte again, against the source
        for f in parts[i]:
            assert z.read('hd_textures/'+f)==open(os.path.join(R,f),'rb').read(),f
    h=hashlib.sha256()
    with open(p,'rb') as s:
        while b:=s.read(1<<24):h.update(b)
    return h.hexdigest(),n,os.path.getsize(p),len(parts[i])
with ThreadPoolExecutor(N) as e:r=list(e.map(mk,range(N)))
open(os.path.join(O,'SHA256.txt'),'w',newline='\n').write(''.join(f'{a}  {b}\n' for a,b,_,_ in r))
print(r,sum(x[3] for x in r),'ok')
