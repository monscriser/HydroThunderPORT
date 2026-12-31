"""HD pack from the dumped textures with the installed Upscayl (local, nothing leaves the PC).
hd.py test | hd.py build <list> <pack>      list: one texture index (list.txt order) per line"""
import subprocess,sys,shutil,os
from pathlib import Path
from multiprocessing import Pool
import numpy as np
from PIL import Image,ImageFilter,ImageDraw
from ampliar import write_dds
UP=Path(r'C:\Program Files\Upscayl\resources'); B=16; F=Path('list.txt').read_text().split()
def wrap(im):
    w=Image.new('RGB',(im.width+2*B,im.height+2*B))
    for x in(-1,0,1):
        for y in(-1,0,1): w.paste(im,(B+x*im.width,B+y*im.height))
    return w
def run(folder,out,model):
    out.mkdir(parents=True,exist_ok=True)
    subprocess.run([UP/'bin/upscayl-bin.exe','-i',folder,'-o',out,'-s','4','-f','png','-m',UP/'models','-n',model],check=True,capture_output=True)
def lock(small,big):
    """The game's own tones: what the rebuilt picture, back at the game's size, has too much or too little is put back."""
    a=np.asarray(small.filter(ImageFilter.GaussianBlur(1)),np.float32); b=np.asarray(big.resize(small.size,Image.BOX).filter(ImageFilter.GaussianBlur(1)),np.float32); d=a-b
    o=np.asarray(big,np.float32).copy()
    for c in range(3): o[...,c]+=np.asarray(Image.fromarray(d[...,c]).resize(big.size,Image.BICUBIC))
    return Image.fromarray(np.clip(o+.5,0,255).astype('u1'))
def crop(p): im=Image.open(p).convert('RGB'); return im.crop((B*4,B*4,im.width-B*4,im.height-B*4))
def finish(a):
    f,tmp,pack=a; t=Path(tmp); src=Image.open('dump/'+f).convert('RGBA'); rgb=src.convert('RGB'); s=f[:-4]
    out=lock(rgb,crop(t/'out'/f'{s}.png')); al=src.getchannel('A')
    if (t/'out'/f'{s}__a.png').exists(): g=al.convert('RGB'); A=lock(g,crop(t/'out'/f'{s}__a.png')).convert('L')
    else: A=Image.new('L',out.size,255)
    out.putalpha(A); m=max(out.size); cap=4096 if max(src.size)>=2048 else 2048
    if m>cap: z=tuple(v*cap//m//4*4 for v in out.size); out=Image.merge('RGBA',[c.resize(z,Image.LANCZOS) for c in out.split()])
    write_dds(out,Path(pack)/f); return f,src.size,out.size
def build(names,pack,model='high-fidelity-4x'):
    tmp=Path('tmp-'+Path(pack).name); (tmp/'in').mkdir(parents=True,exist_ok=True); Path(pack).mkdir(exist_ok=True)
    for f in names:
        im=Image.open('dump/'+f).convert('RGBA'); wrap(im.convert('RGB')).save(tmp/'in'/(f[:-4]+'.png')); al=im.getchannel('A')
        if not(sum(al.histogram()[:255])<.005*im.width*im.height): wrap(al.convert('RGB')).save(tmp/'in'/(f[:-4]+'__a.png'))
    run(tmp/'in',tmp/'out',model)
    with Pool(10) as p:
        for r in p.imap_unordered(finish,[(f,str(tmp),pack) for f in names]): print(*r,flush=True)
if __name__=='__main__':
    if sys.argv[1]=='test':
        T=[F[i] for i in(82,45,77,25,91)]; i=Path('test/in'); i.mkdir(parents=True,exist_ok=True)
        for f in T: wrap(Image.open('dump/'+f).convert('RGB')).save(i/(f[:-4]+'.png'))
        M=['high-fidelity-4x','ultrasharp-4x','remacri-4x','upscayl-standard-4x']
        for m in M: run(i,Path('test')/m,m)
        sh=Image.new('RGB',(5*380,5*380))
        for r,f in enumerate(T):
            im=Image.open('dump/'+f).convert('RGB'); x,y=im.width//3,im.height//3; n=95
            cs=[('game',im.crop((x,y,x+n,y+n)).resize((380,380),Image.BICUBIC))]+[(m,lock(im,crop(Path('test')/m/(f[:-4]+'.png'))).crop((x*4,y*4,(x+n)*4,(y+n)*4))) for m in M]
            for c,(t,p) in enumerate(cs): ImageDraw.Draw(p).text((5,5),t,fill='yellow'); sh.paste(p,(c*380,r*380))
        sh.save('test.png')
    else: build([F[int(x)] for x in Path(sys.argv[2]).read_text().split()],sys.argv[3])
