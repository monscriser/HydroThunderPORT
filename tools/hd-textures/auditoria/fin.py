import sys; sys.path[:0]=['.','auditoria']
import q; from cand import *
L=[l.split('\t')[0] for l in Path('auditoria/v2.choice').read_text().splitlines() if l]
def met(n):
    r=J[n]; o=np.asarray(orig(n,r[1],r[4]).convert('RGBA'),np.float32); N_=np.asarray(hd(r[1],r[4],'pack-v2').convert('RGBA'),np.float32)
    if r[1]=='dxn': o,N_=o[...,:2],N_[...,:2]
    U=q.up(o,N_.shape[1::-1]); B_=q.down(N_,o.shape[1::-1]); b=N_.shape[0]//int(r[3]); return n,N_.shape[1::-1],round(float(q.grad(N_)/max(q.grad(U),.05)),2),round(float(abs(B_.mean((0,1))-o.mean((0,1))).max()),2),round(float(abs(B_-o).mean()),2)
if __name__=='__main__':
    with Pool(8) as p: X=p.map(met,L)
    print('color>1.5',[x for x in X if x[3]>1.5]); print('diff',sorted(X,key=lambda x:-x[4])[:8]); print('gain',sorted(x[2] for x in X)[:10])
    sheet([(n,J[n][1],J[n][4]) for n in L],'auditoria/fin.png',120,8,'pack-v2')
