import sys;sys.path[:0]=['.','auditoria','deck']
from redraw import *
from pairs import flat
Z=[('Environments/City/Ad_billboard_beeritos',20,205),('Environments/City/Ad_billboard_metro',10,20),('Environments/City/Signs_neongeneric',10,10),('Environments/City/Signs_specific',20,15),('Environments/Stadium/Banners',5,60),('Environments/Stadium/Billboard_hydrob',10,20),('Environments/Stadium/Billboard_mouse',20,10),('Environments/Stadium/Billboard_uvmax',335,190),('Environments/Stadium/Billboard_vu',150,20),('Shared/Racing/Scoreboard',300,205),('Shared/Racing/sign_sideboards',530,0),('Shared/Racing/Sign_ad_trackside_d',10,0),('Shared/Signage/Warning_LED_failure',20,30),('Shared/Signage/Numbers',250,30),('Pack01/Environments/T01_Signs_specific',10,10),('Shared/Decals/numberSequence_d',20,0)]
o=Image.new('RGB',(4*480,len(Z)//2*200));
for i,(n,x,y) in enumerate(Z):
    r=R[n]
    for j,q in enumerate((flat(hd(r[1],r[4],'pack-v2')),flat(Image.open(f'deck/out9/{r[4]}.dds')))):
        if r[1]=='argb' and j:q=Image.merge('RGB',q.split()[::-1])
        a=orig(n,r[1],r[4]).size[0];z=q.width/a;o.paste(q.crop((int(x*z),int(y*z),int((x+115)*z),int((y+48)*z))).resize((478,198),Image.LANCZOS),((i%2*2+j)*480,i//2*200))
o.save('deck/z.png')
