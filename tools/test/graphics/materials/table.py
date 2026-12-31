import pickle
R=pickle.load(open('solved.pkl','rb')); F=set()
for k,n,D,z in R:
    if n: F|={f if not D[f].endswith('zw') else f for f in D if f!='AKXBOX360' and not(f.endswith('UvSet') or 'UvSet_' in f)}|{f for f in D if 'UvSet' in f and D[f].endswith('zw')}
F=sorted(F); assert len(F)<=64; S=['Generic','GenericAlpha','GenericVertexPaint','Blend','BlendAlpha']
o='// Made by tools/test/graphics/materials_table.py: the pixel shaders of the game\'s models (CRC-32 of their text as its compiler\n// saw it), the file of the game with that text, and which of the features below were on. Each one checked by that CRC.\n'
o+='constexpr const char* kFeatures[] = {'+', '.join('"%s"'%f for f in F)+'};\n'
o+='struct Material { uint32_t crc; uint8_t source; uint64_t features; };\nconstexpr Material kMaterials[] = {\n'
rows=sorted((k[1],S.index(n),sum(1<<i for i,f in enumerate(F) if f in D and ('UvSet' not in f or D[f].endswith('zw')))) for k,n,D,z in R if n)
for i in range(0,len(rows),5): o+='    '+' '.join('{0x%08X, %d, 0x%XULL},'%r for r in rows[i:i+5])+'\n'
open('ht_fx_materials.inc','w').write(o+'};\n'); print(len(rows),len(F),F)
