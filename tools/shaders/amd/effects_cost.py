# effects_cost.py <work folder> [name ...]: takes the pixel shaders of native/nxr/src/effects.h, compiles them and gives their cost on the
# chip of the ROG Ally (amd_cost.c). Run in WSL. Loops of a number known only in the game are counted as written there: K=V in SET.
import os, re, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__)); out = sys.argv[1]; only = sys.argv[2:]; os.makedirs(out, exist_ok=True)
text = open(os.path.join(here, '../../../native/nxr/src/effects.h'), encoding='utf-8').read()
raw = lambda s: ''.join(re.findall(r'R"\((.*?)\)"', s, re.S))
near = re.search(r'#define HT_FX_NEIGHBOURS(.*?\)")', text, re.S)
near = raw(near.group(1)) if near else ''
head = None; found = {}
for m in re.finditer(r'static constexpr const char\* (k\w+) = (R"\(.*?\)";)', text, re.S):
    name, body = m.group(1), m.group(2).replace('HT_FX_NEIGHBOURS', 'R"(' + near + ')"')
    if name == 'kHead': head = raw(body)
    else: found[name] = raw(body)
sets = dict(p.split('=', 1) for p in os.environ.get('SET', '').split(';') if p)
open(out + '/v.vert', 'w').write('#version 450\nvoid main() { gl_Position = vec4(vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0, 0.0, 1.0); }\n')
subprocess.check_call(['glslangValidator', '-V', '--quiet', out + '/v.vert', '-o', out + '/v.spv']); files = []
for name, body in found.items():
    if only and name not in only: continue
    for a, b in sets.items(): body = body.replace(a, b)
    open(f'{out}/{name}.frag', 'w').write(head + body)
    if subprocess.call(['glslangValidator', '-V', '--quiet', f'{out}/{name}.frag', '-o', f'{out}/{name}.spv']) == 0: files.append(f'{out}/{name}.spv')
if not os.path.exists(out + '/amd_cost'): subprocess.check_call(['gcc', here + '/amd_cost.c', '-o', out + '/amd_cost', '-lvulkan'])
env = dict(os.environ, RADV_FORCE_FAMILY='phoenix', VK_ICD_FILENAMES='/usr/share/vulkan/icd.d/radeon_icd.json')
sys.exit(subprocess.call([out + '/amd_cost', out + '/v.spv'] + files, env=env))
