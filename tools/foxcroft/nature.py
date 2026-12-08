"""nature.py: shared pieces for Little Foxcroft's rooms: sky, downs,
trees, grass, mist. All seeded, so a picture comes out the same each run."""
import math, random
from svg import Svg, smooth_d, blob, mix, f

RW, RH = 384, 192           # a room's picture, in room units

AUTUMN = ['#8a3b1c', '#b3562a', '#cf7a33', '#e0a548', '#efc76a']
GREENS = ['#2f4a2c', '#46643a', '#5f7d43', '#7f9a55', '#a5b86e']
BEECH = ['#7a3415', '#a44d1f', '#c8692a', '#e08c3a', '#f2b45c']


def sky(s, top='#86a8c6', mid='#d9c9b6', low='#f3c98e', y1=RH):
    g = s.linear([(0, top), (.55, mid), (1, low)], 0, 0, 0, y1, user=True)
    s.rect(0, 0, RW, y1, g)


def glow(s, x, y, r, colour='#fff1c4', op=.55):
    g = s.radial([(0, colour, op), (.4, colour, op * .45), (1, colour, 0)], x, y, r, user=True)
    s.circle(x, y, r, g)


def clouds(s, rnd, y0, y1, n=5, colour='#fff4e2', op=.55):
    for _ in range(n):
        cx, cy = rnd.uniform(0, RW), rnd.uniform(y0, y1)
        w = rnd.uniform(30, 70)
        for k in range(5):
            s.ellipse(cx + rnd.uniform(-w / 2, w / 2), cy + rnd.uniform(-2, 2), rnd.uniform(w * .25, w * .45),
                      rnd.uniform(2.5, 5), colour, op * rnd.uniform(.5, 1))
        s.ellipse(cx, cy + 3, w * .55, 2.2, mix(colour, '#d9a88a', .5), op * .4)


def ridge(rnd, y, amp, n=8, x0=-10, x1=RW + 10):
    pts_ = []
    for i in range(n + 1):
        x = x0 + (x1 - x0) * i / n
        pts_.append((x, y + rnd.uniform(-amp, amp) + amp * math.sin(i * 1.3 + rnd.random())))
    return pts_


def hill(s, rnd, y, amp, colour, bottom=RH, op=None, n=7):
    p = ridge(rnd, y, amp, n)
    d = smooth_d(p, closed=False) + f' L{RW + 10},{bottom} L-10,{bottom} Z'
    s.path(d, colour, op)
    return p


def haze(s, y, h, colour='#f1dcc0', op=.35):
    g = s.linear([(0, colour, 0), (.5, colour, op), (1, colour, 0)], 0, y, 0, y + h, user=True)
    s.rect(-5, y, RW + 10, h, g)


def mist(s, rnd, y, n=4, op=.18, colour='#fbf2e6'):
    for _ in range(n):
        s.ellipse(rnd.uniform(0, RW), y + rnd.uniform(-3, 3), rnd.uniform(60, 140), rnd.uniform(3, 6), colour, op)


def canopy(s, rnd, cx, cy, rx, ry, palette, light=(-1, -1), n=26, size=(.22, .4), op=1.0):
    """A tree's crown: blobs from dark at the back to light where the sun is."""
    for layer in range(len(palette)):
        t = layer / (len(palette) - 1)
        col = palette[layer]
        k = int(n * (1.15 - t * .7))
        for _ in range(k):
            a = rnd.uniform(0, 2 * math.pi)
            r = math.sqrt(rnd.random()) * (1 - t * .35)
            x = cx + math.cos(a) * rx * r + light[0] * rx * .35 * t
            y = cy + math.sin(a) * ry * r + light[1] * ry * .35 * t
            rr = rnd.uniform(*size) * min(rx, ry) * (1 - t * .3)
            s.smooth(blob(x, y, rr, 7, .22, rnd), col, op)


