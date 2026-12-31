import sys; sys.path[:0]=['.','auditoria']
from cand import *; import shutil
if __name__=='__main__':
    L=[l.split('\t') for l in Path('auditoria/v2.choice').read_text().splitlines() if l]; R=[(n,m) for n,m in L if J[n][1]=='bc3']
    for m in M:
        for n,_ in R:
            x=C/m/(J[n][4]+'.png')
            if x.exists(): (C/'_old'/m).mkdir(parents=True,exist_ok=True); shutil.move(x,C/'_old'/m/x.name)
    N_=[n for n,_ in R]; make(N_); csheet(N_,'auditoria/redo.png')
    import q
    for n in N_:
        r=J[n]; o=np.asarray(orig(n,r[1],r[4]),np.float32); print(n,[tuple(round(float(v),1) for v in (abs(d-o)[...,:3].mean(),abs(d-o)[...,3].mean())) for m in M for d in [q.down(np.asarray(Image.open(C/m/(r[4]+'.png')),np.float32),o.shape[1::-1])]])
    Path('auditoria/redo.choice').write_text('\n'.join(n+'\t'+m for n,m in R))
