# uses.py <repository>: which tracks draw each material, by following the names from <Track>Race. Run after scan.py, in the folder with
# m/ (Base.apf) and d/ (Pack01.apf) as pack_dump leaves them: the types Ak*ModelAsset, AkFluidsMesh, AkProject, AkTemplate, AkPfx, AkDB, AkLoadingSequence.
import glob,re,struct,collections,os,pickle,sys
A={}
for f in glob.glob('[md]/Ak*'):
    n=f.split('/',1)[1][:-4]; ty,_,rest=n.partition('~'); A.setdefault(rest.replace('~','/'),[]).append((ty,open(f,'rb').read()))
print(len(A),flush=True)
low={k.lower():k for k in A}
def refs(d): return {low[x] for s in re.findall(rb'[A-Za-z0-9_/ .]{4,}',d) for x in [s.decode().strip().lower().split('.')[0]] if x in low}
import functools
@functools.cache
def node(k):
    m=set(); r=set()
    for ty,d in A.get(k,[]):
        if 'Model' in ty or 'Fluids' in ty: m|=sh(d)
        elif 'Texture' not in ty and 'Mesh' not in ty and 'Animation' not in ty: r|=refs(d)
    return m,r
def sh(d):
    o=set()
    for m in re.finditer(rb'\x10\x2a\x11([\x00\x01])',d):
        h,l=struct.unpack_from('>II',d,m.start()-8)
        if 64<=l<=200000 and m.start()+l<=len(d) and m.group(1)==b'\0': o.add((h,d[m.start():m.start()+l]))
    return o
T='Area51 Asgard Babylon City Hydroelectric Sewers Stadium Tropical Pack01Track01 Pack01Track02 Pack01Track03'.split()
inc=open(sys.argv[1]+'/app/src/ht_fx_materials.inc').read()
M={int(x,16) for x in re.findall(r'\{0x([0-9A-F]{8}),',inc)}
use=collections.defaultdict(set); byhash={}
for t in T:
    seen={t+'Race'}; q=[t+'Race']; mats=set()
    while q:
        ms,rs=node(q.pop())
        for h,b in ms: mats.add(h); byhash[h]=b
        for r in rs-seen: seen.add(r); q.append(r)
    mats&=M; use[t]=mats; print(t,len(seen),'assets',len(mats),'materials', sorted(x for x in seen if 'Boats' in x)[:2])
boats=set()
for k,v in A.items():
    for ty,d in v:
        if k.startswith('Boats') or '/Boats' in k:
            for h,b in sh(d): boats.add(h); byhash[h]=b
print('boats',len(boats&M),'common',len(set.intersection(*use.values())),'none',len(M-set.union(*use.values())-boats))
pickle.dump((use,boats&M,byhash,T),open('use.pkl','wb'))
