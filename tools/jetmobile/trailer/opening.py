#!/usr/bin/env python3
"""Jetmobile's opening, rendered as a trailer: a 1950s TV broadcast, cut to the
theme's bars (140 BPM). Built from the game's own title pictures (the SVGs in
disk/jetmobile/pictures, drawn 5 times over) plus the trailer's card, Hyper
Dairy and his float (assets.py). Ends on the title, with COMING SOON where
PRESS SPACE would be.

    python3 opening.py FIRST LAST     writes frames/NNNNN.png
"""
import math, os, random, sys
import numpy as np
import cv2
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageEnhance

Z = float(os.environ.get('Z', '1'))      # 1: 1600 by 1000; 2.16: 3456 by 2160 (4K)
LAYERS = os.environ.get('LAYERS', 'L')
W, H, FPS = round(1600 * Z), round(1000 * Z), 30
B = 60 / 140 * 4                       # one bar, in seconds
BAR = lambda n: n * B
END = BAR(32) + 4.2                    # the title holds after the music
FADE = 1.4
L = lambda n: Image.open(f'{LAYERS}/{n}.png').convert('RGBA')
z = lambda v: v * Z
TOWN, CAR, BUBBLE, LOGO, SHADE = L('title-town'), L('title-car'), L('title-bubble'), L('title-logo'), L('title-shade')
ARMS = {p: L(f'title-arm-{p}') for p in ('up', 'back', 'throw', 'down')}
CARD, HYPER, FLOAT = L('card'), L('hyper'), L('float')
VP = (z(800), z(505))                        # the road's vanishing point
MONO = '/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf'
ARCHIVO = '/usr/share/fonts/truetype/google-fonts/ofl/archivoblack/ArchivoBlack-Regular.ttf'
F_NARR = ImageFont.truetype(MONO, round(z(42)))
F_BIG = ImageFont.truetype(MONO, round(z(66)))
F_SOON = ImageFont.truetype(MONO, round(z(54)))
F_DED = ImageFont.truetype(MONO, round(z(24)))
GREEN = (109, 255, 138)
CREAM = (248, 236, 208)

# ---------------------------------------------------------------- timing
CAPTIONS = [
    (BAR(4) + .45, BAR(8) - .2, [(BAR(4) + .45, 'CASCADEVILLE. 5:59 AM.'), (BAR(5) + .3, 'THE TOWN IS ASLEEP.'), (BAR(6) + .3, 'THE COWS ARE NOT.')]),
    (BAR(8) + .2, BAR(10) + 1.2, [(BAR(8) + .2, 'ONE MAN STANDS BETWEEN THIS TOWN'), (BAR(9) + .2, 'AND A DRY BOWL OF WEET-A-BRIX.')]),
    (BAR(10) + 1.5, BAR(12) - .1, [(BAR(10) + 1.5, 'A LONER. A LEGEND.'), (BAR(11) + .3, 'LACTOSE TOLERANT.')]),
    (BAR(13) + .4, BAR(16) - .1, [(BAR(13) + .4, 'HE DRIVES A MILK FLOAT'), (BAR(14) + .3, 'WITH A JET ENGINE ON THE BACK.')]),
    (BAR(20) + .7, BAR(22) + 1.0, [(BAR(20) + .7, 'IN A TOWN WHERE HYPER DAIRY'), (BAR(21) + .4, 'MAKES THE RULES...')]),
    (BAR(22) + 1.3, BAR(24) - .1, [(BAR(22) + 1.3, '...ONE MILKMAN'), (BAR(23) + .3, 'DELIVERS HIS OWN.')]),
]
BIG_LINE = (BAR(24) + .5, BAR(28) - .05, 'THE MILK MUST GET THROUGH.')
CPS = 24                               # typing, letters a second
BIG_CPS = 19
SPRAY = BIG_LINE[0] + len(BIG_LINE[2]) / BIG_CPS + 1.2
SPRAY_FOR = .85
CUTS = [BAR(4), BAR(12), BAR(20), BAR(24)]
ARRIVE = (BAR(12), BAR(12) + 3.3)      # the float comes down the road
SHOUT = (BAR(14), BAR(16) - .2)        # his line, in the bubble
THROWS = [BAR(16) + .15, BAR(16) + 1.35, BAR(16) + 2.55]
BIG_THROW = BAR(18) + 1.0              # he stops, then one last big one
THROW_LEN = 1.05                       # back, throw, down, up
FLIGHT = .55
LANDS = [(z(330), z(640)), (z(470), z(548)), (z(250), z(735))]
BIG_LAND = (z(360), z(610))
HYPER_IN = BAR(20) + .15
LOGO_AT = BAR(28)
SOON_AT = BAR(29)

