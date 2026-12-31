"""dup.py <count|link> <root>... : identical files over 1 MB become one file with several names (NTFS hard links). Nothing is lost."""
import sys,os,collections,hashlib
mode,roots=sys.argv[1],sys.argv[2:]; g=collections.defaultdict(list); tot=0; seen=set()
def isj(p):
    try: os.readlink(p); return True
    except (OSError,ValueError): return False
for r in roots:
    for d,ds,fs in os.walk(r):
        ds[:]=[x for x in ds if not isj(os.path.join(d,x)) and not x.endswith('.movida')]
        for f in fs:
            p=os.path.join(d,f)
            try: s=os.stat(p)
            except OSError: continue
            if s.st_ino in seen: continue
            seen.add(s.st_ino); tot+=s.st_size
            # only what the game never writes: archives, sound, video, programs, pictures, the HD pack
            if s.st_size>1<<20 and f.lower().endswith(('.apf','.fsb','.wmv','.dll','.exe','.xex','.dds','.so','.ttf','.png')): g[s.st_dev,s.st_size,f.lower() if not f.endswith('.dds') else ''].append(p)
def h(p):
    x=hashlib.sha256()
    with open(p,'rb') as s:
        while b:=s.read(1<<24): x.update(b)
    return x.digest()
sv=n=0
for k,v in g.items():
    if len(v)<2: continue
    if mode=='count': sv+=k[1]*(len(v)-1); n+=len(v)-1; continue
    by=collections.defaultdict(list); [by[h(p)].append(p) for p in v]
    for w in by.values():
        for i in range(1,len(w)):
            t=w[i]+'.lnk~'
            try: os.link(w[0],t); os.replace(t,w[i]); sv+=k[1]; n+=1
            except OSError as e:
                if os.path.exists(t): os.remove(t)
                print('mantido',w[i],e)
print(mode,'total %.1f GB'%(tot/2**30),'repetido %.1f GB em %d arquivos'%(sv/2**30,n))
