import sys;sys.path[:0]=['.','auditoria','deck']
from redraw import *
for n in sys.argv[1:]:
    if n not in R:print('?',n);continue
    im=trace(n);save(im,n,'deck/out9');print(n,orig(n,R[n][1],R[n][4]).size,im.size,flush=True)
