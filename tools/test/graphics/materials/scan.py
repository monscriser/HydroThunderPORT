import glob,re,struct,collections,pickle
S={}
for f in glob.glob('m/*')+glob.glob('d/*'):
    d=open(f,'rb').read(); name=f.split('~')[-1][:-4]
    for m in re.finditer(rb'\x10\x2a\x11([\x00\x01])',d):
        i=m.start(); h,l=struct.unpack_from('>II',d,i-8)
        if l>200000 or l<64 or i+l>len(d): print('odd',f,hex(i),l); continue
        k=(m.group(1)[0],h); b=d[i:i+l]
        if k in S and S[k][0]!=b: S[k][2]+=1
        S.setdefault(k,[b,set(),0])[1].add(name)
print(len(S),collections.Counter(k[0] for k in S),sum(v[2] for v in S.values()),'same hash other bytes')
pickle.dump(S,open('shaders.pkl','wb'))
def names(b): return tuple(sorted(set(re.findall(rb'[A-Za-z_][A-Za-z0-9_]{3,}',b[:3000]))&N))
E=open('out/Generic.bin','rb').read()+open('out/Blend.bin','rb').read()+open('out/BlendAlpha.bin','rb').read()
N=set(re.findall(rb'[A-Za-z_][A-Za-z0-9_]{3,}',E))
g=collections.Counter(names(v[0]) for k,v in S.items() if k[0]==0)
print(len(g)); 
for k,v in g.most_common(12): print(v,b' '.join(k).decode())
