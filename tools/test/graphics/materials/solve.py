import pickle,re,zlib,itertools,struct,sys,subprocess
from multiprocessing import Pool
from pp import pre
S=pickle.load(open('shaders.pkl','rb'))
def section(n):
    d=open(f'out/{n}.bin','rb').read(); r={}
    for k in (b'PixelShader',b'VertexShader'):
        i=d.find(k)+len(k)
        for o in range(i,i+12):  # length-prefixed string
            l=struct.unpack_from('>I',d,o)[0]
            if 300<l<40000 and o+4+l<=len(d) and d[o+4:o+4+l].rstrip(b'\0').strip().endswith(b'}') : r[k]=d[o+4:o+4+l].decode('latin1').rstrip('\0'); break
    return r
SRC={n:section(n) for n in('Generic','GenericAlpha','GenericVertexPaint','Blend','BlendAlpha')}
def h(t,z): return zlib.crc32(t.encode('latin1')+(b'\0' if z else b''))
def strs(b): return set(x.decode() for x in re.findall(rb'[A-Za-z_][A-Za-z0-9_]{3,}',b))
def cand(b):
    n=strs(b); fx=set(['AKXBOX360']); opt=[]; uv=[]
    blend=any(x.endswith('_A') or x.endswith('_B') for x in n) or 'BlendMaskTexture' in n
    if 'gShadowMap0' in n: fx.add('ReceiveShadows')
    if 'SSAOTexture' in n: fx.add('SSAO')
    if 'gFogColor' in n: fx.add('Fog')
    if 'gDepthFogColor' in n: fx.add('DepthFog')
    if 'gDynamicLightCount' in n: fx.add('DynamicLighting')
    for s in (('_A','_B') if blend else ('',)):
        if blend:
            if any(x.endswith(s) for x in n): fx.add('Material'+s)
            else: opt.append('Material'+s)
        for c,f in(('DiffuseTexture','DiffuseMapping'),('DetailTexture','DetailMapping'),('DecalTexture','DecalMapping'),('NormalTexture','NormalMapping'),('GlossTexture','GlossMapping'),('SpecularPower','Specular'),('RimLightingPower','RimLighting'),('EnvironmentTexture','EnvironmentMapping'),('EmissiveAmount','Emissive'),('EmissiveMaskTexture','EmissiveMask')):
            if c+s in n:
                fx.add(f+s)
                if f in('DiffuseMapping','DetailMapping','DecalMapping','GlossMapping','EmissiveMask','NormalMapping'): uv.append(f.replace('Mapping','')+'UvSet'+s)
                if f=='Emissive': opt.append('EmissiveUseDiffuseAlpha'+s)
            elif f=='GlossMapping': opt.append(f+s)
        if 'NormalTexture'+s in n and not any(o.startswith('NormalFlip') for o in opt): opt+=['NormalFlipX','NormalFlipY']
    if blend: opt.append('VertexPaint')
    if 'BlendMaskTexture' in n: fx.add('BlendMask'); uv.append('BlendMaskUvSet')
    names=(['Blend','BlendAlpha'] if blend else ['GenericAlpha'] if 'DiffuseAlpha' in n else ['Generic','GenericVertexPaint'])
    return fx,opt,uv,names
def solve(a):
    k,b=a; fx,opt,uv,names=cand(b); free=[('d',o) for o in opt]+[('u',u) for u in uv]
    for r in range(0,min(len(free),7)+1):
        for c in itertools.combinations(free,r):
            on={x[1] for x in c}
            for nm in names:
                D={f:'' for f in fx}; D.update({o:'' for o in opt if o in on})
                for u in uv: D[u]='mTexCoord01.zw' if u in on else 'mTexCoord01.xy'
                t=pre(SRC[nm][b'PixelShader'],D)
                for z in(0,1):
                    if h(t,z)==k[1]: return k,nm,D,z
    return k,None,(sorted(fx),opt,uv,names),0
if __name__=='__main__':
    P=[(k,v[0]) for k,v in S.items() if k[0]==0]
    if len(sys.argv)>1: P=P[:int(sys.argv[1])]
    with Pool() as p: R=p.map(solve,P,chunksize=1)
    ok=[r for r in R if r[1]]; print(len(ok),'of',len(R),{r[3] for r in ok})
    for r in R:
        if not r[1]: print(hex(r[0][1]),r[2],list(S[r[0]][1])[:2]); 
    pickle.dump(R,open('solved.pkl','wb'))
