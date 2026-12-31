"""Whole game: all.csv -> pack/. Skips what is done; plan.csv says what each texture got and why."""
import csv,re,shutil
from hd import *
R=list(csv.reader(open('all.csv',newline='')))
SOFT=re.compile(r'Babylon_Tent_stripes|^(Test|Boat_proxy)/|^Pack01/Pfx/|^Pfx/(Flare|Gradient|Lig|CrcGrd|Star|SoftCloud|Shockwave|Sphere|Spotlight|SteetLight|Mall|Wind|RippleRing|Flashbulb|fire|FireTile|Rad|Snow|Rain)|Powerups/(Glow|Trigger)|_blend$|_Blend$|LavaBlend|LampGlow|SirenLightGlow|GrateShadow|Digital_mask|Alphas/Round|Skybox/Placeholder')
GRAIN=re.compile(r'Shared/(Brick|Concrete|Ground|Stone|Wood|Tile|Ice|Metal|Fabric|Architecture|Nature|Environment)/|^Grime/|Shared/Foliage/.*(bark|Trunk|Bamboo)|Asgard/(Mountain|Horse|Stone|Rune|Pillar|Post|RAnimal)|Boards|Props/Containers/Wood|Specific/C_(Temple|Mayan|Dock|Hut)|Area51/(Alien|Steel)|Babylon/')
DATA=re.compile(r'_(s|S|SPEC|dtl|detail|spec|s_\d+)(\.tga)?$|_(s)_0\d$')
NORMAL=re.compile(r'_(n|normal)$')
plan={}
for n,f in R:
    w,h=map(int,f.split('_')[1].split('x'))
    if NORMAL.search(n): k=None,'normal in DXT1: kept'
    elif SOFT.search(n): k=None,'soft effect, mask or licensed logo: kept'
    elif min(w,h)<16: k=None,'too small'
    elif DATA.search(n): k=('upscayl-standard-4x' if not GRAIN.search(n) else 'ultrasharp-4x',min(max(w,h)*2,1024)) if max(w,h)<1024 else (None,'data map already 1024')
    elif n.split('/')[-2:-1]==['Skybox'] : k='upscayl-standard-4x',min(max(w,h)*2,8192)
    else: k='ultrasharp-4x' if GRAIN.search(n) else 'upscayl-standard-4x',4096 if max(w,h)>=2048 else 2048
    if f not in plan or (plan[f][1] is None): plan[f]=(n,*k)
csv.writer(open('plan.csv','w',newline='')).writerows((f,*v) for f,v in plan.items())
def pad(im):
    """One bit cutouts keep black under what is cut away: carry the visible color over it, so the rebuilt rim has no dark line."""
    import numpy as np
    a=np.asarray(im).astype(np.float32); v=a[...,3]>127
    if v.all() or not v.any() or a[~v][:,:3].mean()>8: return im
    c=a[...,:3]*v[...,None]; w=v.astype(np.float32)
    for _ in range(24):
        if (w>0).all(): break
        s=sum(np.roll(c,d,(0,1)) for d in ((0,1),(0,-1),(1,0),(-1,0),(1,1),(1,-1),(-1,1),(-1,-1))); k=sum(np.roll(w,d,(0,1)) for d in ((0,1),(0,-1),(1,0),(-1,0),(1,1),(1,-1),(-1,1),(-1,-1)))
        new=(w==0)&(k>0); c[new]=s[new]/k[new][:,None]; w[new]=1
    rest=w==0; c[rest]=a[v][:,:3].mean(0); a[...,:3]=c
    return Image.fromarray(a.round().astype(np.uint8),'RGBA')
def fin(a):
    f,tmp,pack,cap=a; t=Path(tmp); src=Image.open('all/'+f).convert('RGBA'); src=pad(src) if 'bc1' in f else src; s=f[:-4]
    out=lock(src.convert('RGB'),crop(t/'out'/f'{s}.png')); q=t/'out'/f'{s}__a.png'; al=src.getchannel('A')
    A=lock(al.convert('RGB'),crop(q)).convert('L') if q.exists() else Image.new('L',out.size,255)
    out.putalpha(A); m=max(out.size)
    if m>cap: out=Image.merge('RGBA',[c.resize(tuple(max(4,v*cap//m//4*4) for v in out.size),Image.LANCZOS) for c in out.split()])
    x=Path(pack)/(f+'.part'); write_dds(out,x); x.replace(Path(pack)/f); return f
if __name__=='__main__':
    pack=Path('pack'); pack.mkdir(exist_ok=True); import time; t0=time.time(); dump={f for f in os.listdir('dump')}
    with Pool(8) as P:
        for m in ('ultrasharp-4x','upscayl-standard-4x'):
            todo=sorted((f for f,v in plan.items() if v[1]==m and not (pack/f).exists()),key=lambda f:f not in dump)
            for i in range(0,len(todo),32):
                b=todo[i:i+32]; tmp=Path('tmp-all'); shutil.rmtree(tmp,ignore_errors=True); (tmp/'in').mkdir(parents=True)
                for f in b:
                    im=Image.open('all/'+f).convert('RGBA'); im=pad(im) if 'bc1' in f else im; wrap(im.convert('RGB')).save(tmp/'in'/(f[:-4]+'.png')); al=im.getchannel('A'); z=sum(al.histogram()[:255])
                    if z>=.005*im.width*im.height: wrap(al.convert('RGB')).save(tmp/'in'/(f[:-4]+'__a.png'))
                run(tmp/'in',tmp/'out',m)
                for r in P.imap_unordered(fin,[(f,str(tmp),'pack',plan[f][2]) for f in b]): pass
                print(m,i+len(b),'/',len(todo),int(time.time()-t0),'s',flush=True)
    print('DONE',len(list(pack.glob('*.dds'))),flush=True)