R = random.Random(4)
NOISE = [Image.fromarray(np.random.default_rng(i).integers(0, 255, (H // 2, W // 2), dtype=np.uint8)).resize((W, H)).convert('RGBA') for i in range(8)]


def ease_out(x): x = max(0, min(1, x)); return 1 - (1 - x) ** 3
def ease_in(x): x = max(0, min(1, x)); return x ** 3
def clamp(x, a=0, b=1): return max(a, min(b, x))


def scaled_about(img, s, centre, offset=(0, 0)):
    """A full-frame layer scaled by s about a point."""
    if abs(s - 1) < 1e-3 and offset == (0, 0):
        return img
    cx, cy = centre
    a, d = 1 / s, 1 / s
    c = cx - cx / s - offset[0] / s
    f = cy - cy / s - offset[1] / s
    return img.transform((W, H), Image.AFFINE, (a, 0, c, 0, d, f), resample=Image.BILINEAR)


def tint(img, mul, add=(0, 0, 0)):
    a = np.asarray(img).astype(np.float32)
    a[..., :3] = np.clip(a[..., :3] * np.array(mul) + np.array(add), 0, 255)
    return Image.fromarray(a.astype(np.uint8), 'RGBA')


# ---------------------------------------------------------------- CRT
def make_scan():
    s = Image.new('RGBA', (W, H))
    d = ImageDraw.Draw(s)
    step = max(2, round(z(4)))
    for y in range(0, H, step):
        d.line((0, y, W, y), fill=(0, 0, 0, 60), width=max(1, round(z(2))))
    yy, xx = np.mgrid[0:H, 0:W]
    r = np.sqrt(((xx - W / 2) / (W / 2)) ** 2 + ((yy - H / 2) / (H / 2)) ** 2)
    v = (np.clip((r - .75) / .6, 0, 1) ** 1.5 * 220).astype(np.uint8)
    s.alpha_composite(Image.fromarray(np.dstack([np.zeros_like(v)] * 3 + [v]), 'RGBA'))
    return s
SCAN = make_scan()


def static(frame, amount, k):
    if amount <= 0: return frame
    n = NOISE[k % len(NOISE)].copy()
    n.putalpha(int(255 * min(1, amount)))
    return Image.alpha_composite(frame, n)


def crt(frame, t, k):
    frame = static(frame, .035, k)
    frame = ImageEnhance.Brightness(frame).enhance(0.97 + 0.03 * math.sin(t * 50))
    return Image.alpha_composite(frame, SCAN)


# ---------------------------------------------------------------- words
def glow_text(f, xy, text, font, fill=GREEN, cursor=False, anchor='la'):
    d0 = ImageDraw.Draw(f)
    bb = d0.textbbox(xy, text if text else ' ', font=font, anchor=anchor)
    pad = int(z(40))
    x0, y0 = int(bb[0]) - pad, int(bb[1]) - pad
    lay = Image.new('RGBA', (int(bb[2] - bb[0]) + 2 * pad + int(font.size), int(bb[3] - bb[1]) + 2 * pad))
    d = ImageDraw.Draw(lay)
    d.text((xy[0] - x0, xy[1] - y0), text, font=font, fill=fill + (255,), anchor=anchor)
    if cursor:
        cb = d.textbbox((xy[0] - x0, xy[1] - y0), text if text else ' ', font=font, anchor=anchor)
        x = cb[2] + z(6) if text else cb[0]
        asc = font.getbbox('M')
        d.rectangle((x, cb[1], x + font.size * .55, cb[1] + (asc[3] - asc[1])), fill=fill + (255,))
    glow = lay.filter(ImageFilter.GaussianBlur(z(9)))
    f.alpha_composite(glow, (x0, y0))
    f.alpha_composite(glow, (x0, y0))
    f.alpha_composite(lay, (x0, y0))


def soft(f, shape, fill, blur, ellipse=True):
    """A soft glow: drawn and blurred at a quarter size, then laid on."""
    q = 4
    lay = Image.new('RGBA', (W // q, H // q))
    d = ImageDraw.Draw(lay)
    box_ = tuple(v / q for v in shape)
    (d.ellipse if ellipse else d.rectangle)(box_, fill=fill)
    lay = lay.filter(ImageFilter.GaussianBlur(blur / q)).resize((W, H), Image.BILINEAR)
    f.alpha_composite(lay)


def box(f, x0, y0, x1, y1):
    d = ImageDraw.Draw(f)
    d.rectangle((x0, y0, x1, y1), fill=(4, 18, 8, 215), outline=GREEN + (255,), width=max(2, round(z(4))))


def terminal(f, t, lines):
    box(f, z(190), z(770), z(1410), z(935))
    last = max(i for i, (st, _) in enumerate(lines) if st <= t)
    shown = lines[max(0, last - 1):last + 1]
    for j, (st, text) in enumerate(shown):
        n = min(len(text), int((t - st) * CPS))
        cur = (j == len(shown) - 1) and int(t * 2.5) % 2 == 0
        glow_text(f, (z(240), z(790 + j * 64)), text[:n], F_NARR, cursor=cur)


# ---------------------------------------------------------------- the graffiti
def make_graffiti():
    font = ImageFont.truetype(ARCHIVO, round(z(220)))
    cx, cy = W // 2 + z(60), z(850)
    t = Image.new('RGBA', (W, H))
    d = ImageDraw.Draw(t)
    d.text((cx, cy), 'BITCH!', font=font, fill=(255, 45, 122, 255), anchor='mm', stroke_width=round(z(14)), stroke_fill=(20, 6, 14, 255))
    hi = Image.new('RGBA', (W, H))
    ImageDraw.Draw(hi).text((cx - z(6), cy - z(10)), 'BITCH!', font=font, fill=(255, 160, 200, 120), anchor='mm')
    t.alpha_composite(hi)
    t = t.rotate(9, resample=Image.BICUBIC, center=(cx, cy))
    a = np.array(t)[:, :, 3]
    halo = Image.fromarray((np.array(t.filter(ImageFilter.GaussianBlur(z(12))))[:, :, 3] * .5).astype(np.uint8))
    out = Image.new('RGBA', (W, H), (255, 45, 122, 0))
    out.putalpha(halo)
    rng = np.random.default_rng(2)
    near = cv2.dilate(a, np.ones((int(z(51)) | 1, int(z(51)) | 1), np.uint8))
    ys, xs = np.nonzero((near > 0) & (a == 0))
    dd = ImageDraw.Draw(out)
    for i in rng.choice(len(xs), int(4000 * Z * Z), replace=False):
        r = rng.uniform(1, 3) * Z
        dd.ellipse((xs[i] - r, ys[i] - r, xs[i] + r, ys[i] + r), fill=(255, 45, 122, int(rng.uniform(90, 220))))
    out.alpha_composite(t)
    drips = []
    cols = np.nonzero(a.max(0) > 200)[0]
    for x in rng.choice(cols, 10, replace=False):
        ys_ = np.nonzero(a[:, x] > 200)[0]
        drips.append((int(x), int(ys_.max()) - z(6), z(rng.uniform(50, 140)), z(rng.uniform(5, 9))))
    return out, drips, cols.min(), cols.max()
GRAF, DRIPS, GX0, GX1 = make_graffiti()


def graffiti(frame, t):
    p = (t - SPRAY) / SPRAY_FOR
    if p <= 0: return
    edge = GX0 - z(30) + (GX1 - GX0 + z(60)) * min(1, p)
    xs = np.arange(W)
    mask = np.broadcast_to((np.clip((edge - xs) / z(22), 0, 1) * 255).astype(np.uint8)[None, :], (H, W))
    g = GRAF.copy()
    g.putalpha(Image.fromarray(np.minimum(np.array(GRAF)[:, :, 3], mask)))
    frame.alpha_composite(g)
    dd = ImageDraw.Draw(frame)
    for x, y, length, w in DRIPS:
        if x > edge: continue
        q = clamp((t - SPRAY - SPRAY_FOR * (x - GX0) / (GX1 - GX0 + 1) - .15) / 1.4)
        ln = length * (1 - (1 - q) ** 2)
        if ln > 1:
            dd.rounded_rectangle((x - w / 2, y, x + w / 2, y + ln), radius=w / 2, fill=(255, 45, 122, 255))
            dd.ellipse((x - w * .75, y + ln - w * .6, x + w * .75, y + ln + w * .9), fill=(255, 45, 122, 255))


# ---------------------------------------------------------------- bottles and bangs
def bottle_img(s, gold):
    b = Image.new('RGBA', (60, 140))
    d = ImageDraw.Draw(b)
    d.polygon([(14, 136), (14, 62), (22, 44), (22, 18), (38, 18), (38, 44), (46, 62), (46, 136)], fill=(246, 241, 230, 255), outline=(40, 34, 50, 255))
    d.rectangle((14, 128, 46, 136), fill=(40, 34, 50, 255))
    d.rectangle((20, 6, 40, 18), fill=(226, 179, 60, 255) if gold else (210, 60, 50, 255), outline=(40, 34, 50, 255), width=3)
    d.line((14, 62, 14, 136), fill=(40, 34, 50, 255), width=4)
    d.line((46, 62, 46, 136), fill=(40, 34, 50, 255), width=4)
    d.line((20, 70, 20, 120), fill=(255, 255, 255, 255), width=4)
    if s != 1:
        b = b.resize((max(2, int(60 * s)), max(2, int(140 * s))), Image.BILINEAR)
    return b
BOTTLE, GOLD_BOTTLE = bottle_img(.42 * Z, False), bottle_img(.62 * Z, True)


def recede(p, dt):
    """Things on the road behind slide back towards the horizon as he drives on."""
    k = math.exp(-.32 * max(0, dt))
    return (VP[0] + (p[0] - VP[0]) * k, VP[1] + (p[1] - VP[1]) * k), k


def flying(f, t, start, land, big):
    p = (t - start) / FLIGHT
    if not 0 <= p < 1: return
    x0, y0 = z(818), z(602)
    land, _ = recede(land, FLIGHT)
    x = x0 + (land[0] - x0) * p
    y = y0 + (land[1] - y0) * p - z(230 if big else 150) * 4 * p * (1 - p)
    b = (GOLD_BOTTLE if big else BOTTLE)
    s = 1 - .35 * p
    b = b.resize((max(2, int(b.width * s)), max(2, int(b.height * s))), Image.BILINEAR).rotate(-p * 720 - 40, expand=True, resample=Image.BICUBIC)
    f.alpha_composite(b, (int(x - b.width / 2), int(y - b.height / 2)))
    # a drip trail of milk
    d = ImageDraw.Draw(f)
    for i in range(1, 6):
        q = p - i * .04
        if q < 0: break
        xx = x0 + (land[0] - x0) * q
        yy = y0 + (land[1] - y0) * q - z(230 if big else 150) * 4 * q * (1 - q)
        r = z(4 - i * .5)
        d.ellipse((xx - r, yy - r, xx + r, yy + r), fill=(250, 246, 236, 200 - i * 30))


BANG_RNG = np.random.default_rng(7)
BANGS = {}
def bang_parts(key, big):
    if key not in BANGS:
        g = np.random.default_rng(hash(key) % 1000)
        n = 26 if big else 14
        BANGS[key] = dict(
            splat=[(g.uniform(-1, 1), g.uniform(-.4, .4), g.uniform(.3, 1)) for _ in range(n)],
            fire=[(g.uniform(-1, 1), g.uniform(-1, .3), g.uniform(.4, 1)) for _ in range(n)],
            smoke=[(g.uniform(-1, 1), g.uniform(.4, 1.2), g.uniform(.6, 1.2)) for _ in range(n // 2 + 3)],
            glass=[(g.uniform(0, 2 * math.pi), g.uniform(.5, 1.4)) for _ in range(n)])
    return BANGS[key]


def bang(f, t, at, where, big):
    dt = t - at
    if dt < 0 or dt > 3.2: return
    (cx, cy), k = recede(where, dt)
    k *= (4.2 if big else 1.7) * Z
    parts = bang_parts((at, big), big)
    lay = Image.new('RGBA', (W, H))
    d = ImageDraw.Draw(lay)
    # smoke, rising and fading
    for sx, sy, sr in parts['smoke']:
        q = clamp((dt - .15) / 2.6)
        if q <= 0: continue
        r = (14 + 46 * q) * sr * k
        x, y = cx + sx * 40 * k * q, cy - (30 + 120 * q) * sy * k
        a = int(150 * (1 - q) * min(1, q * 6))
        d.ellipse((x - r, y - r, x + r, y + r), fill=(70, 62, 72, a))
    # the fireball
    q = clamp(dt / .9)
    if q < 1:
        for fx, fy, fr in parts['fire']:
            r = (10 + 36 * ease_out(q * 2)) * fr * k * (1 - .3 * q)
            x, y = cx + fx * 34 * k * ease_out(q * 2), cy + fy * 40 * k * ease_out(q * 2) - 20 * k * q
            hot = 1 - q
            al = int(255 * (1 - q) ** .6)
            if q > .55:   # burning out to dark smoke
                d.ellipse((x - r, y - r, x + r, y + r), fill=(60, 40, 40, al))
                continue
            d.ellipse((x - r, y - r, x + r, y + r), fill=(200, 50, 24, al))
            r2 = r * .72
            d.ellipse((x - r2, y - r2 - r * .08, x + r2, y + r2 - r * .08), fill=(255, 128, 30, al))
            r3 = r * .42 * hot
            d.ellipse((x - r3, y - r3 - r * .12, x + r3, y + r3 - r * .12), fill=(255, 238, 160, al))
    bb = lay.getbbox()
    if bb:
        pad = int(z(8))
        bb = (max(0, bb[0] - pad), max(0, bb[1] - pad), min(W, bb[2] + pad), min(H, bb[3] + pad))
        lay.paste(lay.crop(bb).filter(ImageFilter.GaussianBlur(z(1.6))), bb[:2])
    # milk, splashing out and flattening on the road
    d2 = ImageDraw.Draw(lay)
    q = clamp(dt / .6)
    for sx, sy, sr in parts['splat']:
        r = 6.5 * sr * k
        x = cx + sx * 70 * k * ease_out(q)
        y = cy + sy * 26 * k * ease_out(q) - 50 * k * sr * 4 * q * (1 - q)
        a = int(240 * clamp(1 - (dt - .5) / .9))
        d2.ellipse((x - r, y - r * .7, x + r, y + r * .7), fill=(250, 247, 238, a))
    for ang, sp in parts['glass']:
        if dt > .5: break
        x, y = cx + math.cos(ang) * 90 * sp * k * dt * 2, cy + math.sin(ang) * 40 * sp * k * dt * 2 - 30 * k * dt
        d2.line((x, y, x + 4 * k, y - 2 * k), fill=(200, 235, 230, 220), width=max(1, int(2 * k)))
    # the white flash at the heart
    if dt < .12:
        r = 40 * k
        d2.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(255, 255, 230, int(255 * (1 - dt / .12))))
    f.alpha_composite(lay)


def throw_pose(t):
    """Which arm, and is there a bottle in the air."""
    for st in THROWS + [BIG_THROW]:
        dt = t - st
        if 0 <= dt < THROW_LEN:
            if dt < .32: return 'back'
            if dt < .44: return 'throw'
            if dt < .72: return 'down'
            return 'up'
    return 'up'


# ---------------------------------------------------------------- scenes
CARS = {}
for _p, _a in ARMS.items():
    CARS[_p] = CAR.copy()
    CARS[_p].alpha_composite(_a)
TOWN_NIGHT = tint(TOWN, (.42, .3, .55))
MAN = tint(HYPER, (.38, .36, .52), (8, 0, 24))
FL = FLOAT.resize((round(z(928)), round(z(320))), Image.BILINEAR)


def street(t, k, s=1.0, shake=0.0, bubble=False, arm='up', extra=None):
    """The title's street, with the float (and Colin's arm) at size s."""
    f = Image.new('RGBA', (W, H), (0, 0, 0, 255))
    f.alpha_composite(TOWN)
    # speed lines streaming out of the vanishing point
    d = ImageDraw.Draw(f)
    rr = random.Random(k)
    for _ in range(10):
        ang = rr.uniform(.1, math.pi - .1)
        r0 = z(rr.uniform(60, 500))
        r1 = r0 + z(rr.uniform(80, 260))
        x0, y0 = VP[0] + math.cos(ang) * r0 * 1.6, VP[1] + math.sin(ang) * r0
        x1, y1 = VP[0] + math.cos(ang) * r1 * 1.6, VP[1] + math.sin(ang) * r1
        d.line((x0, y0, x1, y1), fill=(255, 230, 200, 70), width=max(1, round(z(2))))
    if extra: extra(f)
    ox = oy = 0
    if shake:
        ox, oy = R.uniform(-shake, shake), R.uniform(-shake, shake)
    bob = z(3 * math.sin(t * 23) + 2 * math.sin(t * 37))
    f.alpha_composite(scaled_about(CARS[arm], s, VP, (ox, oy + bob * s)))
    if bubble:
        f.alpha_composite(bubble)
    return f, (ox, oy)


def bubble_at(t):
    p = (t - SHOUT[0]) / .22
    if t > SHOUT[1]: return None
    s = 1.15 - .15 * ease_out((p - 1) / .3) if p >= 1 else max(.01, ease_out(p) * 1.15)
    return scaled_about(BUBBLE, s, (z(760), z(680)))


def hyper_scene(t, k):
    f = Image.new('RGBA', (W, H), (0, 0, 0, 255))
    p = (t - HYPER_IN) / (BAR(24) - HYPER_IN)
    bg = scaled_about(TOWN_NIGHT, 1.04 + .05 * p, (z(800), z(500)))
    f.alpha_composite(bg)
    # his float slides in, braking
    q = ease_out((t - HYPER_IN) / 1.1)
    fx = int(z(1700 - (1700 - 60) * q))
    fl = FL
    rock = math.sin(min(1, (t - HYPER_IN) / 1.1) * math.pi * 3) * (1 - q) * 2.5
    fl = fl.rotate(rock, resample=Image.BICUBIC, expand=False)
    soft(f, (fx + z(40), z(700), fx + z(900), z(820)), (164, 255, 110, 45), z(40))
    f.alpha_composite(fl, (fx, int(z(440))))
    # him, arms folded, lit by his own neon
    a = clamp((t - HYPER_IN - .9) / .5)
    if a > 0:
        soft(f, (z(960), z(60), z(1560), z(1000)), (120, 255, 90, int(55 * a)), z(90))
        hs = 1.02 + .04 * p
        man = MAN.resize((int(z(700) * hs), int(z(900) * hs)), Image.BILINEAR)
        if a < 1:
            r_, g_, b_, al = man.split()
            man = Image.merge('RGBA', (r_, g_, b_, al.point(lambda v: int(v * a))))
        mx, my = int(z(900)), int(H - man.height + z(30))
        f.alpha_composite(man, (mx, my))
        # the visor glows
        vx, vy = mx + z(330) * hs, my + z(258) * hs
        pulse = .8 + .2 * math.sin(t * 6)
        soft(f, (vx - z(150), vy - z(50), vx + z(150), vy + z(50)), (164, 255, 110, int(170 * a * pulse)), z(22))
        pw, ph = int(z(230)), int(z(70))
        dv2 = Image.new('RGBA', (pw, ph))
        ImageDraw.Draw(dv2).rounded_rectangle((pw / 2 - z(92), ph / 2 - z(15), pw / 2 + z(92), ph / 2 + z(15)), radius=z(12), fill=(210, 255, 180, int(230 * a)))
        f.alpha_composite(dv2.filter(ImageFilter.GaussianBlur(z(3))), (int(vx - pw / 2), int(vy - ph / 2)))
    return f


def title_scene(t, k):
    f, _ = street(t, k, bubble=BUBBLE)
    # the logo slams down
    p = (t - LOGO_AT) / .24
    ox = oy = 0
    if p < 1:
        s = 3.2 - 2.2 * ease_in(p)
        f.alpha_composite(scaled_about(LOGO, s, (z(800), z(200))))
    else:
        shake = z(16) * clamp(1 - (t - LOGO_AT - .24) / .6)
        if shake > 0:
            ox, oy = R.uniform(-shake, shake), R.uniform(-shake, shake)
        f.alpha_composite(LOGO)
    f.alpha_composite(SHADE)
    if ox or oy:
        g = Image.new('RGBA', (W, H), (0, 0, 0, 255))
        g.alpha_composite(f, (int(ox), int(oy)))
        f = g
    # COMING SOON where PRESS SPACE goes
    if t >= SOON_AT:
        d = ImageDraw.Draw(f)
        d.rectangle((0, z(905), W, H), fill=(0, 0, 0, 120))
        on = ((t - SOON_AT) % 1.0) < .72
        if on:
            glow_text(f, (W // 2, z(952)), "HEY DINGUS, IT'S COMING SOON", F_SOON, anchor='mb')
        ImageDraw.Draw(f).text((W // 2, z(985)), 'FOR MY HOMIE COLIN, FROM NIBBLE.', font=F_DED, fill=CREAM + (255,), anchor='mb')
    # the flash
    fl = clamp(1 - (t - LOGO_AT) / .5)
    if fl > 0:
        f.alpha_composite(Image.new('RGBA', (W, H), (255, 250, 230, int(255 * fl))))
    return f


def frame_at(t, k):
    f = Image.new('RGBA', (W, H), (0, 0, 0, 255))
    # ---- the TV warms up
    if t < .6:
        return f
    if t < 1.4:
        p = (t - .6) / .8
        if p < .5:
            w = int(W * ease_out(p * 2))
            ImageDraw.Draw(f).rectangle((W // 2 - w // 2, H // 2 - z(2), W // 2 + w // 2, H // 2 + z(2)), fill=(230, 255, 230, 255))
        else:
            h = max(2, int(H * ease_out((p - .5) * 2)))
            card = CARD.crop((0, H // 2 - h // 2, W, H // 2 - h // 2 + h))
            f.alpha_composite(ImageEnhance.Brightness(card).enhance(2 - (p - .5) * 2), (0, H // 2 - h // 2))
        return static(f, .25, k)
    # ---- PLEASE STAND BY
    if t < BAR(4):
        jit = int(z(R.choice([0, 0, 0, 0, 2, -2, 3])))
        f.alpha_composite(CARD, (0, jit))
        f = static(f, .32 - .12 * (t - 1.4) / (BAR(4) - 1.4), k)
    # ---- the town at dawn, empty, pushing in
    elif t < BAR(12):
        p = (t - BAR(4)) / (BAR(12) - BAR(4))
        f.alpha_composite(scaled_about(TOWN, 1 + .14 * p, VP))
        f.alpha_composite(SHADE)
    # ---- the float comes down the road, he shouts, he throws
    elif t < BAR(20):
        s = .06 + .94 * (1 - (1 - clamp((t - ARRIVE[0]) / (ARRIVE[1] - ARRIVE[0]))) ** 2)
        big_dt = t - (BIG_THROW + .36 + FLIGHT)
        shake = z(2 + (22 * clamp(1 - big_dt / .8) if big_dt >= 0 else 0))
        arm = throw_pose(t) if s > .99 else 'up'

        def stuff(g):
            for i, st in enumerate(THROWS):
                bang(g, t, st + .36 + FLIGHT, LANDS[i], False)
            bang(g, t, BIG_THROW + .36 + FLIGHT, BIG_LAND, True)
        f, _ = street(t, k, s, shake=shake if s > .99 else z(1), bubble=bubble_at(t) if s > .99 else None, arm=arm, extra=stuff)
        for i, st in enumerate(THROWS):
            flying(f, t, st + .36, LANDS[i], False)
        flying(f, t, BIG_THROW + .36, BIG_LAND, True)
        f.alpha_composite(SHADE)
        if 0 <= big_dt < .35:
            f.alpha_composite(Image.new('RGBA', (W, H), (255, 240, 200, int(230 * (1 - big_dt / .35)))))
    # ---- Hyper Dairy
    elif t < BAR(24):
        f = hyper_scene(t, k)
    # ---- flat out, shaking
    elif t < BAR(28):
        f, _ = street(t, k, 1.0, shake=z(6), arm='up')
        f.alpha_composite(SHADE)
    # ---- the logo, and the title
    else:
        f = title_scene(t, k)
    # ---- words
    for st, en, lines in CAPTIONS:
        if st <= t < en:
            terminal(f, t, lines)
    st, en, text = BIG_LINE
    if st <= t < en:
        box(f, z(90), z(800), z(1510), z(940))
        n = min(len(text), int((t - st) * BIG_CPS))
        glow_text(f, (W // 2, z(838)), text[:n], F_BIG, cursor=int(t * 2.5) % 2 == 0 and t < SPRAY, anchor='ma')
        graffiti(f, t)
    # ---- the set: rolls and static at each cut
    for c in CUTS:
        if c <= t < c + .24:
            q = (t - c) / .24
            rolled = Image.new('RGBA', (W, H), (0, 0, 0, 255))
            off = int(H * (1 - q) * .5)
            rolled.alpha_composite(f, (0, -off))
            rolled.alpha_composite(f, (0, H - off))
            f = static(rolled, .6 * (1 - q), k)
    # ---- fade out at the very end
    fo = clamp((t - (END - FADE)) / FADE)
    if fo > 0:
        f.alpha_composite(Image.new('RGBA', (W, H), (0, 0, 0, int(255 * fo))))
    return f


if __name__ == '__main__':
    os.makedirs('frames', exist_ok=True)
    a, b = int(sys.argv[1]), int(sys.argv[2])
    for k in range(a, min(b, int(END * FPS))):
        t = k / FPS
        R.seed(k)
        crt(frame_at(t, k), t, k).convert('RGB').save(f'frames/{k:05d}.png', compress_level=1)
