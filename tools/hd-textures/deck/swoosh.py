"""The ribbons of the menus: smooth again (the emblem stays the rebuilt one)."""
import sys;sys.path[:0]=['.','auditoria']
from pathlib import Path
import numpy as np,cv2
from PIL import Image
from pairs import orig,hd
from ampliar import write_dds
f='7da05ca1d06c8b60_1024x1024_argb';a=np.asarray(orig('UI/Menu_swooshes','argb',f)).astype(np.float32);b=np.asarray(hd('argb',f,'pack-v2')).astype(np.float32)
p=a.copy();p[...,:3]*=a[...,3:]/255
p=cv2.GaussianBlur(cv2.resize(p,(4096,4096),interpolation=cv2.INTER_CUBIC),(0,0),1.6).clip(0,255)
q=p.copy();q[...,:3]=np.where(p[...,3:]>.5,p[...,:3]*255/np.maximum(p[...,3:],.5),b[...,:3])
Y,X=np.mgrid[0:4096,0:4096]/4;m=np.hypot((X-343)/146,(Y-121)/55);m=np.clip((1.04-m)/.04,0,1)[...,None].astype(np.float32)
o=Image.fromarray((q*(1-m)+b*m+.5).clip(0,255).astype('u1'),'RGBA');o.save('deck/swoosh.png');r,g,bl,al=o.split()
Path(sys.argv[1]).mkdir(exist_ok=True);write_dds(Image.merge('RGBA',(bl,g,r,al)),Path(sys.argv[1])/(f+'.dds'))
