"""make_ui_fonts.py <folder with NotoSans{JP,KR,SC,TC}-VariableFont_wght.ttf>: writes ui/letters-<locale>.ttf, the letters the launcher needs
for Japanese, Korean and Chinese: only those of translations/port-<locale>.txt. Noto Sans, SIL Open Font License."""
import pathlib,sys
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
root=pathlib.Path(__file__).parent.parent.parent
for locale,name in {'ja-jp':'JP','ko-kr':'KR','zh-chs':'SC','zh-cht':'TC'}.items():
    text=(root/'translations'/f'port-{locale}.txt').read_text(encoding='utf-8')
    letters={ord(c) for c in text if ord(c)>=0x2000}|set(range(0x3000,0x3003))
    font=TTFont(pathlib.Path(sys.argv[1])/f'NotoSans{name}-VariableFont_wght.ttf')
    lost=letters-set(font.getBestCmap())
    o=subset.Options(); o.layout_features=[]; o.hinting=False; o.name_IDs=[0,1,2,13,14]; o.notdef_outline=True
    s=subset.Subsetter(o); s.populate(unicodes=letters); s.subset(font)
    font=instantiateVariableFont(font,{'wght':560})
    out=root/'ui'/f'letters-{locale}.ttf'; font.save(out)
    print(out.name,len(letters),'letters,',out.stat().st_size>>10,'KB, not in the font:',''.join(map(chr,sorted(lost))))