def trunk(s, x, y0, y1, w0, w1, colour, dark, lean=0.0, light=None):
    d = (f'M{f(x - w0 / 2)},{f(y0)} C{f(x - w0 / 2)},{f((y0 + y1) / 2)} {f(x - w1 / 2 + lean)},{f((y0 + y1) / 2)} '
         f'{f(x - w1 / 2 + lean)},{f(y1)} L{f(x + w1 / 2 + lean)},{f(y1)} C{f(x + w1 / 2 + lean)},{f((y0 + y1) / 2)} '
         f'{f(x + w0 / 2)},{f((y0 + y1) / 2)} {f(x + w0 / 2)},{f(y0)} Z')
    s.path(d, colour)
    s.path(f'M{f(x + w0 * .15)},{f(y0)} C{f(x + w0 * .2)},{f((y0 + y1) / 2)} {f(x + w1 * .2 + lean)},{f((y0 + y1) / 2)} '
           f'{f(x + w1 * .2 + lean)},{f(y1)} L{f(x + w1 / 2 + lean)},{f(y1)} C{f(x + w1 / 2 + lean)},{f((y0 + y1) / 2)} '
           f'{f(x + w0 / 2)},{f((y0 + y1) / 2)} {f(x + w0 / 2)},{f(y0)} Z', dark, .55)
    if light:
        s.path(f'M{f(x - w0 * .3)},{f(y0 - 2)} C{f(x - w0 * .3)},{f((y0 + y1) / 2)} {f(x - w1 * .3 + lean)},{f((y0 + y1) / 2)} '
               f'{f(x - w1 * .3 + lean)},{f(y1)}', None, stroke=light, sw=max(.6, w1 * .12), op=.5)


def tree(s, rnd, x, ground, h, w, palette, trunk_col='#4a3423', trunk_dark='#2a1d14', lean=0.0):
    trunk(s, x, ground, ground - h * .55, w * .14, w * .08, trunk_col, trunk_dark, lean)
    s.ellipse(x, ground, w * .3, 1.6, '#1e2414', .25)
    canopy(s, rnd, x + lean, ground - h * .68, w * .5, h * .38, palette)


def tufts(s, rnd, x0, x1, y0, y1, n, colours, h=(2, 5), op=.8):
    for _ in range(n):
        x, y = rnd.uniform(x0, x1), rnd.uniform(y0, y1)
        hh = rnd.uniform(*h) * (0.6 + (y - y0) / max(1, y1 - y0) * .6)
        c = rnd.choice(colours)
        lean = rnd.uniform(-1.2, 1.2)
        s.path(f'M{f(x - .8)},{f(y)} Q{f(x - .3 + lean * .3)},{f(y - hh * .6)} {f(x + lean)},{f(y - hh)} '
               f'Q{f(x + .2)},{f(y - hh * .5)} {f(x + .8)},{f(y)} Z', c, op)


def flowers(s, rnd, x0, x1, y0, y1, n, colours, r=(.5, 1.0)):
    for _ in range(n):
        s.circle(rnd.uniform(x0, x1), rnd.uniform(y0, y1), rnd.uniform(*r), rnd.choice(colours), rnd.uniform(.7, 1))


def leaves_litter(s, rnd, x0, x1, y0, y1, n, colours):
    for _ in range(n):
        x, y = rnd.uniform(x0, x1), rnd.uniform(y0, y1)
        a = rnd.uniform(0, math.pi)
        r = rnd.uniform(.6, 1.4) * (0.7 + (y - y0) / max(1, y1 - y0) * .6)
        s.ellipse(x, y, r * 1.4, r * .6, rnd.choice(colours), rnd.uniform(.5, .9))


def ground(s, y, colour_top, colour_bottom, y1=RH):
    g = s.linear([(0, colour_top), (1, colour_bottom)], 0, y, 0, y1, user=True)
    s.rect(-2, y, RW + 4, y1 - y + 2, g)


def shade(s, y0, y1, colour='#1a1410', op=.35):
    """Darken the bottom of the picture a little: it frames the room."""
    g = s.linear([(0, colour, 0), (1, colour, op)], 0, y0, 0, y1, user=True)
    s.rect(-2, y0, RW + 4, y1 - y0 + 2, g)


def vignette(s, op=.35):
    g = s.radial([(0, '#000000', 0), (.7, '#000000', 0), (1, '#1a0f08', op)], RW / 2, RH / 2, RW * .62, user=True)
    s.rect(0, 0, RW, RH, g)


def treeline(s, rnd, y, palette, step=7):
    """A distant wood along the downs: many small crowns, soft with haze."""
    for k, col in enumerate(palette):
        for x in range(-6, RW + 8, step):
            xx = x + rnd.uniform(-3, 3)
            yy = y - rnd.uniform(4, 12) + k * 1.4
            s.smooth(blob(xx, yy, rnd.uniform(4, 7) * (1 - k * .15), 7, .2, rnd), col)
    s.rect(-2, y - 2, RW + 4, 8, col)


def rays(s, rnd, x, y, n, colour='#fff2c8', op=.10):
    for _ in range(n):
        a = rnd.uniform(1.75, 2.4)
        w = rnd.uniform(.05, .12)
        L = 320
        s.poly([(x, y), (x + math.cos(a - w) * L, y + math.sin(a - w) * L), (x + math.cos(a + w) * L, y + math.sin(a + w) * L)],
               colour, op * rnd.uniform(.5, 1))
