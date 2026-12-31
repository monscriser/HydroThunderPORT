"""run10.py: boats10.auto over a list of names, 5 at a time. python run10.py list.txt [skip-existing]"""
from boats10 import *
from multiprocessing import Pool
def one(n):
    cv2.setNumThreads(2);r=R[n];p=OUT+'/'+r[4]+'.dds'
    if os.path.exists(p):return n+' there'
    try:
        a,M,_=auto(n,up=3 if int(game(n).shape[1])<=512 else 4);save10(a,n);return f'{n} {M.mean():.4f}'
    except Exception as e:return f'{n} FAILED {e!r}'
if __name__=='__main__':
    L=[l.strip() for l in open(sys.argv[1]) if l.strip()]
    with Pool(5) as p:
        for i,s in enumerate(p.imap(one,L)):print(i+1,len(L),s,flush=True)
