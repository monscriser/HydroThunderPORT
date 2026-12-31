"""make_letters.py <Roboto-Medium.ttf> <Roboto-Bold.ttf> <NotoSansSC variable.ttf>: writes ui/letters.bin, the letters the
fonts of the game do not have (Cyrillic, simplified Chinese), as maps of distance like its own: 4 pixels of margin, 32 per pixel,
128 at the edge. ht_letters.h joins them to the font of the game in memory.
File: "HTL1", then for each letter: u8 font (0 Title, 1 UI, 2 UIBold), u8 group (0 Cyrillic, 1 Chinese), u8 width, u8 height,
u32 code, 5 floats (left, right, top, bottom, advance, in ems) and width*height bytes."""
import pathlib,struct,sys
import numpy as np
from PIL import Image,ImageDraw,ImageFont
from scipy.ndimage import distance_transform_edt as edt
here=pathlib.Path(__file__).parent; root=here.parent.parent
medium,bold,chinese=sys.argv[1:4]
UP=8; PAD=4
CYR=''.join(map(chr,range(0x410,0x450)))+'ЁёІіЇїЄєҐґЎў«»–—№…'
texts=''.join((root/'translations'/n).read_text(encoding='utf-8') for n in ('game-zh-chs.txt','reworked-zh-chs.txt','port-zh-chs.txt') if (root/'translations'/n).exists())
texts+=(here/'chinese-extra.txt').read_text(encoding='utf-8') if (here/'chinese-extra.txt').exists() else ''
HAN=''.join(sorted({c for c in texts if ord(c)>=0x2000 and c!='\ufeff'}))
# font of the game: pixels of an em, height of a capital, width and stem of its I (in ems)
FONTS=((58.06,.620,.90,8.0),(64.25,.565,.80,5.1),(59.13,.580,.82,7.9))
def glyph(font,ch,px,squeeze,grow,shift=0.):
    """px: pixels of the map for one em of the game; the font is already of the right size times UP."""
    x0,y0,x1,y1=font.getbbox(ch,anchor='ls'); adv=font.getlength(ch)*squeeze/UP/px+2*grow/px
    if x1<=x0 or y1<=y0: return None
    m=(PAD+2)*UP
    w0,h0=x1-x0+2,y1-y0+2
    im=Image.new('L',(w0,h0)); ImageDraw.Draw(im).text((1-x0,1-y0),ch,font=font,fill=255,anchor='ls')
    im=im.resize((max(1,round(w0*squeeze)),h0),Image.BILINEAR); left=(x0-1)*squeeze; top=y0-1
    # whole pixels of the map, on the grid of the origin
    L=int(np.floor(left/UP))-PAD-1; T=int(np.floor(top/UP))-PAD-1
    W=int(np.ceil((left+im.width)/UP))+PAD+1-L; H=int(np.ceil((top+im.height)/UP))+PAD+1-T
    big=np.zeros((H*UP,W*UP),bool); ox=round(left-L*UP); oy=round(top-T*UP)
    big[oy:oy+im.height,ox:ox+im.width]=np.asarray(im)>127
    d=(edt(big)-edt(~big))/UP
    d=d.reshape(H,UP,W,UP).mean((1,3))+grow
    v=np.clip(np.round(128+32*d),0,255).astype(np.uint8)
    ys,xs=np.nonzero(v); a,b,c,e=xs.min(),xs.max()+1,ys.min(),ys.max()+1; v=v[c:e,a:b]
    return v,((L+a)/px+grow/px,(L+b)/px+grow/px,(T+c)/px-shift,(T+e)/px-shift,adv)
out=bytearray(b'HTL1'); count=0
def put(k,group,ch,g):
    global count
    if not g: return
    v,box=g; h,w=v.shape; assert w<256 and h<256
    out.extend(struct.pack('<4BI5f',k,group,w,h,ord(ch),*box)); out.extend(v.tobytes()); count+=1
for k,(px,cap,squeeze,stem) in enumerate(FONTS):
    face=medium if k==1 else bold
    size=px*UP*cap/.711
    f=ImageFont.truetype(face,round(size))
    x0,_,x1,_=f.getmask('I',mode='1').getbbox(); own=(x1-x0)*squeeze/UP
    grow=(stem-own)/2; print('font',k,'stem',round(own,2),'->',stem)
    for ch in CYR: put(k,0,ch,glyph(f,ch,px,squeeze,grow))
    hp=46.; f=ImageFont.truetype(chinese,round(hp*UP*.87)); f.set_variation_by_axes([500 if k==1 else 800])
    for ch in HAN: put(k,1,ch,glyph(f,ch,hp,1.,0.))
(root/'ui'/'letters.bin').write_bytes(out); print(count,'letters,',len(HAN),'Chinese,',len(out)>>10,'KB')
