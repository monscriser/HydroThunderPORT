"""make_dlc_package.py <folder of the DLC, only read> <new file>: an unsigned test package (STFS, one hash table per group) with the
same names and bytes, for the import by package (issue 22). Only for tests on this PC: it holds the player's own DLC."""
import pathlib,struct,sys
src,out=pathlib.Path(sys.argv[1]),pathlib.Path(sys.argv[2]); assert not out.exists()
B,G,H=0x1000,170,0xB000
def place(b):  # where a data block is, after the hash tables
    n,base=b,G
    for _ in range(3):
        n+=(b+base)//base
        if b<base: break
        base*=G
    return H+n*B
def table(b):  # the level 0 hash table of a data block
    if b<G: return H
    n=b//G*(G+1)+b//(G*G)+1
    return H+(n+(1 if b>=G*G else 0))*B
entries,files=[],[]
def walk(d,parent):
    for p in sorted(d.iterdir()):
        entries.append((p,parent)); k=len(entries)-1
        if p.is_dir(): walk(p,k)
walk(src,0xFFFF)
blocks=-(-len(entries)//64); nxt=blocks; rows=[]; chain={i:(i+1 if i+1<blocks else 0xFFFFFF) for i in range(blocks)}
for p,parent in entries:
    size=0 if p.is_dir() else p.stat().st_size; n=-(-size//B); start=nxt if n else 0
    for i in range(n): chain[start+i]=start+i+1 if i+1<n else 0xFFFFFF
    nxt+=n; name=p.name.encode('ascii'); assert len(name)<=40
    rows.append(name.ljust(40,b'\0')+bytes([len(name)|(0x80 if p.is_dir() else 0x40)])+n.to_bytes(3,'little')*2+start.to_bytes(3,'little')+struct.pack('>HI',parent,size)+bytes(8))
    if n: files.append((p,start,n))
with open(out,'wb') as f:
    h=bytearray(H); h[0:4]=b'LIVE'
    struct.pack_into('>I',h,0x340,0xAD0E); struct.pack_into('>II',h,0x344,2,2); struct.pack_into('>I',h,0x360,0x5841096A)
    h[0x379]=0x24; h[0x37B]=1; struct.pack_into('<H',h,0x37C,blocks); h[0x37E:0x381]=(0).to_bytes(3,'little'); struct.pack_into('>II',h,0x395,nxt,0)
    f.write(h)
    d=b''.join(rows).ljust(blocks*B,b'\0')
    for i in range(blocks): f.seek(place(i)); f.write(d[i*B:(i+1)*B])
    for p,s,n in files:
        data=p.read_bytes()
        for i in range(n): f.seek(place(s+i)); f.write(data[i*B:(i+1)*B].ljust(B,b'\0'))
    for b,x in chain.items(): f.seek(table(b)+b%G*24+20); f.write(struct.pack('>I',0x80000000|x))
print(out,len(entries),'entries',nxt,'blocks')
