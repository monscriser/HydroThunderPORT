"""Whole pack-v2 against the game, colour and alpha apart (nothing hidden by transparency)."""
import sys; sys.path[:0]=['.','auditoria']
from cand import *; import q
P={f[:-4] for f in os.listdir('pack-v2')}
def one(n):
    r=J[n]; o=np.asarray(orig(n,r[1],r[4]).convert('RGBA'),np.float32); b=q.down(np.asarray(hd(r[1],r[4],'pack-v2').convert('RGBA'),np.float32),o.shape[1::-1]); z=o[...,3]>0 if r[1] in('argb','bc1') else np.ones(o.shape[:2],bool)
    return n,r[1],round(float(abs(b[z][:,:3].mean(0)-o[z][:,:3].mean(0)).max()),1),round(float(abs(b-o)[z][:,:3].mean()),1),round(float(abs(b[...,3].mean()-o[...,3].mean())),1),round(float(abs(b-o)[...,3].mean()),1)
if __name__=='__main__':
    seen={}; [seen.setdefault(r[4],n) for n,r in J.items() if r[1]!='cube' and r[4] in P]
    with Pool(9) as p: X=p.map(one,seen.values(),4)
    print(len(X),'color mean>2',[x for x in X if x[2]>2 and x[1]!='dxn']); print('alpha mean>2',[x for x in X if x[4]>2]); print('worst colour',sorted([x for x in X if x[1]!='dxn'],key=lambda x:-x[3])[:10]); print('worst alpha',sorted(X,key=lambda x:-x[5])[:10])
