"""apply.py <choice file: name<TAB>model> : pack-v2 = pack-full (hard links) + the chosen candidates"""
import sys; sys.path[:0]=['.','auditoria']
from cand import *; from ampliar import write_dds
V=Path('pack-v2')
def put(a):
    n,m=a; r=J[n]; f=r[4]; im=Image.open(C/m/(f+'.png')); x=V/(f+'.part')
    if r[1]=='dxn': N.write(np.asarray(im.convert('RGB'),np.float32)[...,:2],x)
    else:
        im=im.convert('RGBA')
        if r[1]=='argb': a,b,c,d=im.split(); im=Image.merge('RGBA',(c,b,a,d))
        write_dds(im,x)
    os.replace(x,V/(f+'.dds')); return n
if __name__=='__main__':
    V.mkdir(exist_ok=True)
    for f in os.listdir('pack-full'):
        if not (V/f).exists(): os.link('pack-full/'+f,V/f)
    L=[l.split('\t') for l in Path(sys.argv[1]).read_text().splitlines() if l]
    with Pool(8) as p: k=sum(1 for _ in p.imap_unordered(put,L))
    print(k,'written',len(os.listdir(V)),'files',sum(x.stat().st_size for x in V.iterdir()))
