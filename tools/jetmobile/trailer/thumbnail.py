import os
os.environ['Z'] = '2.16'; os.environ['LAYERS'] = 'L4k'
import opening as o
from PIL import Image, ImageDraw, ImageFont, ImageFilter
W, H = 3840, 2160
f = Image.new('RGBA', (W, H), (0, 0, 0, 255))
town = o.TOWN.resize((W, int(W / o.W * o.H)), Image.LANCZOS)          # 3840 x 2400
f.alpha_composite(town, (0, -150))
# a fireball on the road behind him
bl = Image.new('RGBA', (o.W, o.H))
o.bang(bl, 0.22, 0.0, (o.z(420), o.z(590)), True)
f.alpha_composite(bl.resize((W, int(W / o.W * o.H)), Image.LANCZOS), (-300, -230))
# the float, big, coming at you
car = o.CARS['up']
s = 1.55
car = car.resize((int(car.width * s), int(car.height * s)), Image.LANCZOS)
f.alpha_composite(car, (-1350, -1080))
# the logo across the top
logo = o.LOGO.crop(o.LOGO.getbbox())
lw = 3500
logo = logo.resize((lw, int(logo.height * lw / logo.width)), Image.LANCZOS)
sh = Image.new('RGBA', (W, H)); sh.alpha_composite(logo, ((W - lw) // 2 + 20, 70))
f.alpha_composite(sh.filter(ImageFilter.GaussianBlur(30)))
f.alpha_composite(logo, ((W - lw) // 2, 40))
# OFFICIAL TRAILER, green phosphor, bottom left
F = ImageFont.truetype(o.MONO, 170)
d = ImageDraw.Draw(f)
d.rectangle((110, 1660, 1930, 2080), fill=(4, 18, 8, 235), outline=o.GREEN + (255,), width=12)
o.W, o.H = W, H
o.glow_text(f, (180, 1700), 'TRAILER', F, cursor=True)
d.text((190, 2030), 'COMING SOON TO GS/OS 64', font=ImageFont.truetype(o.MONO, 72), fill=(248, 236, 208, 255), anchor='ls')
f = f.convert('RGB')
f.save('thumb_4k.png')
f.resize((1280, 720), Image.LANCZOS).save('/mnt/user-data/outputs/Jetmobile thumbnail.jpg', quality=92)
f.resize((1280, 720), Image.LANCZOS).save('thumb_prev.png')
