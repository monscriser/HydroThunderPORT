# merge_pipelines.py <output> [--effects <enhanced-shaders.bin>] <5841096A.pipelines>...: the list the 2.0 package brings (app/src/ht_pipeline_seed.h), from the
# files the renderer kept in cache_<system>-native/native_x_renderer during play. Windows' and Linux's are the same format.
# --effects: of the port's own shaders (type 0x80) only those in that file stay; the others are of older versions, never drawn again.
import struct,sys,collections
def read(p):
    d=open(p,'rb').read(); m,v,ss,_=struct.unpack_from('<4I',d); pos=16; out=[]; assert m==0x53504E58,p
    while pos<len(d):
        t=d[pos:pos+1]; s=pos; pos+=1
        if t==b'S': ty,dw,h=struct.unpack_from('<BIQ',d,pos); pos+=13+dw*4; k=(t,ty,h)
        elif t==b'T': k=(t,d[pos:pos+17]); pos+=17
        elif t==b'P': k=(t,d[pos:pos+32+ss]); pos+=32+ss
        else: raise SystemExit('bad tag')
        assert pos<=len(d); out.append((k,d[s:pos]))
    return (v,ss),out
SHADOW=0xFD2F6689022F7BA7  # the game's shadow map pixel shader
def shadow_twins(records):
    # Of each shadow map draw, the depth-only ones (native/nxr/src/shadow_depth.h): no color, and the pixel shader only where it cuts holes.
    for k,b in records:
        if k[0]!=b'P': continue
        vs,vm,ps,pm=struct.unpack_from('<4Q',b,1)
        if ps!=SHADOW or vm!=3: continue
        t=b'T'+b'\0'+struct.pack('<QQ',vs,0); state=bytearray(b[33:]); state[16:18]=b'\0\0'; state[26]=0; state[64:]=bytes(32)
        for r in(t,b'P'+struct.pack('<4Q',vs,0,0,0)+bytes(state),b'P'+struct.pack('<4Q',vs,vm,ps,pm)+bytes(state)): yield (r[:1],r[1:]),r
if __name__=='__main__':
    U={}; files=sys.argv[2:]; effects=None
    if files[0]=='--effects': effects=open(files[1],'rb').read(); files=files[2:]
    for p in files:
        h,R=read(p); n=0
        for k,b in R:
            if k not in U: U[k]=b; n+=1
        print(h,{x.decode():sum(k[0]==x for k,_ in R) for x in(b'S',b'T',b'P')},'new',n,p[-70:])
    for k,b in list(shadow_twins(list(U.items()))): U.setdefault(k,b)
    print('union',collections.Counter(k[0] for k in U),sum(map(len,U.values())))
    if effects is not None:
        old={k[2] for k,b in U.items() if k[0]==b'S' and k[1]&0x80 and b[14:] not in effects}
        of={b'S':lambda k,b:k[2],b'T':lambda k,b:struct.unpack_from('<Q',b,2)[0],b'P':lambda k,b:struct.unpack_from('<Q',b,17)[0]}
        U={k:b for k,b in U.items() if of[k[0]](k,b) not in old}
        print('without the older effects',collections.Counter(k[0] for k in U),sum(map(len,U.values())))
    order={b'S':0,b'T':1,b'P':2}
    open(sys.argv[1],'wb').write(struct.pack('<4I',0x53504E58,h[0],h[1],0)+b''.join(b for k,b in sorted(U.items(),key=lambda x:order[x[0][0]])))
