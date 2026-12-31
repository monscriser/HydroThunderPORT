# move_pipelines.py <old enhanced-shaders.bin> <new one> <5841096A.pipelines> <output> <new .bin output>: when only the text of the effects changes, the
# package's pipelines follow each material to its new program, with no play on the 11 tracks. Both files made in an empty cache, so in the same order.
import struct,sys
import xxhash
def read(p):
    d=open(p,'rb').read(); o=0; r=[]
    while o<len(d): k,n,_=struct.unpack_from('<3Q',d,o); r.append((k,d[o+24:o+24+n],d[o:o+24+n])); o+=24+n
    code={k:c for k,c,_ in r}; return r,code,[struct.unpack('<Q',c)[0] for _,c,_ in r if len(c)==8]
(ra,ca,a),(rb,cb,b)=read(sys.argv[1]),read(sys.argv[2]); assert len(a)==len(b)==len(set(a))==len(set(b))
other={k for k in ca if len(ca[k])!=8}-set(a)  # the water: its text must be the same in both
assert all(cb.get(k)==ca[k] for k in other)
used=set(b)|other
out=[x for x in rb if len(x[1])==8 or x[0] in used]; open(sys.argv[5],'wb').write(b''.join(x[2] for x in out))
d=open(sys.argv[3],'rb').read(); size=struct.unpack_from('<4I',d)[2]; pos=16; R=[]
while pos<len(d):
    s=pos; t=d[pos:pos+1]; pos+=1
    if t==b'S': pos+=13+struct.unpack_from('<I',d,pos+1)[0]*4
    elif t==b'T': pos+=17
    else: assert t==b'P'; pos+=32+size
    R.append(d[s:pos])
def program(x):  # ht_fx_shaders.h, TellRenderer: where the container keeps the microcode
    at=lambda i: struct.unpack_from('>I',x,i)[0]
    h=at(24); i=at(4)+at(h); return x[i:i+at(h+4)]
ca={k:program(c) for k,c in ca.items() if len(c)!=8}; cb={k:program(c) for k,c in cb.items() if len(c)!=8}
new={}  # old hash -> [(new hash, record)]
for r in R:
    if r[:1]!=b'S' or not r[1]&0x80: continue
    h=struct.unpack_from('<Q',r,6)[0]; u=r[14:]; assert xxhash.xxh3_64_intdigest(u)==h
    if any(ca[k]==u for k in other): continue
    to={}
    for x,y in zip(a,b):
        if ca[x]==u: v=cb[y]; g=xxhash.xxh3_64_intdigest(v); to[g]=b'S'+r[1:2]+struct.pack('<IQ',len(v)//4,g)+v
    assert to,hex(h); new[h]=to
done={}; at={b'T':10,b'P':17}
for r in R:
    t=r[:1]
    if t==b'S':
        h=struct.unpack_from('<Q',r,6)[0]; put=list(new[h].values()) if r[1]&0x80 and h in new else [r]
    else:
        i=at[t]; h=struct.unpack_from('<Q',r,i)[0]; put=[r[:i]+struct.pack('<Q',g)+r[i+8:] for g in new[h]] if h in new else [r]
    for x in put: done.setdefault(x)
open(sys.argv[4],'wb').write(d[:16]+b''.join(done))
print(len(a),'materials;',len(new),'programs moved to',sum(map(len,new.values())),'; records',len(R),'->',len(done))
