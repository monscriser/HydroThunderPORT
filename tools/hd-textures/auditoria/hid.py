import sys; sys.path[:0]=['.','auditoria']
from cand import *
L=[l.split('\t')[0] for l in Path('auditoria/v2.choice').read_text().splitlines() if l]
for n in L:
    r=J[n]
    if r[1]=='dxn': continue
    o=np.asarray(orig(n,r[1],r[4]).convert('RGBA'),np.float32); z=o[...,3]==0
    if z.mean()<.002: continue
    w=o[...,3:]/255; h=hd(r[1],r[4],'pack-v2').convert('RGBA'); import q; b=q.down(np.asarray(h,np.float32),o.shape[1::-1]); d=abs(b-o)[...,:3].mean(2)
    print(n.strip(),r[1],'alpha0 %.2f'%z.mean(),'mid-alpha %.2f'%((o[...,3]>0)&(o[...,3]<255)).mean(),'hidden rgb',o[z][:,:3].mean(0).round(),'sd',o[z][:,:3].std(0).round(),'visible diff %.1f'%d[o[...,3]>200].mean() if (o[...,3]>200).any() else '', 'alpha diff %.1f'%abs(b-o)[...,3].mean())
