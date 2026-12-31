# tracks.py <repository>: adds to table.py's ht_fx_materials.inc the game's microcode hash and the tracks (needs xxhash). After uses.py.
import pickle,re,struct,xxhash,sys
use,boats,byhash,TR=pickle.load(open('use.pkl','rb')); S=pickle.load(open('shaders.pkl','rb'))
p=sys.argv[1]+'/app/src/ht_fx_materials.inc'; s=open(p,encoding='utf8').read()
def micro(c):
    w=struct.unpack_from('>9I',c,0); st,n=struct.unpack_from('>II',c,w[6]); return c[w[1]+st:w[1]+st+n]
rows=re.findall(r'\{0x([0-9A-F]{8}), (\d), 0x([0-9A-F]+)ULL\}',s); assert len(rows)==408
out=[]; H=set()
for c,src,f in rows:
    c=int(c,16); h=xxhash.xxh3_64_intdigest(micro(S[(0,c)][0])); H.add(h)
    m=sum(1<<i for i,t in enumerate(TR) if c in use[t]) | (0x7ff if c in boats else 0)
    out.append('{0x%08X, %s, 0x%XULL, 0x%016XULL, 0x%03X},'%(c,src,int(f,16),h,m))
a=s.index('struct Material'); 
new=s[:a]+'''struct Material { uint32_t crc; uint8_t source; uint64_t features; uint64_t game; uint16_t tracks; };
// game: the hash of the game's own microcode (its renderer's name for it); tracks: which of these draw it.
constexpr const char* kTrackNames[] = {'''+', '.join('"%s"'%t for t in TR)+'''};
constexpr Material kMaterials[] = {
'''+''.join('    '+' '.join(out[i:i+3])+'\n' for i in range(0,len(out),3))+'};\n'
open(p,'w',encoding='utf8',newline='').write(new); print(len(out),'unique microcodes',len(H))
