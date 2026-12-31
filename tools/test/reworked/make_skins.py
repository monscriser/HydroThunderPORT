"""make_skins.py <boat.glb> <out.glb>: the same boat with a second skin (KHR_materials_variants) in the opposite colours."""
import json, struct, sys

data = open(sys.argv[1], 'rb').read()
size = struct.unpack_from('<I', data, 12)[0]
g = json.loads(data[20:20 + size])
count = len(g['materials'])
for m in json.loads(json.dumps(g['materials'])):
    p = m.setdefault('pbrMetallicRoughness', {})
    c = p.get('baseColorFactor', [1, 1, 1, 1])
    p['baseColorFactor'] = [1 - c[0], 1 - c[1], 1 - c[2], c[3]]
    m['name'] = m.get('name', '') + '_2'
    g['materials'].append(m)
for mesh in g['meshes']:
    for p in mesh['primitives']:
        if 'material' in p:
            k = p['material']
            p.setdefault('extensions', {})['KHR_materials_variants'] = {'mappings': [{'material': k, 'variants': [0]}, {'material': k + count, 'variants': [1]}]}
g.setdefault('extensions', {})['KHR_materials_variants'] = {'variants': [{'name': 'Day'}, {'name': 'Night'}]}
g['extensionsUsed'] = sorted({*g.get('extensionsUsed', []), 'KHR_materials_variants'})
text = json.dumps(g).encode()
text += b' ' * (-len(text) % 4)
rest = data[20 + size:]
open(sys.argv[2], 'wb').write(struct.pack('<4sII', b'glTF', 2, 20 + len(text) + len(rest)) + struct.pack('<I4s', len(text), b'JSON') + text + rest)
