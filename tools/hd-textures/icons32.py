"""The shoulder buttons and the pad, redrawn from their shapes: the upscaler garbled their letters and arrows (32 pixels)."""
from ui32 import *
from PIL import ImageFont
S=32
def shape(pts,r,grow=0):  # rounded polygon: grown or shrunk outline in texels
    m=Image.new('L',(32*S,32*S)); ImageDraw.Draw(m).polygon([(x*S,y*S) for x,y in pts],fill=255)
    k=lambda im,n,f:im.filter(f(int(n*S)//2*2+1)) if n>0 else im
    if r: m=m.filter(ImageFilter.GaussianBlur(r*S)).point(lambda v:255*(v>127))
    for _ in range(4): m=k(m,-grow/2,ImageFilter.MinFilter) if grow<0 else m
    return m
def button(name,pts,mirror,axis,line,text,box):
    r=next(r for r in R if r[0]=='UI/'+name); a=np.asarray(src(r))
    if mirror: pts=[(mirror-x,y) for x,y in pts]
    outer=shape(pts,.35); inner=shape(pts,.35,-1)
    g=a[:,line,0] if axis=='y' else a[line,:,0]; v=np.where(g>190)[0]; v=v[(v>v.min())&(v<v.max())]; t=(np.arange(32*S)+.5)/S-.5; ramp=np.interp(t,v,g[v].astype(float))
    grad=np.broadcast_to(ramp[:,None] if axis=='y' else ramp[None],(32*S,32*S)); im=np.where(np.asarray(inner)>127,grad,10).astype('u1')
    c=Image.fromarray(im.copy()); x0,y0,x1,y1=box; f=ImageFont.truetype('arialbd.ttf',1000); L=Image.new('L',(3000,1400)); ImageDraw.Draw(L).text((200,100),text,font=f,fill=255); L=L.crop(L.getbbox()).resize((int((x1-x0)*S),int((y1-y0)*S)),Image.LANCZOS)
    c.paste(128,(int(x0*S),int(y0*S)),L); o=Image.merge('RGBA',(c,c,c,outer)); return r,o
def pad(name,d,lr):
    r=next(r for r in R if r[0]=='UI/'+name); y,x=(np.mgrid[:32*S,:32*S]+.5)/S; cx,cy=16+d,15+d; ax,ay=abs(x-cx),abs(y-cy)
    cross=lambda a,b:((ax<a)&(ay<b))|((ax<b)&(ay<a)); g=94+78*np.clip(1-np.hypot(ax,ay)/11,0,1); im=np.where(cross(11,4),g,255)
    c=Image.fromarray(im.astype('u1')); D=ImageDraw.Draw(c)
    for s in (-1,1):
        t=[(0,s*10.2),(-3,s*6),(3,s*6)]; D.polygon([((cx+(p[1] if lr else p[0]))*S,(cy+(p[0] if lr else p[1]))*S) for p in t],fill=250)
    return r,Image.merge('RGBA',(c,c,c,Image.fromarray(cross(12,5).astype('u1')*255)))
LBs=[(3,12),(4.5,10.6),(23,6),(27,6),(28,7),(28,24),(27,25),(4,25),(3,24)]; LTs=[(14,6),(24,6),(25,7),(25,25),(24,26),(7,26),(7,21.4),(9.8,19),(12,16),(13,13),(13.3,8)]
def all_():
    yield button('Button_LB',LBs,0,'y',26,'LB',(9.5,13,22.8,21)); yield button('Button_RB',LBs,31,'y',5,'RB',(9,13,22,21))
    yield button('Button_LT',LTs,0,'x',24,'L',(16.6,13,22,21)); yield button('Button_RT',LTs,32,'x',24,'R',(10.6,13,17.3,21))
    yield pad('Button_Dpad',0,False); yield pad('Button_Dpad_LR',1,True)
if __name__=='__main__':
    for r,o in all_():
        # color kept under the transparent rim, so the smaller levels have no fringe
        o=Image.merge('RGBA',[c.resize((128,128),Image.BOX) for c in o.split()]); o.save('png32/'+r[0].replace('/','__')+'.png')
        b=o.split(); write_dds(Image.merge('RGBA',(b[2],b[1],b[0],b[3])),Path('pack32')/(r[4]+'.dds'))
    import sh32; sh32.sheet([('UI/'+n,(.5,.5)) for n in ('Button_LB','Button_RB','Button_LT','Button_RT','Button_Dpad','Button_Dpad_LR')],256,256,3)
    print(len(list(Path('pack32').iterdir())),'textures')
