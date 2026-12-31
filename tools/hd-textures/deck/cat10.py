"""cat10.py: contact sheets of every colour texture of the pack, full picture, to look for letters."""
import sys,re;sys.path[:0]=['.','auditoria','deck']
from redraw import *
from pairs import flat
seen=set();L=[]
for n,r in sorted(R.items()):
    if r[1]=='dxn' or r[4] in seen or re.search(r'(_s|_S|_spec|_n|_e)$',n) or not os.path.exists(f'pack-v2/{r[4]}.dds'):continue
    seen.add(r[4]);L.append(n)
g=lambda n:0 if n.startswith('UI/') else 1 if 'Boats/' in n else 3 if re.search('Ground|Nature|Pfx|Fabric|Water|Sky|Foliage',n) else 2
L.sort(key=lambda n:(g(n),n));C=300;K=6;V=6
open('deck/tmp10/cat.txt','w').write('\n'.join(f'{i//(K*V)} {n} {R[n][2]}x{R[n][3]}' for i,n in enumerate(L)))
for s in range(0,len(L),K*V):
    o=Image.new('RGB',(K*C,V*(C//1)));D=ImageDraw.Draw(o)
    for i,n in enumerate(L[s:s+K*V]):
        q=flat(hd(R[n][1],R[n][4],'pack-v2'));q.thumbnail((C-4,C-14));x,y=i%K*C,i//K*C;o.paste(q,(x,y+12));D.text((x,y),n[-46:],fill='yellow')
    o.save(f'deck/tmp10/cat{s//(K*V):02d}.png')
print(len(L))
