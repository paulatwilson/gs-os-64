"""fish.py: a fish rising in the millpond: twelve frames, 48 by 40 room
units each, the water's surface at y = 28 and the jump centred on x = 24.
A fat bronze carp: out, over, and back in with a kloop."""
import math
from svg import Svg, smooth_d, mix, f
from scene import Scene, lit, dk, ink, poly_d, LIGHT, DARK

FW, FH, SURF, N = 48, 40, 28, 12
AIR = 7                                  # frames in the air; the rest is water settling


def carp(sc, cx, cy, ang, bend, L=14.5):
    """A carp, nose towards 'ang' (radians), its back arched by 'bend'."""
    s = sc.s
    n = 14
    us = [i / n for i in range(n + 1)]
    width = [w * 1.28 for w in [.25, 1.4, 2.1, 2.55, 2.8, 2.85, 2.7, 2.45, 2.1, 1.7, 1.3, .95, .7, .6, .75]]
    pts, a, x, y = [], ang + bend * .5, cx + math.cos(ang) * L * .5, cy + math.sin(ang) * L * .5
    step = L / n
    for i, u in enumerate(us):                    # walk back from the nose along a curved spine
        pts.append((x, y, a))
        a -= bend / n
        x -= math.cos(a) * step
        y -= math.sin(a) * step
    up = [(px + math.sin(a_) * w, py - math.cos(a_) * w) for (px, py, a_), w in zip(pts, width)]
    dn = [(px - math.sin(a_) * w * .92, py + math.cos(a_) * w * .92) for (px, py, a_), w in zip(pts, width)]
    tx, ty, ta = pts[-1]

    def off(i, along, out):
        px, py, a_ = pts[i]
        return (px - math.cos(a_) * along + math.sin(a_) * out, py - math.sin(a_) * along - math.cos(a_) * out)
    gold, belly = '#b8862e', '#f0dca8'
    fin = '#c8622a'
    tail = [off(n, 0, .7), off(n, 3.6, 3.2), off(n, 2.4, 0), off(n, 3.6, -3.2), off(n, 0, -.7)]
    s.path(smooth_d(tail, True, .25), sc.across(fin, tx - 4, tx + 4, .6), .95, stroke=ink(fin), sw=.25)
    dorsal = [off(4, 0, 2.6), off(6, -.4, 4.6), off(8, 0, 3.4), off(9, 0, 1.8)]
    s.path(poly_d(dorsal), fin, .95, stroke=ink(fin), sw=.25)
    body = up + dn[::-1]
    d = smooth_d(body, True, .4)
    g = s.linear([(0, dk(gold, .2)), (.45, gold), (.8, belly), (1, lit(belly, .3))],
                 cx + math.sin(ang) * 3, cy - math.cos(ang) * 3, cx - math.sin(ang) * 3, cy + math.cos(ang) * 3, user=True)
    s.path(d, g, stroke=ink(gold), sw=.3)
    inner = Svg(FW, FH)
    for i in range(3, n - 1):                     # scales
        for k in (-1.2, 0, 1.2):
            px, py = off(i, 0, k)
            a_ = pts[i][2]
            inner.path(f'M{f(px + math.sin(a_) * .7)},{f(py - math.cos(a_) * .7)} Q{f(px - math.cos(a_) * .9)},{f(py - math.sin(a_) * .9)} {f(px - math.sin(a_) * .7)},{f(py + math.cos(a_) * .7)}',
                       None, stroke=dk(gold, .35), sw=.2, op=.7)
    hl = [off(i, 0, 1.5) for i in range(2, n - 2)]
    inner.path(smooth_d(hl, False), None, stroke=LIGHT, sw=.6, op=.5)
    s.group(inner, clip=s.clip(d))
    pec = [off(3, 0, -1.8), off(4, .6, -4.4), off(5, 0, -2.2)]
    s.path(poly_d(pec), fin, .95, stroke=ink(fin), sw=.25)
    ex, ey = off(1, -.2, .8)
    s.circle(ex, ey, .75, '#f6e8b0', stroke='#2a1a10', sw=.2)
    s.circle(ex + math.cos(ang) * .15, ey + math.sin(ang) * .15, .38, '#1a1010')
    gx, gy = off(2, .4, 0)
    s.path(f'M{f(gx + math.sin(pts[2][2]) * 1.7)},{f(gy - math.cos(pts[2][2]) * 1.7)} Q{f(gx - math.cos(pts[2][2]) * 1.0)},{f(gy - math.sin(pts[2][2]) * 1.0)} {f(gx - math.sin(pts[2][2]) * 1.6)},{f(gy + math.cos(pts[2][2]) * 1.6)}',
           None, stroke=dk(gold, .45), sw=.3)


