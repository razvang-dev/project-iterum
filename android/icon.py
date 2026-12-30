# Run inside android/: makes the app's icons from icon.png.
from PIL import Image,ImageDraw
im=Image.open('icon.png').convert('RGB');k0=(0,0,0)
P=[]
for n,k in dict(mdpi=1,hdpi=1.5,xhdpi=2,xxhdpi=3,xxxhdpi=4).items():
    s=round(108*k);w=round(82*k);f=Image.new('RGB',(s,s),k0);f.paste(im.resize((w,w),Image.LANCZOS),((s-w)//2,)*2);f.save(f'app/res/mipmap-{n}/ic_front.png')
    q=round(48*k);c0=im.width*(1-72/82)/2;b=im.crop((round(c0),round(c0),im.width-round(c0),im.height-round(c0))).resize((q*4,q*4),Image.LANCZOS);m=Image.new('L',(q*4,q*4),0);ImageDraw.Draw(m).rounded_rectangle((0,0,q*4-1,q*4-1),q*4*.22,fill=255)
    b=b.convert('RGBA');b.putalpha(m);b.resize((q,q),Image.LANCZOS).save(f'app/res/mipmap-{n}/ic_launcher.png')
v=f.crop((72,72,360,360));o=Image.new('RGB',(640,320),(90,110,130))
for i,r in enumerate((144,95)):
    m=Image.new('L',(1152,1152),0);ImageDraw.Draw(m).rounded_rectangle((0,0,1151,1151),r*4,fill=255);o.paste(v,(16+i*320,16),m.resize((288,288)))
o.save('icon_preview.png')
