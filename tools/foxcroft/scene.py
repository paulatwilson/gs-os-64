"""scene.py: the paintbox for Little Foxcroft's rooms, in the same style
as its people (figure.py): soft shaded forms, a thin coloured outline,
warm light from the upper left, cool shade to the lower right.

A room is 384 by 192 room units. Everything is plain SVG that Ink reads
(svg.py): paths, gradients, opacity, clips. All seeded, so a picture
comes out the same each run.
"""
import math, random
from svg import Svg, smooth_d, mix, f

RW, RH = 384, 192
LIGHT, DARK, SHADOW = '#fff0cc', '#22183a', '#2a2050'


def lit(c, k=.3):
    return mix(c, LIGHT, k)


def dk(c, k=.3):
    return mix(c, DARK, k)


def ink(c, k=.55):
    return mix(c, '#1a1024', k)


def lump(cx, cy, rx, ry, rnd, n=22, a=.13, b=.05):
    """A lumpy closed shape: a mass of leaves, a cloud, a bush."""
    k1, k2 = rnd.randint(3, 5), rnd.randint(6, 8)
    p1, p2 = rnd.uniform(0, 6.3), rnd.uniform(0, 6.3)
    pts = []
    for i in range(n):
        t = 2 * math.pi * i / n
        r = 1 + a * math.sin(k1 * t + p1) + b * math.sin(k2 * t + p2)
        pts.append((cx + rx * r * math.cos(t), cy + ry * r * math.sin(t)))
    return pts


def poly_d(p):
    return 'M' + ' L'.join(f'{f(x)},{f(y)}' for x, y in p) + ' Z'


