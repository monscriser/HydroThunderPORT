"""Two-tone logo: redraw the outline as a smooth level curve of the original instead of an AI upscale."""
import shutil,numpy as np
from pathlib import Path
from PIL import Image,ImageFilter
from ampliar import write_dds
f='c64c98bd21156b28_128x128_bc1.dds'; Path('_wb-sm-ia').mkdir(exist_ok=True)
if not Path('_wb-sm-ia',f).exists(): shutil.copy('pack/'+f,'_wb-sm-ia/'+f)
g=Image.open('dump/'+f).convert('L'); size=Image.open('_wb-sm-ia/'+f).size
b=g.resize((2048,2048),Image.BICUBIC).filter(ImageFilter.GaussianBlur(14))
a=np.asarray(b,np.float32); a=np.clip((a-127.5)/10+.5,0,1)*255
o=Image.fromarray(a.astype('u1')).resize(size,Image.LANCZOS); o=Image.merge('RGBA',[o,o,o,Image.new('L',size,255)]); write_dds(o,Path('pack')/f)
