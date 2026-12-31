import sys; from ui32 import *; from PIL import ImageDraw
def cell(n,s,W,H):
    r=next(r for r in R if r[0].endswith(n)); o=src(r); b=Image.open('png32/'+r[0].replace('/','__')+'.png'); bg=lambda z,c:(lambda t:(t.paste(z,(0,0),z),t)[1])(Image.new('RGB',z.size,c))
    x0=min(max(0,int(o.width*s[0])-W//8),max(0,o.width-W//4)); y0=min(max(0,int(o.height*s[1])-H//8),max(0,o.height-H//4)); k=b.width//o.width
    A=bg(o,(70,80,110)).crop((x0,y0,x0+W//4,y0+H//4)).resize((W,H),Image.BICUBIC); C=bg(b,(70,80,110)).crop((x0*k,y0*k,(x0+W//4)*k,(y0+H//4)*k)).resize((W,H),Image.LANCZOS)
    t=Image.new('RGB',(W*2+6,H)); t.paste(A,(0,0)); t.paste(C,(W+6,0)); ImageDraw.Draw(t).text((3,3),n,fill='yellow'); return t
def sheet(L,W,H,cols,out='z.png'):
    s=Image.new('RGB',((W*2+14)*cols,-(-len(L)//cols)*(H+8)),'black')
    for i,(n,p) in enumerate(L): s.paste(cell(n,p,W,H),(i%cols*(W*2+14),i//cols*(H+8)))
    s.save(out)
if __name__=='__main__':
    sheet([('UI/Button_X',(.5,.5)),('UI/Button_Y',(.5,.5)),('UI/ButtonAccept',(.5,.5)),('UI/ButtonCancel',(.5,.5)),('UI/Button_LB',(.5,.5)),('UI/Button_RB',(.5,.5)),('UI/Button_LT',(.5,.5)),('UI/Button_RT',(.5,.5)),('UI/Button_Start',(.5,.5)),('UI/Button_Dpad',(.5,.5)),('UI/Button_Dpad_LR',(.5,.5)),('UI/Speaker_mute',(.5,.5)),('UI/HUD_MapDuck',(.5,.5)),('UI/StatsTickOn',(.5,.5)),('UI/Speaker_talk',(.5,.5)),('UI/Speaker_on',(.5,.5))],128,128,4,'z1.png')
    sheet([('UI/HUD_Speed_Back_Metric',(.5,.35)),('UI/HUD_Speed_Back_Imperial',(.7,.6)),('UI/HUD_Boost3x',(.5,.5)),('UI/HUD_MapFrame',(.3,.3)),('UI/LoadingAsgard',(.3,.4)),('UI/LoadingCity_2',(.5,.4)),('UI/LoadingBabylon_1',(.5,.4)),('UI/Award/Back',(.5,.3)),('UI/Difficulty/A',(.5,.5)),('UI/Menu_swooshes',(.4,.1)),('AtlantisSky',(.5,.6)),('P01T01_stormInterior',(.5,.5))],460,300,2,'z2.png')
