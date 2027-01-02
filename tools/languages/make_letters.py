"""make_letters.py <Roboto-Medium.ttf> <Roboto-Bold.ttf> <folder with NotoSans{SC,JP,KR,TC}-VariableFont_wght.ttf>: writes ui/letters.bin, the letters the
fonts of the game do not have (Cyrillic, and what the menus need in Chinese, Japanese and Korean), as maps of distance like its own: 4 pixels of margin, 32 per pixel,
128 at the edge. ht_letters.h joins them to the font of the game in memory.
File: "HTL1", then for each letter: u8 font (0 Title, 1 UI, 2 UIBold), u8 group (0 Cyrillic and Latin with marks, 1 simplified Chinese, 2 Japanese, 3 Korean, 4 traditional Chinese), u8 width, u8 height,
u32 code, 5 floats (left, right, top, bottom, advance, in ems) and width*height bytes."""
import multiprocessing,pathlib,struct,sys
import numpy as np
from PIL import Image,ImageDraw,ImageFont
from scipy.ndimage import distance_transform_edt as edt
here=pathlib.Path(__file__).parent; root=here.parent.parent
medium,bold,chinese=sys.argv[1:4]
UP=8; PAD=4
CYR=''.join(map(chr,range(0x410,0x450)))+'ЁёІіЇїЄєҐґЎў«»–—№…'
# the letters with marks of the other languages: the fonts of the East do not have them, and the name of a boat may
CYR+=''.join(c for c in map(chr,range(0xC0,0x100)) if c not in '×÷')+'ĄąĆćĘęŁłŃńŚśŹźŻżĞğİıŞşŒœ¡¿'
def letters(locale):
    texts=''.join(p.read_text(encoding='utf-8') for n in ('game','reworked','port') if (p:=root/'translations'/f'{n}-{locale}.txt').exists())
    return ''.join(sorted({c for c in texts if ord(c)>=0x2000 and c!='\ufeff'}))
GROUPS=((1,'SC','zh-chs'),(2,'JP','ja-jp'),(3,'KR','ko-kr'),(4,'TC','zh-cht'))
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
def part(job):  # one font of the game with one group of letters
    k,group,name,locale=job; px,cap,squeeze,stem=FONTS[k]
    def put(ch,g):
        if not g: return b''
        v,box=g; h,w=v.shape; assert w<256 and h<256
        return struct.pack('<4BI5f',k,group,w,h,ord(ch),*box)+v.tobytes()
    if group==0:
        f=ImageFont.truetype(medium if k==1 else bold,round(px*UP*cap/.711))
        x0,_,x1,_=f.getmask('I',mode='1').getbbox(); own=(x1-x0)*squeeze/UP
        made=[put(ch,glyph(f,ch,px,squeeze,(stem-own)/2)) for ch in CYR]
    else:
        hp=46.
        f=ImageFont.truetype(f'{chinese}/NotoSans{name}-VariableFont_wght.ttf',round(hp*UP*.87)); f.set_variation_by_axes([500 if k==1 else 800])
        made=[put(ch,glyph(f,ch,hp,1.,0.)) for ch in letters(locale)]
    return b''.join(made),sum(map(bool,made))
if __name__=='__main__':
    with multiprocessing.Pool(6) as pool: parts=pool.map(part,[(k,*g) for k in range(len(FONTS)) for g in ((0,'',''),)+GROUPS],1)
    out=b'HTL1'+b''.join(p for p,_ in parts); (root/'ui'/'letters.bin').write_bytes(out); print(sum(n for _,n in parts),'letters,',len(out)>>10,'KB')
