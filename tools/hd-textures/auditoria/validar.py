import os,struct,hashlib,collections,sys,re
R=sys.argv[1]  # <pack>
c=collections.Counter();h={};bad=[];tot=0;names=collections.Counter();big=0;fm=collections.Counter();ex=[]
for d,_,fs in os.walk(R):
    for f in fs:
        p=os.path.join(d,f);b=open(p,'rb').read();tot+=len(b);rel=os.path.relpath(p,R);c[(os.path.relpath(d,R).split(os.sep)[0],os.path.splitext(f)[1].lower())]+=1
        names[f.lower()]+=1;big=max(big,len(b));ex.append(rel)
        h.setdefault(hashlib.sha256(b).hexdigest(),[]).append(rel)
        if f.lower().endswith('.dds'):
            if b[:4]!=b'DDS ' or len(b)<128: bad.append((rel,'header'));continue
            H,W=struct.unpack_from('<II',b,12);m=max(1,struct.unpack_from('<I',b,28)[0]);cc=b[84:88];off=128;bs=None;layers=1
            if cc==b'DX10':
                dx,_,misc,arr,_=struct.unpack_from('<5I',b,128);off=148;fm['dx%d'%dx]+=1
                bs={71:8,72:8,74:16,75:16,77:16,78:16,80:8,81:8,83:16,84:16,95:16,98:16,99:16}.get(dx);layers=arr*(6 if misc&4 else 1);lin=4 if dx in(28,29,87,91) else None
            else:
                fm[cc]+=1;bs={b'DXT1':8,b'DXT3':16,b'DXT5':16,b'ATI1':8,b'ATI2':16,b'BC5U':16}.get(cc);lin=4 if cc==b'\0\0\0\0' else None
                if struct.unpack_from('<I',b,112)[0]&0x200: layers=6
            n=0
            for i in range(m):
                w,hh=max(1,W>>i),max(1,H>>i);n+=((w+3)//4)*((hh+3)//4)*bs if bs else w*hh*(lin or 0)
            if off+n*layers!=len(b): bad.append((rel,W,H,m,layers,cc,off+n*layers,len(b)))
            if re.search(rb'Monscriser|Users\\',b[:148]): bad.append((rel,'personal'))
print(dict(c),'total',tot,'max',big,fm);print('bad',len(bad),bad[:8]);print('dup content',sum(len(v)-1 for v in h.values()),'dup names',[k for k,v in names.items() if v>1][:5]);print(ex[:4],[e for e in ex if not e.endswith('.dds')][:10])