def drop(s, x, y, r, op=.9):
    if y > SURF - 1:
        return
    s.path(f'M{f(x)},{f(y - r * 1.7)} Q{f(x + r)},{f(y - r * .2)} {f(x)},{f(y + r)} Q{f(x - r)},{f(y - r * .2)} {f(x)},{f(y - r * 1.7)} Z', '#e8f4f8', op, stroke='#7fa6b8', sw=.15)
    s.circle(x - r * .25, y, r * .3, '#ffffff', .9)


def splash(s, x, k, big=1.0):
    """A crown of water thrown up at x; k 0 to 1 as it rises and falls away."""
    if k <= 0 or k >= 1:
        return
    h = math.sin(math.pi * k) * 7 * big
    w = (2 + 6 * k) * big
    for i in range(7):
        a = -1 + i / 3
        px, py = x + a * w, SURF - h * (1 - a * a * .55)
        s.path(f'M{f(x + a * w * .5 - .7)},{SURF} Q{f(px - .4)},{f((SURF + py) / 2)} {f(px)},{f(py)} Q{f(px + .7)},{f((SURF + py) / 2)} {f(x + a * w * .5 + .7)},{SURF} Z',
               '#e8f4f8', .8 * (1 - k * .5), stroke='#9fc0d0', sw=.15)
        if i % 2 == 0:
            drop(s, px + a * 1.6 * k * 3, py - 1.6 - 5 * k * (1 - k) * 2 + 8 * k * k, .55 * big, 1 - k * .6)


def ring(s, x, k, op=1.0):
    """A ripple spreading from x; k 0 to 1."""
    if k <= 0 or k >= 1:
        return
    rx = 2.5 + 19 * k
    s.ellipse(x, SURF, rx, rx * .26, None, stroke='#f6efdc', sw=.5 * (1 - k * .6), op=.75 * (1 - k) * op)
    s.ellipse(x, SURF + .5, rx * .97, rx * .25, None, stroke='#24424e', sw=.4 * (1 - k * .6), op=.4 * (1 - k) * op)


def frame(i):
    s = Svg(FW, FH)
    sc = Scene(400 + i, s)
    x0, x1, top = 13.0, 35.0, 17.0
    t = i / AIR
    # rings behind the fish: from where it left, then from where it lands
    ring(s, x0, (i + .5) / 9)
    ring(s, x0, (i - 1.5) / 9, .7)
    ring(s, x1, (i - AIR + .6) / 6)
    ring(s, x1, (i - AIR - .8) / 6, .7)
    ring(s, x1, (i - AIR - 2.2) / 6, .5)
    if t <= 1.08:
        tt = min(max(t, 0), 1.08)
        x = x0 + (x1 - x0) * tt
        y = SURF + 3 - 4 * (top + 3) * tt * (1 - tt)
        slope = math.atan2(-4 * (top + 3) * (1 - 2 * tt), (x1 - x0))
        fs = Svg(FW, FH)
        carp(Scene(1, fs), x, y, slope, -.9 * math.sin(math.pi * min(tt, 1)) - .25)
        s.group(fs, clip=s.clip(f'M0,0 L{FW},0 L{FW},{SURF} L0,{SURF} Z'))          # only what's above the water shows
        for k in range(4):                                                         # water streaming off its tail
            if .12 < tt < .8:
                drop(s, x - math.cos(slope) * (7 + k * 2.2), y - math.sin(slope) * (7 + k * 2.2) + k * k * .5 + 1, .5 - k * .07, .85 - k * .15)
    splash(s, x0, (i + .6) / 4.6, .8)
    splash(s, x1, (i - AIR + .9) / 4.6, 1.15)
    return s


if __name__ == '__main__':
    import os, sys
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for i in range(N):
        frame(i).save(f'{out}/fish-{i}.svg')
    print(N, 'frames')