class Scene:
    def __init__(self, seed, s=None):
        self.s = s if s is not None else Svg(RW, RH)
        self.r = random.Random(seed)

    # ---- paint ----
    def across(self, c, x0, x1, k=1.0):
        """Lit on the left, shaded on the right: anything round or upright."""
        return self.s.linear([(0, lit(c, .28 * k)), (.4, c), (1, dk(c, .34 * k))], x0, 0, x1, 0, user=True)

    def down(self, c0, c1, y0, y1):
        return self.s.linear([(0, c0), (1, c1)], 0, y0, 0, y1, user=True)

    def ball(self, c, cx, cy, r, k=1.0):
        """Lit from the upper left, like a ball."""
        return self.s.radial([(0, lit(c, .34 * k)), (.45, c), (1, dk(c, .4 * k))], cx - r * .35, cy - r * .4, r * 1.45, user=True)

    def shadow(self, pts, op=.26, smooth=False):
        self.s.path(smooth_d(pts) if smooth else poly_d(pts), SHADOW, op)

    def fade(self, x, y, w, h, colour=SHADOW, op=.3, up=False):
        """A soft shadow in a box, darkest at the top (or the bottom, with up)."""
        a, b = (0, op) if up else (op, 0)
        self.s.rect(x, y, w, h, self.s.linear([(0, colour, a), (1, colour, b)], 0, y, 0, y + h, user=True))

    def clipped(self, d):
        """An Svg to draw into, and a function that lays it on, cut to the path d."""
        inner = Svg(RW, RH)
        return inner, (lambda: self.s.group(inner, clip=self.s.clip(d)))

    # ---- sky ----
    def sky(self, top='#6f93b8', mid='#d6c3ae', low='#f7cf96', y1=120, sun=(70, 34)):
        s = self.s
        s.rect(0, 0, RW, y1, s.linear([(0, top), (.58, mid), (1, low)], 0, 0, 0, y1, user=True))
        if sun:
            x, y = sun
            s.circle(x, y, 150, s.radial([(0, '#fff3cc', .75), (.3, '#ffe9b8', .4), (1, '#ffe9b8', 0)], x, y, 150, user=True))

    def cloud(self, cx, cy, w, h, op=.9):
        s, r = self.s, self.r
        puffs = []
        n = max(4, int(w / 9))
        for i in range(n):
            t = i / (n - 1)
            px = cx - w / 2 + w * t
            ph = h * (.45 + .55 * math.sin(math.pi * t) ** .8) * r.uniform(.75, 1.1)
            puffs.append(lump(px, cy - ph * .5, w / n * 1.05, ph * .62, r, 14, .06, .03))
        base = [(cx - w / 2 - 2, cy - h * .18), (cx + w / 2 + 2, cy - h * .18), (cx + w / 2 - 3, cy + h * .08), (cx - w / 2 + 3, cy + h * .08)]
        d = ''.join(smooth_d(p) for p in puffs) + poly_d(base)
        s.path(d, s.linear([(0, '#fffaf0', op), (.6, '#f6e2cc', op * .9), (1, '#c9a6b0', op * .6)], 0, cy - h, 0, cy + h * .1, user=True))
        s.ellipse(cx + w * .08, cy + h * .08, w * .5, h * .1, '#b98fa0', .22)

    def clouds(self, n, y0, y1, w=(34, 80)):
        for _ in range(n):
            ww = self.r.uniform(*w)
            self.cloud(self.r.uniform(-10, RW + 10), self.r.uniform(y0, y1), ww, ww * self.r.uniform(.16, .24))

    def down_(self, y, amp, colour, far=0.0, fields=0, n=6, bottom=130):
        """A rise of the downs. far 0 to 1: how much haze lies over it."""
        s, r = self.s, self.r
        pts = [(-12 + (RW + 24) * i / n, y + amp * math.sin(i * 1.4 + r.uniform(0, 6)) + r.uniform(-amp, amp) * .4)
               for i in range(n + 1)]
        c = mix(colour, '#f1dcc0', far * .6)
        d = smooth_d(pts, closed=False) + f' L{RW + 12},{bottom} L-12,{bottom} Z'
        s.path(d, s.linear([(0, lit(c, .22)), (1, mix(c, '#f1dcc0', .35))], 0, y - amp, 0, bottom, user=True))
        inner, lay = self.clipped(d)
        hedge = mix(dk(colour, .35), '#f1dcc0', far * .6)
        for k in range(fields):
            x0 = r.uniform(-10, RW)
            yy = y + r.uniform(2, 16)
            inner.path(f'M{f(x0)},{f(yy)} Q{f(x0 + 30)},{f(yy + r.uniform(-5, 5))} {f(x0 + r.uniform(50, 90))},{f(yy + r.uniform(-3, 8))}',
                       None, stroke=hedge, sw=r.uniform(.7, 1.2), op=.7)
            for _ in range(r.randint(1, 3)):
                inner.ellipse(x0 + r.uniform(0, 70), yy - 1.2, r.uniform(1.6, 2.8), r.uniform(1.4, 2.2), hedge, .8)
        # a field or two in stripes: plough, stubble
        for k in range(fields // 3):
            x0, yy = r.uniform(0, RW - 60), y + r.uniform(6, 14)
            inner.poly([(x0, yy), (x0 + 44, yy - 3), (x0 + 52, yy + 7), (x0 + 6, yy + 9)],
                       mix(r.choice(['#c9a86a', '#a8875a', '#d8c07a']), '#f1dcc0', far * .6), .55)
        lay()
        return pts

    def haze(self, y, h, colour='#f6e0bc', op=.4):
        self.s.rect(-5, y, RW + 10, h, self.s.linear([(0, colour, 0), (.5, colour, op), (1, colour, 0)], 0, y, 0, y + h, user=True))

    def treeline(self, y, palette, far=.4, step=7, h=(5, 11)):
        """A distant wood: small crowns in autumn colours, soft with haze."""
        r = self.r
        cols = [mix(c, '#f1dcc0', far) for c in ['#7a8a4a', '#b8862e', '#d8a03a', '#a85a2a', '#8a9a4a', '#c8742a']]
        for layer in range(3):
            for x in range(-8, RW + 10, step):
                xx, hh = x + r.uniform(-3, 3), r.uniform(*h) * (1 - layer * .22)
                rr = r.uniform(3.4, 6) * (1 - layer * .1)
                c = r.choice(cols)
                self.s.path(smooth_d(lump(xx, y - hh, rr, rr * 1.25, r, 12, .1, .04)), self.ball(c, xx, y - hh, rr * 1.2, .55))
        self.s.rect(-2, y - 3.4, RW + 4, 9, mix('#7a7a44', '#f1dcc0', far))

    # ---- growing things ----
    def mass(self, cx, cy, rx, ry, c, k=1.0, line=None, op=None):
        p = lump(cx, cy, rx, ry, self.r)
        self.s.path(smooth_d(p), self.ball(c, cx, cy, max(rx, ry), k), op, stroke=line, sw=.4 if line else None)
        return p

    def canopy(self, cx, cy, rx, ry, pal, n=9, leaves=80, fruit=None, line=True):
        """A crown of leaves: dark masses behind and below, light ones up and to the left.
        pal: (shade, middle, light, sparkle)."""
        s, r = self.s, self.r
        sh, mid, lt, sp = pal
        for i in range(n):
            a = 2 * math.pi * i / n + r.uniform(-.2, .2)
            self.mass(cx + math.cos(a) * rx * .58 + rx * .06, cy + math.sin(a) * ry * .58 + ry * .08,
                      rx * r.uniform(.34, .46), ry * r.uniform(.34, .46), sh, .8, ink(sh, .3) if line else None)
        self.mass(cx, cy, rx * .7, ry * .7, sh, .6)
        for i in range(n + 3):
            a = 2 * math.pi * i / n + r.uniform(-.3, .3)
            d = r.uniform(.2, .66)
            self.mass(cx + math.cos(a) * rx * d - rx * .05, cy + math.sin(a) * ry * d - ry * .06,
                      rx * r.uniform(.24, .36), ry * r.uniform(.24, .36), mid)
        for i in range(max(4, n)):
            a = r.uniform(math.pi * .7, math.pi * 1.8)
            d = r.uniform(.15, .66)
            self.mass(cx + math.cos(a) * rx * d - rx * .1, cy + math.sin(a) * ry * d - ry * .12,
                      rx * r.uniform(.16, .26), ry * r.uniform(.16, .26), lt, .8)
        for _ in range(leaves):
            a, d = r.uniform(0, 2 * math.pi), math.sqrt(r.random())
            x, y = cx + math.cos(a) * rx * d * 1.02, cy + math.sin(a) * ry * d * 1.02
            sunny = (-(x - cx) / rx - (y - cy) / ry) > r.uniform(-.6, .6)
            rr = r.uniform(.7, 1.5)
            s.ellipse(x, y, rr * 1.3, rr * .8, sp if sunny else dk(sh, .2), r.uniform(.55, .9))
        if fruit:
            for _ in range(fruit[1]):
                a, d = r.uniform(0, 2 * math.pi), math.sqrt(r.random()) * .85
                x, y = cx + math.cos(a) * rx * d, cy + math.sin(a) * ry * d + ry * .1
                s.circle(x, y, 1.25, self.ball(r.choice(fruit[0]), x, y, 1.25), stroke=ink(fruit[0][0], .5), sw=.25)

    def trunk(self, x, y0, y1, w0, w1, c, lean=0.0, roots=True, bark=10):
        """From the ground at y0 up to y1."""
        s, r = self.s, self.r
        xt = x + lean
        flare = w0 * .55 if roots else 0
        d = (f'M{f(x - w0 / 2 - flare)},{f(y0)} Q{f(x - w0 / 2)},{f(y0 - (y0 - y1) * .12)} {f(x - w0 / 2 + (xt - x) * .3)},{f(y0 - (y0 - y1) * .35)} '
             f'L{f(xt - w1 / 2)},{f(y1)} L{f(xt + w1 / 2)},{f(y1)} L{f(x + w0 / 2 + (xt - x) * .3)},{f(y0 - (y0 - y1) * .35)} '
             f'Q{f(x + w0 / 2)},{f(y0 - (y0 - y1) * .12)} {f(x + w0 / 2 + flare)},{f(y0)} Z')
        s.path(d, self.across(c, x - w0 / 2 - flare * .5, x + w0 / 2 + flare * .5), stroke=ink(c), sw=.45)
        inner, lay = self.clipped(d)
        for _ in range(bark):
            bx, by = r.uniform(x - w0 / 2, x + w0 / 2), r.uniform(y1, y0 - 2)
            L = r.uniform(4, 12)
            inner.path(f'M{f(bx)},{f(by)} q{f(r.uniform(-1, 1))},{f(L / 2)} {f(r.uniform(-.6, .6))},{f(L)}', None,
                       stroke=dk(c, .4), sw=r.uniform(.3, .6), op=.6)
        lay()

    def branch(self, x0, y0, x1, y1, w0, w1, c):
        dx, dy = x1 - x0, y1 - y0
        L = math.hypot(dx, dy) or 1
        nx, ny = -dy / L, dx / L
        mx, my = (x0 + x1) / 2 + nx * L * .12, (y0 + y1) / 2 + ny * L * .12
        d = (f'M{f(x0 + nx * w0 / 2)},{f(y0 + ny * w0 / 2)} Q{f(mx + nx * (w0 + w1) / 4)},{f(my + ny * (w0 + w1) / 4)} {f(x1 + nx * w1 / 2)},{f(y1 + ny * w1 / 2)} '
             f'L{f(x1 - nx * w1 / 2)},{f(y1 - ny * w1 / 2)} Q{f(mx - nx * (w0 + w1) / 4)},{f(my - ny * (w0 + w1) / 4)} {f(x0 - nx * w0 / 2)},{f(y0 - ny * w0 / 2)} Z')
        self.s.path(d, self.across(c, min(x0, x1) - w0, max(x0, x1) + w0), stroke=ink(c), sw=.4)

    def bush(self, cx, cy, rx, ry, pal, flowers=None, n=5):
        r = self.r
        self.s.ellipse(cx + rx * .15, cy + ry * .9, rx * 1.05, ry * .22, SHADOW, .25)
        self.canopy(cx, cy, rx, ry, pal, n, int(rx * 2.5))
        if flowers:
            for _ in range(flowers[1]):
                a, d = r.uniform(0, 2 * math.pi), math.sqrt(r.random()) * .9
                x, y = cx + math.cos(a) * rx * d, cy + math.sin(a) * ry * d
                c = r.choice(flowers[0])
                self.s.circle(x, y, r.uniform(.8, 1.3), c)
                self.s.circle(x - .25, y - .25, .35, lit(c, .6), .8)

    def tufts(self, x0, x1, y0, y1, n, colours, h=(1.5, 4), op=.85):
        r = self.r
        for _ in range(n):
            x, y = r.uniform(x0, x1), r.uniform(y0, y1)
            hh = r.uniform(*h) * (.6 + (y - y0) / max(1, y1 - y0) * .7)
            lean = r.uniform(-1.4, 1.0)
            self.s.path(f'M{f(x - .8)},{f(y)} Q{f(x - .3 + lean * .3)},{f(y - hh * .6)} {f(x + lean)},{f(y - hh)} '
                        f'Q{f(x + .2)},{f(y - hh * .5)} {f(x + .8)},{f(y)} Z', r.choice(colours), op)

    def flowers(self, x0, x1, y0, y1, n, colours, rr=(.5, 1.0)):
        r = self.r
        for _ in range(n):
            x, y, q = r.uniform(x0, x1), r.uniform(y0, y1), r.uniform(*rr)
            c = r.choice(colours)
            self.s.circle(x, y, q, c)
            self.s.circle(x - q * .2, y - q * .25, q * .4, lit(c, .7), .8)

    def litter(self, x0, x1, y0, y1, n, colours):
        r = self.r
        for _ in range(n):
            x, y = r.uniform(x0, x1), r.uniform(y0, y1)
            q = r.uniform(.6, 1.3) * (.7 + (y - y0) / max(1, y1 - y0) * .7)
            a = r.uniform(-.6, .6)
            c = r.choice(colours)
            self.s.path(f'M{f(x - q * 1.5)},{f(y + a * q)} Q{f(x)},{f(y - q * .9)} {f(x + q * 1.5)},{f(y - a * q)} Q{f(x)},{f(y + q * .7)} {f(x - q * 1.5)},{f(y + a * q)} Z',
                        c, r.uniform(.65, .95))
            self.s.ellipse(x + q * .5, y + q * .5, q * 1.2, q * .3, SHADOW, .15)

    def pebbles(self, x0, x1, y0, y1, n, colours, big=2.2):
        r = self.r
        for _ in range(n):
            x, y = r.uniform(x0, x1), r.uniform(y0, y1)
            q = .5 + (y - y0) / max(1, y1 - y0) * big * r.uniform(.5, 1)
            c = r.choice(colours)
            self.s.ellipse(x + q * .25, y + q * .3, q * 1.35, q * .62, dk(c, .45), .5)
            self.s.ellipse(x, y, q * 1.3, q * .6, c, .85)
            self.s.ellipse(x - q * .35, y - q * .18, q * .6, q * .22, lit(c, .5), .6)

    # ---- building ----
    def stones(self, x, y, w, h, base='#dccba8', course=3.4, k=1.0, mortar=None, shade=True):
        """A rubble-stone wall: courses of stones, each with a lit edge and a shaded one."""
        s, r = self.s, self.r
        s.rect(x, y, w, h, mortar or dk(base, .22))
        yy = y + .3
        while yy < y + h - .5:
            ch = min(course * r.uniform(.8, 1.15), y + h - yy)
            xx = x + r.uniform(-3, 0)
            while xx < x + w:
                sw = r.uniform(3.8, 9.5)
                a, b = max(xx, x) + .25, min(xx + sw, x + w) - .25
                if b - a > .8:
                    c = mix(base, r.choice(['#fff4d8', '#8a7458', '#c9a880', '#b8b09a']), r.uniform(0, .22))
                    s.rect(a, yy + .2, b - a, ch - .45, c, rx=.7)
                    s.line(a + .5, yy + .45, b - .6, yy + .45, lit(c, .45), .35, .7)
                xx += sw
            yy += ch
        if shade:
            s.rect(x, y, w, h, s.linear([(0, LIGHT, .16 * k), (.45, LIGHT, 0), (.55, DARK, 0), (1, DARK, .24 * k)], x, 0, x + w, 0, user=True))

    def planks(self, x, y, w, h, c, n=4, vertical=True):
        s = self.s
        s.rect(x, y, w, h, self.across(c, x, x + w, .7))
        for i in range(1, n):
            if vertical:
                s.line(x + w * i / n, y + .4, x + w * i / n, y + h - .4, dk(c, .4), .4, .8)
                s.line(x + w * i / n + .4, y + .4, x + w * i / n + .4, y + h - .4, lit(c, .3), .25, .5)
            else:
                s.line(x + .4, y + h * i / n, x + w - .4, y + h * i / n, dk(c, .4), .4, .8)

    def window(self, x, y, w, h, cols=2, rows=3, frame='#f1e8d4', glow='#f8c868', lead=True, sill=True, stone='#cdb994',
               lintel=True, curtain=None):
        s = self.s
        s.rect(x - 2.2, y - 2.0, w + 4.4, h + 4.2, dk(stone, .35), rx=.6)          # the reveal: in shadow
        if lintel:
            s.rect(x - 3.4, y - 4.2, w + 6.8, 2.6, self.down(lit(stone, .2), stone, y - 4.2, y - 1.6), rx=.5, stroke=ink(stone, .4), sw=.3)
        s.rect(x - 1.2, y - 1.2, w + 2.4, h + 2.4, frame, rx=.5, stroke=ink(frame, .45), sw=.35)
        if glow:
            s.rect(x, y, w, h, s.linear([(0, lit(glow, .3)), (.6, glow), (1, dk(glow, .25))], 0, y, 0, y + h, user=True))
        else:
            s.rect(x, y, w, h, s.linear([(0, '#3a4658'), (.5, '#7d93a8'), (1, '#2c3442')], x, y, x + w, y + h, user=True))
        if curtain:
            for sgn in (0, 1):
                cx0 = x if sgn == 0 else x + w - w * .26
                s.path(f'M{f(cx0)},{f(y)} L{f(cx0 + w * .26)},{f(y)} Q{f(cx0 + w * (.2 if sgn == 0 else .06))},{f(y + h * .6)} {f(cx0 + (0 if sgn == 0 else w * .26))},{f(y + h)} '
                       f'L{f(cx0 + (0 if sgn == 0 else w * .26))},{f(y)} Z' if False else
                       f'M{f(cx0)},{f(y)} L{f(cx0 + w * .26)},{f(y)} L{f(cx0 + w * .26)},{f(y + h * .5)} Q{f(cx0 + w * .13)},{f(y + h * .75)} {f(cx0 + (0 if sgn == 0 else w * .26))},{f(y + h)} '
                       f'L{f(cx0 + (0 if sgn == 0 else w * .26))},{f(y)} Z', curtain, .9)
        if lead:
            for i in range(1, cols * 3):
                s.line(x + w * i / (cols * 3), y, x + w * i / (cols * 3), y + h, '#3b3330', .25, .55)
            for i in range(1, rows * 2):
                s.line(x, y + h * i / (rows * 2), x + w, y + h * i / (rows * 2), '#3b3330', .25, .55)
        for i in range(1, cols):
            s.rect(x + w * i / cols - .6, y, 1.2, h, frame)
        for i in range(1, rows):
            s.rect(x, y + h * i / rows - .4, w, .8, frame, .9)
        s.path(f'M{f(x)},{f(y)} L{f(x + w)},{f(y)} L{f(x + w)},{f(y + 1.6)} L{f(x)},{f(y + 3.4)} Z', SHADOW, .28)   # the lintel's shadow
        s.line(x + .8, y + h * .2, x + w * .36, y + h * .08, '#ffffff', .5, .4)
        if sill:
            s.rect(x - 3, y + h + 1.2, w + 6, 2.2, self.down(lit(stone, .3), dk(stone, .15), y + h + 1.2, y + h + 3.4), rx=.5,
                   stroke=ink(stone, .4), sw=.3)
            s.rect(x - 2.4, y + h + 3.4, w + 5.2, 1.6, SHADOW, .22)

    def thatch(self, pts, c='#c79a56', straws=420, ridge=None, eave=None):
        """A thatched roof over the points given (a closed outline)."""
        s, r = self.s, self.r
        d = smooth_d(pts, True, .3)
        y0, y1 = min(p[1] for p in pts), max(p[1] for p in pts)
        x0, x1 = min(p[0] for p in pts), max(p[0] for p in pts)
        s.path(d, s.linear([(0, lit(c, .32)), (.55, c), (1, dk(c, .3))], 0, y0, 0, y1, user=True), stroke=ink(c), sw=.5)
        inner, lay = self.clipped(d)
        cx = (x0 + x1) / 2
        for _ in range(straws):
            x, y = r.uniform(x0, x1), r.uniform(y0, y1)
            L = r.uniform(3, 9)
            slope = (x - cx) / (x1 - x0) * 1.3
            inner.line(x, y, x + slope * L, y + L, r.choice([lit(c, .45), dk(c, .3), mix(c, '#8a6a30', .5), lit(c, .2)]), r.uniform(.25, .5), r.uniform(.4, .8))
        inner.rect(x0, y0, x1 - x0, y1 - y0, inner.linear([(0, LIGHT, .2), (.5, LIGHT, 0), (.5, DARK, 0), (1, DARK, .2)], x0, 0, x1, 0, user=True))
        lay()

    def tiles(self, pts, c='#8a5a48', rows=8, far=False):
        """A tiled or slated roof over a four-cornered outline: top left, top right, bottom right, bottom left."""
        s, r = self.s, self.r
        (ax, ay), (bx, by), (cx_, cy_), (dx, dy) = pts
        d = poly_d(pts)
        s.path(d, s.linear([(0, lit(c, .3)), (1, dk(c, .22))], 0, min(ay, by), 0, max(cy_, dy), user=True), stroke=ink(c), sw=.5)
        inner, lay = self.clipped(d)
        for i in range(1, rows + 1):
            t = i / rows
            lx, ly, rx_, ry_ = ax + (dx - ax) * t, ay + (dy - ay) * t, bx + (cx_ - bx) * t, by + (cy_ - by) * t
            inner.line(lx, ly, rx_, ry_, dk(c, .45), .45, .8)
            inner.line(lx, ly - .5, rx_, ry_ - .5, lit(c, .35), .3, .5)
            n = int((rx_ - lx) / 4.2)
            for k in range(n):
                tx = lx + (rx_ - lx) * (k + (i % 2) * .5) / n
                ty = ly + (ry_ - ly) * (k + (i % 2) * .5) / n
                step = ((dy - ay) + (cy_ - by)) / 2 / rows
                inner.line(tx, ty, tx, ty - step, dk(c, .4), .28, .6)
                if r.random() < .16:
                    inner.rect(tx, ty - step, (rx_ - lx) / n, step, r.choice([lit(c, .3), dk(c, .3), mix(c, '#6a7a4a', .35)]), .5)
        lay()

    def picket(self, s, x, y, h, w=2.4, c='#f0e8d6'):
        s.path(f'M{f(x)},{f(y + h)} L{f(x)},{f(y + 1.8)} L{f(x + w / 2)},{f(y)} L{f(x + w)},{f(y + 1.8)} L{f(x + w)},{f(y + h)} Z',
               s.linear([(0, lit(c, .3)), (.55, c), (1, dk(c, .3))], x, 0, x + w, 0, user=True), stroke=ink(c, .4), sw=.25)

    def vignette(self, op=.32):
        s = self.s
        s.rect(0, 0, RW, RH, s.radial([(0, '#000000', 0), (.68, '#000000', 0), (1, '#1a0f18', op)], RW / 2, RH * .48, RW * .64, user=True))

    def rays(self, x, y, n=5, op=.07, colour='#fff2c8'):
        r = self.r
        for _ in range(n):
            a, w, L = r.uniform(.35, 1.0), r.uniform(.03, .08), 340
            self.s.poly([(x, y), (x + math.cos(a - w) * L, y + math.sin(a - w) * L), (x + math.cos(a + w) * L, y + math.sin(a + w) * L)],
                        colour, op * r.uniform(.5, 1))
