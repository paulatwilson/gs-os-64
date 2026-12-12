"""rooms2.py: Little Foxcroft's rooms, repainted to match its people.

    python3 rooms2.py OUT_FOLDER

Each room is 384 by 192 room units, laid out as the game's room files
expect (the same ground, the same things in the same places). Things
Evelyn can walk behind, and things that change (a door that opens),
are separate pieces: (name, Svg, x, y, w, h, baseline).
"""
import math, os, random, sys
from svg import Svg, smooth_d, mix, f
from scene import Scene, RW, RH, LIGHT, DARK, SHADOW, lit, dk, ink, lump, poly_d
from letters import sign_text, width

AUTUMN = ['#8a3b1c', '#b3562a', '#cf7a33', '#e0a548', '#efc76a']
OAK = ('#9a5424', '#c47a30', '#e4a648', '#f6d47c')
APPLE = ('#3a4a26', '#62783a', '#9aa24a', '#d6c260')
GREEN = ('#2c4428', '#47683a', '#6f8c48', '#a8bc68')
DKGREEN = ('#1c3024', '#2c4a34', '#46684a', '#6c8c60')
GRASS = ['#8fa65a', '#6d8540', '#a7b86a', '#5c7236']


class Room:
    def __init__(self, number, name, seed):
        self.number, self.name = number, name
        self.sc = Scene(seed)
        self.s = self.sc.s
        self.pieces = []

    def piece(self, name, x, y, w, h, baseline):
        sc = Scene(self.number * 100 + len(self.pieces), Svg(w, h, x, y))
        self.pieces.append((name, sc.s, x, y, w, h, baseline))
        return sc


def spire(sc, x, ground, h, colour, leaf='#4f7240'):
    """A hollyhock or foxglove: a tall stem of flowers."""
    s, r = sc.s, sc.r
    top = x + r.uniform(-1.5, 1.5)
    s.path(f'M{f(x)},{f(ground)} Q{f(x + .6)},{f(ground - h * .5)} {f(top)},{f(ground - h)}', None, stroke=dk(leaf, .2), sw=.8)
    for k in range(int(h / 2.6)):
        t = k / (h / 2.6)
        yy = ground - 2 - t * (h - 3)
        xx = x + (top - x) * t * t
        if t < .45:
            s.path(smooth_d(lump(xx + r.uniform(-2.4, 2.4), yy, 2.6 - t * 2, 1.7 - t, r, 10)), sc.ball(leaf, xx, yy, 2.4))
        if t > .22:
            q = 1.9 * (1.15 - t * .7)
            fx = xx + r.uniform(-1.2, 1.2)
            s.circle(fx, yy, q, sc.ball(colour, fx, yy, q), stroke=ink(colour, .35), sw=.2)
            s.circle(fx, yy + .1, q * .3, '#f8e8a0', .9)


def rose_climb(sc, pts, n=3, colours=('#c8424f', '#e0687a', '#f09aa4', '#b23140', '#f5c1c4')):
    """Climbing roses along a line of points."""
    s, r = sc.s, sc.r
    for x, y in pts:
        for _ in range(n):
            cx, cy = x + r.uniform(-2.4, 2.4), y + r.uniform(-2.4, 2.4)
            sc.mass(cx, cy, r.uniform(2.2, 3.6), r.uniform(2.0, 3.2), r.choice(['#2e4a2a', '#3d5e33', '#4f7240']), .9)
    for x, y in pts:
        for _ in range(n):
            cx, cy, q = x + r.uniform(-3, 3), y + r.uniform(-3, 3), r.uniform(.9, 1.5)
            c = r.choice(colours)
            s.circle(cx, cy, q, sc.ball(c, cx, cy, q), stroke=ink(c, .4), sw=.2)
            s.path(f'M{f(cx - q * .5)},{f(cy)} Q{f(cx)},{f(cy - q * .6)} {f(cx + q * .4)},{f(cy + q * .1)}', None, stroke=dk(c, .3), sw=.2, op=.8)


def path_ground(sc, d, c0, c1, y0, y1):
    sc.s.path(d, sc.s.linear([(0, c0), (1, c1)], 0, y0, 0, y1, user=True))


def door_leaf(sc, hx, top, bottom, w, angle, c='#2f6a50', arch=6.0, horizon=96, window=True, hinge_left=True):
    """A plank door hung at x = hx, swung inwards by 'angle' degrees."""
    s = sc.s
    a = math.radians(angle)
    ca, sa = math.cos(a), math.sin(a)
    sgn = 1 if hinge_left else -1

    def m(u, y):
        return (hx + sgn * w * u * ca, horizon + (y - horizon) * (1 - .17 * u * sa))
    col = mix(c, DARK, .32 * sa)
    out = [m(0, bottom), m(0, top + arch)] + [m(u, top + arch - arch * math.sin(math.pi * u)) for u in [i / 10 for i in range(1, 10)]] + [m(1, top + arch), m(1, bottom)]
    x0, x1 = sorted((m(0, 0)[0], m(1, 0)[0]))
    if x1 - x0 < .6:
        s.rect(x0 - .5, top + arch, 1.6, bottom - top - arch, dk(c, .3), stroke=ink(c), sw=.3)
        return
    s.path(poly_d(out), sc.across(col, x0, x1 + .01, .8), stroke=ink(c), sw=.45)
    for i in range(1, 5):
        p0, p1 = m(i / 5, top + arch - arch * math.sin(math.pi * i / 5) + .6), m(i / 5, bottom - .4)
        s.line(p0[0], p0[1], p1[0], p1[1], dk(col, .4), .35, .8)
    for yy in (top + arch + 6, bottom - 8):                      # strap hinges
        p = [m(0, yy - 1.1), m(.72, yy - .5), m(.78, yy), m(.72, yy + .5), m(0, yy + 1.1)]
        s.path(poly_d(p), '#2a2a2e', stroke='#141418', sw=.2)
    if window:
        wy = top + arch + 9
        p = [m(.36, wy), m(.5, wy - 2.6), m(.64, wy), m(.5, wy + 2.6)]
        s.path(poly_d(p), '#f8c868', stroke=ink(c), sw=.35)
    k = m(.5, top + arch + 17)
    s.circle(k[0], k[1], 1.35 * max(.4, ca), '#e7c066', stroke=ink('#e7c066', .5), sw=.25)
    lt = m(.86, (top + bottom) / 2 + 4)
    s.circle(lt[0], lt[1], .85, '#e7c066', stroke=ink('#e7c066', .5), sw=.2)
    if angle > 4:                                                # the door's edge, catching the light
        e0, e1 = m(1, top + arch), m(1, bottom)
        s.line(e0[0], e0[1], e1[0], e1[1], lit(c, .35), .6)


# ------------------------------------------------------------------ room 1: Bramble Cottage
DOOR1 = dict(x=59, top=81, bottom=122, w=26)


def hallway(sc, x, top, bottom, w, arch=6.0):
    """What shows through the cottage door when it's open: the flagged
    floor, a warm wall, a coat on a peg, firelight from the right."""
    s = sc.s
    d = (f'M{f(x)},{f(bottom)} L{f(x)},{f(top + arch)} ' +
         ' '.join(f'L{f(x + w * u)},{f(top + arch - arch * math.sin(math.pi * u))}' for u in [i / 10 for i in range(1, 10)]) +
         f' L{f(x + w)},{f(top + arch)} L{f(x + w)},{f(bottom)} Z')
    s.path(d, s.linear([(0, '#3a241c'), (.6, '#6a3e24'), (1, '#a8683a')], x, top, x + w, bottom, user=True))
    inner, lay = sc.clipped(d)
    inner.rect(x, bottom - 9, w, 9, inner.linear([(0, '#5a4636'), (1, '#8a7258')], 0, bottom - 9, 0, bottom, user=True))
    for k in range(4):
        inner.line(x + k * 8 - 4, bottom - 9, x + k * 9 - 8, bottom, '#3a2c22', .35, .8)
    inner.line(x, bottom - 4.5, x + w, bottom - 4.2, '#3a2c22', .35, .8)
    inner.circle(x + w + 4, bottom - 16, 22, inner.radial([(0, '#ffcf7a', .8), (1, '#ffcf7a', 0)], x + w + 4, bottom - 16, 22, user=True))
    inner.rect(x + 5, top + 14, 9, .9, '#2a1a14')                                  # a peg rail
    inner.path(f'M{f(x + 7)},{f(top + 15)} q-2.6,9 -1.6,17 l6.4,0 q.8,-9 -1.4,-17 Z', '#7a5a34')
    inner.path(f'M{f(x + 17)},{f(bottom - 9)} l0,-9 q2.4,-2 4.8,0 l0,9 Z', '#4a5a6a')   # a pair of wellingtons
    lay()
    s.path(d, None, stroke='#2a1810', sw=.5)


def room1():
    R = Room(1, 'cottage', 11)
    sc, s, r = R.sc, R.s, R.sc.r
    sc.sky('#6d93b9', '#d9c6b0', '#f8d09a', 118, sun=(40, 40))
    sc.clouds(5, 12, 46)
    sc.down_(82, 5, '#9aa07c', far=.75, fields=5)
    sc.haze(72, 26, '#f6dfb8', .5)
    sc.down_(95, 4, '#8a9462', far=.45, fields=9, n=7)
    sc.treeline(103, ['#7c5a44', '#a06c42', '#c68a4c', '#e0b06c'], far=.35)
    sc.haze(92, 22, '#f6dfb8', .42)
    s.rect(-2, 104, RW + 4, 40, sc.down('#8c9c56', '#6c8040', 104, 140))
    # a hedge between the gardens
    for x in range(178, 262, 7):
        sc.mass(x + r.uniform(-2, 2), 114 + r.uniform(-2, 1), 6.5, 6, r.choice(GREEN[:3]), .9)
    s.rect(176, 116, 86, 8, sc.down('#47683a', '#35502c', 116, 124))

    # ---- the cobbler's, across the lane ----
    sc.stones(250, 86, 122, 51, '#d6c4a2', 3.6)
    sc.fade(250, 86, 122, 9, SHADOW, .34)
    sc.tiles([(262, 54), (360, 54), (381, 88), (241, 88)], '#96604a', 8)
    s.rect(240, 87, 142, 2.2, sc.down('#6a4636', '#4a3026', 87, 89.2), rx=.6)
    sc.stones(330, 40, 11, 17, '#c9b594', 2.6)
    s.rect(328.5, 38, 14, 3, '#8a7458', rx=.5, stroke=ink('#8a7458'), sw=.3)
    s.rect(333, 33.5, 5, 5, sc.across('#b5603a', 333, 338), rx=.6, stroke=ink('#b5603a'), sw=.3)
    # the shop window: boots on show
    s.rect(254.5, 99.5, 36, 29, dk('#d6c4a2', .35), rx=.6)
    s.rect(256, 101, 33, 26, '#2c3d33', rx=.5, stroke=ink('#2f4a3a'), sw=.4)
    s.rect(257.5, 102.5, 30, 23, s.linear([(0, '#fbd98a'), (1, '#c98a44')], 0, 102, 0, 126, user=True))
    for bx, c in ((260, '#5a3521'), (268, '#7d2a22'), (277, '#2c262b')):
        s.path(f'M{f(bx)},{f(123.5)} l0,-8 q0,-1.4 1.6,-1.4 l1.8,0 l.6,5 q4,.8 4.2,3.2 l0,1.2 Z', sc.ball(c, bx + 3, 119, 5), stroke=ink(c), sw=.25)
    s.rect(257.5, 123.4, 30, 2.1, '#6a4a30')
    for i in range(1, 4):
        s.rect(257.5 + 30 * i / 4 - .45, 102.5, .9, 23, '#2c3d33')
    s.rect(257.5, 110, 30, .8, '#2c3d33')
    s.line(259, 108, 266, 104, '#ffffff', .5, .45)
    s.rect(253, 128.4, 39, 2.4, sc.down('#e6d8ba', '#b8a482', 128.4, 130.8), rx=.5, stroke=ink('#c9b594', .4), sw=.3)
    sc.window(334, 102, 26, 20, 2, 2, glow='#f4c264', stone='#c9b594')
    # the board over the door
    s.rect(262, 89.6, 98, 8.4, sc.down('#35584a', '#274237', 89.6, 98), rx=1, stroke=ink('#2f4a3a'), sw=.4)
    sign_text(s, "J. TREDWELL  COBBLER", 311, 91.4, 4.6, '#e9c66a', sw=.5, centre=True)
    # its door, shut
    s.rect(294, 98, 30, 39, dk('#d6c4a2', .4))
    sc.planks(296, 100, 26, 37, '#6a4630', 4)
    s.rect(296, 100, 26, 37, None, stroke=ink('#6a4630'), sw=.45)
    s.rect(300, 104, 18, 11, s.linear([(0, '#3a4658'), (1, '#7d93a8')], 300, 104, 318, 115, user=True), stroke=ink('#6a4630'), sw=.35)
    s.rect(303, 107, 12, 5, '#f1e8d4', stroke='#8a7458', sw=.25)
    sign_text(s, 'CLOSED', 309, 108.2, 2.6, '#7a2020', sw=.3, centre=True)
    s.rect(293, 136.2, 32, 2, '#a89678', stroke=ink('#a89678', .4), sw=.3)
    # a boot on a bracket
    s.line(372, 93, 382, 93, '#2a2a2e', .9)
    s.line(378, 93, 378, 96, '#2a2a2e', .5)
    s.path('M375.5,96 l0,8.5 l-1,0 q-5,.4 -5.4,3.4 l0,1.4 l10.6,0 l0,-13.3 Z', sc.ball('#6a3a22', 376, 102, 7), stroke=ink('#6a3a22'), sw=.3)
    # the wandering gate, leaning on the door
    gate = Scene(5, Svg(RW, RH))
    for k in range(6):
        gate.picket(gate.s, 292 + k * 6.1, 110, 26, 2.6)
    for yy in (116, 130):
        gate.s.rect(290.5, yy, 35, 2.2, '#e4dac4', stroke=ink('#e4dac4', .4), sw=.25)
    gate.s.path('M292,131.6 L323,117.2 L324,119 L293,133.4 Z', '#ddd2ba', stroke=ink('#e4dac4', .4), sw=.25)
    s.path('M290,137 L327,137 L333,141 L296,141 Z', SHADOW, .25)
    s.group(gate.s, 'rotate(-5 308 137)')

    # ---- the lane ----
    lane = 'M-5,141 C80,139 200,140 260,138 C310,136.6 350,136.4 390,136 L390,192 L-5,192 Z'
    path_ground(sc, lane, '#c2ab88', '#8c775a', 136, 192)
    sc.pebbles(0, 384, 142, 192, 230, ['#a8926f', '#cbb894', '#8f7b5e', '#b8a07c'])
    for k in (0, 1):
        s.path(f'M-5,{162 + k * 14} C120,{158 + k * 14} 260,{152 + k * 12} 390,{146 + k * 10}', None, stroke='#6a5840', sw=2.4 + k, op=.3)
        s.path(f'M-5,{161 + k * 14} C120,{157 + k * 14} 260,{151 + k * 12} 390,{145 + k * 10}', None, stroke='#e6d4b0', sw=.6, op=.35)
    s.ellipse(238, 169, 24, 4.6, '#6a5840', .5)
    s.ellipse(238, 168.4, 22.5, 4, s.linear([(0, '#f2d8a8'), (1, '#8eaac4')], 0, 164, 0, 173, user=True))
    s.ellipse(232, 167.4, 9, 1.1, '#ffffff', .45)
    sc.tufts(0, 384, 139, 144, 70, GRASS, (2, 4.5))

    # ---- the cottage ----
    sc.stones(136, 6, 15, 34, '#d2bf9c', 2.8)
    s.rect(134, 4, 19, 3.6, sc.down('#b8a482', '#8a7458', 4, 7.6), rx=.6, stroke=ink('#8a7458'), sw=.3)
    for cx in (137.6, 144.6):
        s.rect(cx, -1, 4.6, 5.4, sc.across('#b5603a', cx, cx + 4.6), rx=.7, stroke=ink('#b5603a'), sw=.3)
    sc.stones(16, 64, 158, 58.5, '#e2d2b0', 3.5)
    s.rect(16, 117, 158, 5.5, '#8a7a62', .5)
    sc.fade(16, 64, 158, 13, SHADOW, .4)                                    # under the eaves
    sc.window(27, 86, 24, 19, 2, 2, glow='#f9cf7a', curtain='#c66a5a')
    sc.window(104, 86, 26, 19, 2, 2, glow='#f9cf7a', curtain='#c66a5a')
    # the doorway: a stone arch; what's behind is a piece, so the door can open
    D = DOOR1
    arch = [(D['x'] - 3.4, 122.5), (D['x'] - 3.4, D['top'] + 6)] + [(D['x'] - 3.4 + (D['w'] + 6.8) * u, D['top'] + 6 - 9.4 * math.sin(math.pi * u)) for u in [i / 12 for i in range(1, 12)]] + [(D['x'] + D['w'] + 3.4, D['top'] + 6), (D['x'] + D['w'] + 3.4, 122.5)]
    s.path(poly_d(arch), sc.across('#c9b594', D['x'] - 4, D['x'] + D['w'] + 4, .8), stroke=ink('#c9b594'), sw=.45)
    for i in range(1, 12, 2):
        u = i / 12
        ax, ay = D['x'] - 3.4 + (D['w'] + 6.8) * u, D['top'] + 6 - 9.4 * math.sin(math.pi * u)
        s.line(ax, ay, D['x'] + D['w'] / 2 + (ax - D['x'] - D['w'] / 2) * .82, ay + 3 * math.sin(math.pi * u) + .2, ink('#c9b594', .4), .3, .7)
    hallway(sc, D['x'], D['top'], D['bottom'], D['w'])
    door_leaf(sc, D['x'], D['top'], D['bottom'], D['w'], 0)
    s.rect(D['x'] - 4.5, 121.6, D['w'] + 9, 2.6, sc.down('#cdbfa2', '#9a8a6e', 121.6, 124.2), rx=.5, stroke=ink('#a89678', .4), sw=.3)
    # the water butt and its pipe
    s.rect(169.4, 66, 1.6, 34, sc.across('#3a3a40', 169.4, 171), stroke='#1a1a20', sw=.2)
    s.path('M163,101 Q161.6,111 163,122 L176,122 Q177.4,111 176,101 Z', sc.across('#6a4a30', 162, 177), stroke=ink('#6a4a30'), sw=.4)
    for yy in (104, 118):
        s.path(f'M162.6,{yy} Q169.5,{yy + 1.2} 176.4,{yy}', None, stroke='#2a2a2e', sw=.9)
    s.ellipse(169.5, 101, 6.5, 1.3, '#8eaac4', stroke=ink('#6a4a30'), sw=.3)
    # thatch, with an eyebrow over the little window
    roof = [(5, 71), (19, 43), (50, 26), (108, 22), (152, 28), (181, 50), (189, 71), (150, 66.5), (96, 68.5), (50, 67.5)]
    sc.thatch(roof, '#c99c58', 520)
    s.path(smooth_d([(5, 71), (50, 67.5), (96, 68.5), (150, 66.5), (189, 71), (187, 75), (150, 70.4), (96, 72.4), (50, 71.4), (7, 75)], True, .3),
           sc.down('#8a6432', '#5c4020', 67, 75), stroke=ink('#8a6432'), sw=.4)
    for x in range(8, 188, 3):
        yy = 69.5 + 1.6 * math.sin((x - 5) / 184 * math.pi * 2) * 0 + (2.0 if x < 30 or x > 165 else 0)
        s.line(x, yy - .6, x + r.uniform(-.4, .4), yy + 3, '#4a3218', .3, .5)
    # the ridge: a block of thatch laid over, cut in points, pegged with hazel
    ridge = [(30, 33)] + [(30 + i * 7.5, 25.5 + (2.2 if i % 2 else 0) + abs(i - 9) * .28) for i in range(19)]
    top = [(x, y) for x, y in [(165, 30), (152, 26.5), (108, 20.6), (50, 24.6), (30, 33)]]
    low = [(30 + i * 7.5, 30.5 + abs(i - 9.5) * .5 + (2.6 if i % 2 == 0 else 0)) for i in range(19)]
    s.path(smooth_d([(26, 36), (50, 24.4), (108, 20.4), (152, 26.4), (170, 34)], False) + ' ' + ' '.join(f'L{f(x)},{f(y)}' for x, y in low[::-1]) + ' Z',
           sc.down('#dcb46c', '#a8803c', 20, 36), stroke=ink('#c99c58'), sw=.4)
    s.path(smooth_d([(34, 31.2), (60, 27.4), (108, 24.6), (150, 29.4), (166, 34)], False), None, stroke='#6a4a24', sw=.5, op=.8)
    for x in range(38, 164, 8):
        yy = 25.2 + abs(x - 104) * .075
        s.line(x, yy + 1, x + 4, yy + 4, '#6a4a24', .35, .7)
        s.line(x + 4, yy + 1, x, yy + 4, '#6a4a24', .35, .7)
    brow = [(82, 58), (90, 47), (99, 43.5), (108, 47), (116, 58)]
    s.path(smooth_d(brow, False) + ' L116,60 L82,60 Z', sc.down('#d8b068', '#a47c3c', 43, 60), stroke=ink('#c99c58'), sw=.4)
    s.rect(90.6, 49.4, 16.8, 9.6, '#5c4020')
    s.rect(91.6, 50.2, 14.8, 8.4, s.linear([(0, '#fbd98a'), (1, '#e0a04c')], 0, 50, 0, 59, user=True), stroke='#f1e8d4', sw=.8)
    s.line(99, 50.2, 99, 58.6, '#f1e8d4', .8)
    s.path(smooth_d(brow, False), None, stroke='#6a4a24', sw=.7)
    # roses over the door, flowers along the wall
    rose_climb(sc, [(55, 119), (54.5, 111), (54, 103), (54.5, 95), (56, 88), (60, 82), (66, 78.4), (72, 77.4), (78, 78.4), (84, 82), (88.4, 88), (89.4, 95), (89.6, 103)], 3)
    for x, c, hh in ((20, '#e88ab0', 30), (25, '#f5f0f0', 24), (54, '#c34a6a', 0), (136, '#c34a6a', 31), (142, '#f2d36b', 25), (148, '#e88ab0', 29), (156, '#f5f0f0', 22)):
        if hh:
            spire(sc, x, 122.5, hh, c)
    for x in range(108, 132, 4):                                           # lavender under the window
        for k in range(5):
            xx = x + r.uniform(-2, 2)
            s.line(xx, 122.5, xx + r.uniform(-1.4, 1.4), 114 + r.uniform(0, 3), '#7c8a6a', .35)
            s.ellipse(xx + r.uniform(-1, 1), 113.6 + r.uniform(0, 3), .7, 1.5, r.choice(['#8a6cc0', '#a488d4', '#7458a8']))
    for x in range(28, 52, 4):
        sc.mass(x, 119.5 + r.uniform(-1, 1), 3.4, 2.8, r.choice(GREEN[1:3]), .9)
    sc.flowers(26, 52, 116, 121, 14, ['#f2d36b', '#f5f0f0', '#e88ab0'], (.6, 1.0))

    # ---- the garden ----
    lawn = 'M0,122.5 L201,122.5 L205,141 L0,142 Z'
    path_ground(sc, lawn, '#8aa055', '#62793a', 122, 142)
    s.path('M0,122.5 L201,122.5 L201.6,126 L0,127 Z', SHADOW, .2)                # the house's shadow on the grass
    sc.tufts(0, 200, 125, 141, 150, GRASS, (1.5, 3.5))
    sc.flowers(4, 196, 126, 139, 44, ['#f4f1e8', '#f2d36b', '#c79ad0', '#e88ab0'])
    for k, (x, y) in enumerate([(72, 125.2), (79, 128), (89, 130.6), (103, 132.6), (119, 134.6), (136, 137), (152, 139.6)]):
        s.ellipse(x + .6, y + .6, 5.6 + k * .3, 1.6 + k * .1, '#4a5a2c', .5)
        s.ellipse(x, y, 5.4 + k * .3, 1.5 + k * .1, sc.down('#d6c9ac', '#a99a7c', y - 1.5, y + 1.6), stroke=ink('#b9ab8e', .35), sw=.25)
    # the flowerpot by the door, red geraniums
    s.ellipse(98.4, 125, 8, 1.5, SHADOW, .3)
    s.path('M90,115.6 L102,115.6 L100.4,124.8 L91.6,124.8 Z', sc.across('#b5603a', 90, 102), stroke=ink('#b5603a'), sw=.4)
    s.rect(89.2, 114, 13.6, 2.6, sc.across('#c97448', 89, 103), rx=.7, stroke=ink('#b5603a'), sw=.35)
    for _ in range(7):
        sc.mass(r.uniform(91, 101), r.uniform(109, 113.5), 2.6, 2.2, r.choice(GREEN[1:3]), .9)
    for _ in range(9):
        x, y = r.uniform(90.5, 101.5), r.uniform(105.5, 112)
        s.circle(x, y, 1.25, sc.ball(r.choice(['#d6303f', '#e8414f', '#b8222f']), x, y, 1.25), stroke='#7a1420', sw=.2)

    # ---- the apple tree on the verge ----
    s.path(smooth_d(lump(246, 133.5, 34, 4.6, r, 24, .1, .05)), SHADOW, .26)
    sc.trunk(222, 130, 90, 7.5, 4.6, '#6a503a', lean=2)
    sc.branch(224, 96, 208, 80, 3.4, 1.6, '#6a503a')
    sc.branch(224, 94, 240, 78, 3.2, 1.6, '#6a503a')
    sc.canopy(224, 70, 35, 27, APPLE, 10, 110, fruit=(['#c0392b', '#d9632b', '#e5b13a'], 16))
    for x, y in ((214, 129.6), (229, 130.4), (236, 129)):                       # windfalls
        s.circle(x, y, 1.2, sc.ball('#c0392b', x, y, 1.2), stroke='#7a1420', sw=.2)

    sc.litter(0, 384, 143, 190, 110, AUTUMN)
    sc.litter(196, 252, 126, 134, 16, AUTUMN)
    # the long shadows of late afternoon
    sc.shadow([(0, 142), (204, 141), (214, 146), (0, 147.5)], .2)
    sc.rays(-20, -30, 5, .06)
    sc.fade(0, 168, RW, 24, '#20160c', .32, up=True)
    sc.vignette(.3)

    # ---- pieces ----
    fp = R.piece('fence', 0, 124, 206, 20, 138)
    for x in list(range(2, 138, 6)) + list(range(167, 201, 6)):
        fp.picket(fp.s, x, 127, 14)
    for x0, w in ((0, 141), (165, 39)):
        for yy in (131, 137.4):
            fp.s.rect(x0, yy, w, 1.9, fp.down('#f0e8d6', '#c9bea6', yy, yy + 1.9), stroke=ink('#f0e8d6', .4), sw=.2)
    for x in (139.5, 161.5):
        fp.s.rect(x, 125.4, 4.4, 17.2, fp.across('#e4dac4', x, x + 4.4), rx=.6, stroke=ink('#e4dac4', .45), sw=.3)
        fp.s.rect(x - .6, 124.4, 5.6, 2.2, '#f6f0e2', rx=.7, stroke=ink('#e4dac4', .45), sw=.3)
    fp.s.rect(143.6, 129.4, 3, 1.2, '#3a3a40')
    fp.s.rect(143.6, 136.4, 3, 1.2, '#3a3a40')
    # the door, at four angles: 0 is shut (the same as in the picture)
    for i, ang in enumerate((0, 30, 60, 84)):
        dp = R.piece(f'door-{i}', 55, 76, 34, 49, 0)
        hallway(dp, D['x'], D['top'], D['bottom'], D['w'])
        if ang:
            dp.s.path(f"M{D['x']},{D['bottom']} L{D['x'] + D['w'] * math.cos(math.radians(ang)) + 2},{D['bottom']} L{D['x'] + 2},{D['bottom'] - 7 * math.sin(math.radians(ang))} Z", SHADOW, .35)
        door_leaf(dp, D['x'], D['top'], D['bottom'], D['w'], ang)
    return R



# ------------------------------------------------------------------ room 2: the High Street
def bricks(sc, x, y, w, h, base='#a85a42', k=1.0):
    s, r = sc.s, sc.r
    s.rect(x, y, w, h, base)
    row, yy = 0, y
    while yy < y + h - .3:
        xx = x - (2.6 if row % 2 else 0)
        while xx < x + w:
            a, b = max(xx, x), min(xx + 5.2, x + w)
            if b - a > 1 and r.random() < .3:
                s.rect(a, yy, b - a, 2.1, r.choice(['#d08a60', '#7a3a2c', '#b86a4a', '#8a4a3a']), r.uniform(.25, .5))
            if xx > x:
                s.line(xx, yy, xx, yy + 2.1, dk(base, .35), .3, .7)
            xx += 5.2
        s.line(x, yy, x + w, yy, dk(base, .35), .3, .7)
        yy += 2.1
        row += 1
    s.rect(x, y, w, h, s.linear([(0, LIGHT, .16 * k), (.45, LIGHT, 0), (.55, DARK, 0), (1, DARK, .24 * k)], x, 0, x + w, 0, user=True))


def timber(sc, x, y, w, h, beams='#3a2a22', plaster='#efe4cc', bay=15):
    s = sc.s
    s.rect(x, y, w, h, s.linear([(0, lit(plaster, .3)), (1, dk(plaster, .12))], 0, y, 0, y + h, user=True))
    s.rect(x, y, w, h, s.linear([(0, LIGHT, .12), (.5, LIGHT, 0), (.5, DARK, 0), (1, DARK, .22)], x, 0, x + w, 0, user=True))
    def beam(x0, y0, x1, y1, t=2.4):
        dx, dy = x1 - x0, y1 - y0
        L = math.hypot(dx, dy) or 1
        nx, ny = -dy / L * t / 2, dx / L * t / 2
        s.path(poly_d([(x0 + nx, y0 + ny), (x1 + nx, y1 + ny), (x1 - nx, y1 - ny), (x0 - nx, y0 - ny)]), beams, stroke=ink(beams, .4), sw=.25)
        s.line(x0 + nx * .5, y0 + ny * .5, x1 + nx * .5, y1 + ny * .5, lit(beams, .25), .3, .6)
    n = int(w / bay)
    for k in range(n + 1):
        beam(x + w * k / n, y, x + w * k / n, y + h)
    for yy in (y + 1.2, y + h * .5, y + h - 1.2):
        beam(x, yy, x + w, yy, 2.8)
    for k in range(0, n, 2):
        beam(x + w * k / n, y + 1.5, x + w * (k + 1) / n, y + h * .5, 1.8)
        beam(x + w * (k + 2) / n if k + 2 <= n else x + w, y + h * .5, x + w * (k + 1) / n, y + h - 1.5, 1.8)


def cobbles(sc, poly, n, colours, y0, y1):
    """Cobbles in rows that get bigger towards us, inside a ground shape."""
    s, r = sc.s, sc.r
    inner, lay = sc.clipped(poly)
    y = y0
    while y < y1:
        t = (y - y0) / (y1 - y0)
        q = 1.5 + t * 2.6
        x = r.uniform(-q, 0)
        while x < RW + q:
            c = r.choice(colours)
            inner.ellipse(x, y, q * .94, q * .5, c, stroke=dk(c, .5), sw=.3)
            if r.random() < .3:
                inner.ellipse(x - q * .28, y - q * .14, q * .42, q * .16, lit(c, .5), .55)
            x += q * 2.05 * r.uniform(.92, 1.1)
        y += q * 1.04
    lay()


def cottage_far(sc, x, y, w, h, wall, roof, lit_win=True, far=.35):
    """A little house down the hill, softened by distance."""
    s = sc.s
    wc, rc = mix(wall, '#f3dcb8', far), mix(roof, '#f3dcb8', far)
    s.rect(x, y, w, h, sc.across(wc, x, x + w, .7), stroke=ink(wc, .3), sw=.25)
    s.path(poly_d([(x - 1.6, y + .4), (x + w * .5, y - h * .5), (x + w + 1.6, y + .4)]), sc.down(lit(rc, .2), dk(rc, .15), y - h * .5, y), stroke=ink(rc, .35), sw=.25)
    if lit_win:
        for k in (.22, .62):
            s.rect(x + w * k, y + h * .28, w * .18, h * .26, mix('#f8c868', '#f3dcb8', far * .5), stroke=ink(wc, .3), sw=.2)
    s.rect(x + w * .7, y - h * .52, w * .12, h * .3, mix('#8a7458', '#f3dcb8', far))


def pillar_box(sc, x, base):
    s = sc.s
    s.ellipse(x + 3, base + .4, 8, 1.5, SHADOW, .3)
    s.rect(x - 4.4, base - 3, 8.8, 3.2, sc.across('#2a2a2e', x - 4.4, x + 4.4), rx=.5)
    s.rect(x - 4, base - 21, 8, 18.4, sc.across('#c8242c', x - 4, x + 4), stroke=ink('#c8242c'), sw=.4)
    s.path(f'M{f(x - 4.8)},{f(base - 21)} Q{f(x)},{f(base - 27)} {f(x + 4.8)},{f(base - 21)} Z', sc.across('#c8242c', x - 4.8, x + 4.8), stroke=ink('#c8242c'), sw=.4)
    s.rect(x - 4.8, base - 21.6, 9.6, 1.6, sc.across('#a81c24', x - 4.8, x + 4.8), rx=.6, stroke=ink('#c8242c'), sw=.3)
    s.rect(x - 2.6, base - 18.6, 5.2, 1.3, '#1a1014', rx=.3)
    s.rect(x - 2.2, base - 15.4, 4.4, 4.6, '#f1e8d4', stroke=ink('#c8242c'), sw=.25)
    s.line(x - 1.4, base - 14, x + 1.4, base - 14, '#3a2a22', .3)
    s.line(x - 1.4, base - 12.6, x + 1.4, base - 12.6, '#3a2a22', .3)
    s.line(x - 2.9, base - 20, x - 2.9, base - 4, lit('#c8242c', .5), .5, .6)


def room2():
    R = Room(2, 'highstreet', 22)
    sc, s, r = R.sc, R.s, R.sc.r
    sc.sky('#6a90b8', '#d8c4ae', '#f8cf98', 116, sun=(196, 46))
    sc.clouds(5, 10, 40)
    sc.down_(80, 5, '#9aa07c', far=.8, fields=4)
    sc.haze(70, 28, '#f6dfb8', .5)
    sc.treeline(96, ['#7c5a44', '#a06c42', '#c68a4c', '#e0b06c'], far=.5)
    sc.haze(84, 26, '#f6dfb8', .45)
    # the village going on down the hill: the church spire, roofs, lit windows
    s.path('M233,26 L237.4,4 L241.8,26 Z', sc.across('#a89c8a', 233, 242), stroke=ink('#a89c8a', .35), sw=.3)
    s.rect(231, 26, 13, 60, sc.across('#bcae96', 231, 244), stroke=ink('#bcae96', .35), sw=.3)
    s.rect(235, 34, 5, 9, '#4a4658', rx=2)
    for x, y, w, h, wall, roof in ((146, 82, 17, 16, '#e3d2b0', '#7a5546'), (130, 88, 20, 20, '#d9c7a4', '#6b4b3a'),
                                   (226, 84, 16, 14, '#cdb994', '#7a5546'), (240, 90, 22, 20, '#e0cba6', '#8a6450'),
                                   (168, 86, 15, 13, '#d4bf9a', '#6b4b3a'), (206, 87, 17, 13, '#e3d2b0', '#8a6450'),
                                   (184, 90, 20, 12, '#d9c7a4', '#7a5546')):
        cottage_far(sc, x, y, w, h, wall, roof, far=.5 if y < 88 else .3)
    sc.haze(82, 34, '#f6dfb8', .4)
    # the street
    street = 'M-5,131 L128,129 L160,113 L228,113 L256,131 L390,134 L390,192 L-5,192 Z'
    path_ground(sc, street, '#7d6f62', '#54483e', 112, 192)
    cobbles(sc, street, 0, ['#a89782', '#c4b49a', '#8c7c68', '#b5a48c', '#9a8a94'], 113, 194)
    s.path('M150,192 Q176,168 190,150 L200,150 Q214,168 250,192 Z', sc.down('#8c9c56', '#62793a', 150, 192), .9)
    sc.tufts(150, 250, 160, 192, 60, GRASS, (2, 5))

    # ---- the post office ----
    bricks(sc, 0, 58, 124, 73)
    sc.fade(0, 58, 124, 9, SHADOW, .36)
    sc.tiles([(-8, 24), (116, 24), (132, 60), (-8, 60)], '#5c5a66', 8)
    s.rect(-8, 59, 141, 2.2, sc.down('#4a4854', '#34323c', 59, 61.2), rx=.5)
    bricks(sc, 92, 8, 12, 18, '#9a5240')
    s.rect(90.6, 6, 14.8, 3, '#7a6a5a', rx=.5, stroke=ink('#7a6a5a'), sw=.3)
    sc.window(18, 36, 15, 13, 2, 2, glow=None, stone='#8a8894', lintel=False)
    s.rect(3, 62.5, 118, 12, sc.down('#b82a30', '#8e1c24', 62.5, 74.5), rx=1, stroke=ink('#a3262d'), sw=.45)
    s.rect(4.4, 63.8, 115.2, 9.4, None, stroke='#f2e2b4', sw=.35)
    sign_text(s, 'POST OFFICE', 62, 65.2, 6.6, '#f6e8c0', sw=.8, centre=True)
    # the bow window: stamps, string, postcards, and the pickled onions
    s.path('M8,126 L8,84 Q36,75 64,84 L64,126 Z', sc.across('#f1e8d4', 8, 64, .6), stroke=ink('#f1e8d4', .45), sw=.45)
    glass = 'M11.5,122 L11.5,87 Q36,79.4 60.5,87 L60.5,122 Z'
    s.path(glass, s.linear([(0, '#fbdc92'), (1, '#c98e4a')], 0, 82, 0, 122, user=True))
    inner, lay = sc.clipped(glass)
    for k in range(6):
        inner.rect(13.5 + k * 7.8, 89, 6, 4.4, r.choice(['#c8424f', '#3e6a9a', '#e3a53a', '#4f8a5c', '#f1e8d4']), stroke='#3a2a22', sw=.2)
    for row in range(2):
        for k in range(5):
            jx, jy = 14 + k * 9.4, 99 + row * 11
            inner.rect(jx, jy, 6.4, 8.4, inner.linear([(0, '#f4f0d8', .95), (1, '#cfc89a', .95)], jx, 0, jx + 6.4, 0, user=True), rx=1.2, stroke='#6a6a4a', sw=.25)
            for _ in range(5):
                inner.circle(jx + r.uniform(1.4, 5), jy + r.uniform(2.6, 7), 1.05, '#fbf8ea', stroke='#b0aa80', sw=.15)
            inner.rect(jx + .6, jy - 1.3, 5.2, 1.8, '#c8424f' if row == 0 else '#3e6a9a', rx=.4)
        inner.rect(11, 107.6 + row * 11, 50, 1.4, '#7a5a3a')
    inner.path('M11,86 L61,86 L61,91 L11,95 Z', SHADOW, .2)
    lay()
    for k in range(1, 4):
        xx = 11.5 + 49 * k / 4
        s.line(xx, 85.4 - 2.4 * math.sin(math.pi * k / 4), xx, 122, '#f1e8d4', 1.3)
    s.path('M11.5,104 L60.5,104', None, stroke='#f1e8d4', sw=1.1)
    s.line(14, 100, 26, 90, '#ffffff', .6, .4)
    s.rect(5.6, 121.6, 60.8, 5.6, sc.down('#f6efe0', '#cfc4a8', 121.6, 127.2), rx=.8, stroke=ink('#f1e8d4', .45), sw=.4)
    # the red door, and its hatch
    s.rect(72.6, 84.6, 24.8, 46.6, dk('#a85a42', .45))
    s.rect(74, 86, 22, 45, sc.across('#b82a30', 74, 96, .8), stroke=ink('#a3262d'), sw=.45)
    for (px, py, pw, ph) in ((76.5, 112, 7.6, 15), (87.9, 112, 7.6, 15)):
        s.rect(px, py, pw, ph, None, stroke=dk('#b82a30', .35), sw=.5)
        s.line(px + .4, py + .5, px + pw - .4, py + .5, lit('#b82a30', .3), .3, .7)
    s.rect(77, 91, 16, 13.6, '#f1e8d4', rx=.5, stroke=ink('#a3262d'), sw=.4)                 # the hatch
    s.rect(78.2, 92.2, 13.6, 11.2, s.linear([(0, '#5a3a2a'), (1, '#8a5a3a')], 0, 92, 0, 104, user=True))   # inside, open: Mrs Pettigrew stands there (the game draws her)
    s.circle(86, 95, 7, s.radial([(0, '#ffd890', .35), (1, '#ffd890', 0)], 86, 95, 7, user=True))         # her lamp, somewhere behind
    s.rect(75.6, 104.4, 18.8, 1.9, sc.down('#f6efe0', '#b8a888', 104.4, 106.3), rx=.4, stroke=ink('#f1e8d4', .45), sw=.3)
    s.circle(93.4, 109.4, .9, '#e7c066', stroke=ink('#e7c066', .5), sw=.2)
    s.rect(72, 130.4, 26, 2.2, sc.down('#cdbfa2', '#9a8a6e', 130.4, 132.6), rx=.4, stroke=ink('#a89678', .4), sw=.3)
    # a lamp on a bracket, the pillar box
    s.line(124, 78, 131, 78, '#2a2a2e', .8)
    s.path('M129,78.6 l4,0 l1,6 l-6,0 Z', '#f8d078', stroke='#2a2a2e', sw=.45)
    s.circle(131, 82, 7, s.radial([(0, '#ffe9a8', .6), (1, '#ffe9a8', 0)], 131, 82, 7, user=True))
    pillar_box(sc, 109, 133)

    # ---- the Half-Crowned Hare ----
    s.rect(264, 96, 126, 36, sc.across('#cdb994', 264, 390, .5))
    sc.stones(264, 118, 126, 14, '#b8a688', 3)
    timber(sc, 262, 52, 132, 46)
    timber(sc, 266, 98, 124, 22, bay=15.5)
    s.rect(260.5, 96.4, 135, 2.8, sc.down('#4a362c', '#2a1e18', 96.4, 99.2), stroke='#1a1210', sw=.25)        # the jetty
    sc.fade(264, 99.2, 126, 6, SHADOW, .35)
    sc.tiles([(252, 22), (396, 22), (400, 54), (246, 54)], '#8a5040', 7)
    s.rect(245, 53, 156, 2.3, sc.down('#5a3a2e', '#3a2620', 53, 55.3), rx=.5)
    bricks(sc, 348, 4, 14, 20, '#9a5240')
    s.rect(346.4, 2, 17.2, 3, '#7a6a5a', rx=.5, stroke=ink('#7a6a5a'), sw=.3)
    sc.fade(262, 55.3, 132, 7, SHADOW, .34)
    for wx, wy, ww, wh in ((276, 64, 22, 18), (322, 64, 22, 18), (366, 64, 18, 18)):
        sc.window(wx, wy, ww, wh, 2, 2, frame='#3a2a22', glow='#f6c468', stone='#a89678', lintel=False, sill=False)
    sc.window(274, 104, 22, 16, 2, 2, frame='#3a2a22', glow='#f6c468', stone='#a89678', lintel=False)
    sc.window(346, 104, 26, 16, 2, 2, frame='#3a2a22', glow='#f6c468', stone='#a89678', lintel=False)
    s.path('M306,132 L306,108 Q318,97 330,108 L330,132 Z', '#3a2a22', stroke='#1a1210', sw=.4)
    s.path('M308,132 L308,109 Q318,100 328,109 L328,132 Z', sc.across('#6a3a2a', 308, 328, .9), stroke=ink('#6a3a2a'), sw=.35)
    s.line(318, 102.4, 318, 132, dk('#6a3a2a', .4), .4)
    s.circle(324.4, 120, .9, '#e7c066')
    s.rect(304, 131.2, 28, 2, sc.down('#cdbfa2', '#9a8a6e', 131.2, 133.2), rx=.4, stroke=ink('#a89678', .4), sw=.3)
    # the bracket the sign swings from (the sign itself moves, so the game draws it)
    s.path('M262,60 L238,60 L238,64 L242,64 L242,62.4 L262,62.4 Z', '#2a2a2e', stroke='#141418', sw=.25)
    s.path('M262,74 Q248,72 246,62.4', None, stroke='#2a2a2e', sw=1)
    s.path('M240,60 q-4,-1 -3,-4.6 q1.6,-2.6 3.6,-.6', None, stroke='#2a2a2e', sw=.7)
    # a bicycle against the wall, a bench
    s.ellipse(280, 137.6, 14, 1.4, SHADOW, .3)
    for wx in (271, 289):
        s.circle(wx, 131, 6, None, stroke='#2a2a2e', sw=.9)
        s.circle(wx, 131, 5.2, None, stroke='#8a8a92', sw=.3)
        for k in range(6):
            s.line(wx, 131, wx + 5.4 * math.cos(k * math.pi / 3 + .2), 131 + 5.4 * math.sin(k * math.pi / 3 + .2), '#6a6a72', .2, .8)
    for (a, b, c, d) in ((271, 131, 277, 122), (277, 122, 286, 122), (286, 122, 289, 131), (277, 122, 280.6, 131), (280.6, 131, 286, 122), (286, 122, 285, 118.6), (277, 122, 276.4, 119.4)):
        s.line(a, b, c, d, '#3e6a9a', 1.0)
    s.line(283, 118.6, 287.6, 118.4, '#2a2a2e', .9)
    s.rect(274, 118.4, 5, 1.4, '#4a2e1f', rx=.6)
    s.ellipse(358, 141.4, 16, 1.6, SHADOW, .3)
    for bx in (346, 370):
        s.rect(bx, 131.6, 1.8, 9.4, sc.across('#6a4a30', bx, bx + 1.8), stroke=ink('#6a4a30'), sw=.25)
    s.rect(342, 130, 33, 2.4, sc.down('#8a6444', '#5a3e28', 130, 132.4), rx=.5, stroke=ink('#6a4a30'), sw=.3)
    s.rect(342, 123.6, 33, 2, sc.down('#8a6444', '#5a3e28', 123.6, 125.6), rx=.5, stroke=ink('#6a4a30'), sw=.3)
    # shadows across the cobbles, leaves
    sc.shadow([(0, 131), (124, 129.4), (150, 135), (0, 138)], .2)
    sc.shadow([(262, 131.4), (390, 134), (390, 141), (282, 137)], .2)
    sc.litter(0, 384, 132, 190, 90, AUTUMN)
    sc.fade(0, 168, RW, 24, '#20160c', .32, up=True)
    sc.vignette(.3)

    # ---- piece: the post office door, with its hatch open: drawn over
    # Mrs Pettigrew, who stands behind it, so she shows only through the hatch.
    # Each outline goes round, then round its hole the other way: a hole.
    def holed(x, y, w, h, hx, hy, hw, hh):
        return (f'M{x},{y} L{x + w},{y} L{x + w},{y + h} L{x},{y + h} Z '
                f'M{hx},{hy} L{hx},{hy + hh} L{hx + hw},{hy + hh} L{hx + hw},{hy} Z')
    dp = R.piece('postdoor', 72, 84, 27, 49, 130)
    ds = dp.s
    hole = (78.2, 92.2, 13.6, 11.2)
    ds.path(holed(72.6, 84.6, 24.8, 46.6, *hole), dk('#a85a42', .45))
    ds.path(holed(74, 86, 22, 45, *hole), dp.across('#b82a30', 74, 96, .8), stroke=ink('#a3262d'), sw=.45)
    for (px, py, pw, ph) in ((76.5, 112, 7.6, 15), (87.9, 112, 7.6, 15)):
        ds.rect(px, py, pw, ph, None, stroke=dk('#b82a30', .35), sw=.5)
        ds.line(px + .4, py + .5, px + pw - .4, py + .5, lit('#b82a30', .3), .3, .7)
    ds.path(holed(77, 91, 16, 13.6, *hole), '#f1e8d4', stroke=ink('#a3262d'), sw=.4)          # the hatch's frame
    ds.rect(91.8, 92.2, 1.2, 11.2, '#d9c7a4', stroke='#8a7458', sw=.2)                          # its shutter, slid back
    ds.rect(75.6, 104.4, 18.8, 1.9, dp.down('#f6efe0', '#b8a888', 104.4, 106.3), rx=.4, stroke=ink('#f1e8d4', .45), sw=.3)   # the ledge
    ds.circle(93.4, 109.4, .9, '#e7c066', stroke=ink('#e7c066', .5), sw=.2)

    # ---- piece: the signpost. All three arms say NOWHERE ----
    fp = R.piece('signpost', 162, 100, 66, 56, 152)
    ps = fp.s
    ps.ellipse(198, 152.6, 9, 1.4, SHADOW, .3)
    ps.rect(193.4, 106, 3.2, 46.4, fp.across('#f1ece0', 193.4, 196.6), stroke=ink('#f1ece0', .45), sw=.3)
    ps.rect(192.6, 146, 4.8, 6.4, fp.across('#2a2a2e', 192.6, 197.4))
    ps.circle(195, 104.4, 2.2, fp.ball('#2a2a2e', 195, 104.4, 2.2))
    for yy, x0, x1, point in ((108.6, 196, 224, 1), (116.6, 166, 194, -1), (124.6, 196, 222, 1)):
        tip = x1 + 4 if point > 0 else x0 - 4
        pts = ([(x0, yy), (x1, yy), (tip, yy + 3), (x1, yy + 6), (x0, yy + 6)] if point > 0 else
               [(x1, yy), (x0, yy), (tip, yy + 3), (x0, yy + 6), (x1, yy + 6)])
        ps.path(poly_d(pts), fp.down('#fbf6ea', '#d9d0bc', yy, yy + 6), stroke='#2a2a2e', sw=.4)
        sign_text(ps, 'NOWHERE', (x0 + x1) / 2, yy + 1.5, 3.2, '#2a2a2e', sw=.42, centre=True)
    return R



# ------------------------------------------------------------------ room 3: the Green
def lancet(sc, x, y, w, h, stone='#cdb994'):
    s = sc.s
    def arch(x0, y0, ww, hh):
        return f'M{f(x0)},{f(y0 + hh)} L{f(x0)},{f(y0 + ww * .7)} Q{f(x0)},{f(y0 + ww * .15)} {f(x0 + ww / 2)},{f(y0)} Q{f(x0 + ww)},{f(y0 + ww * .15)} {f(x0 + ww)},{f(y0 + ww * .7)} L{f(x0 + ww)},{f(y0 + hh)} Z'
    s.path(arch(x - 1.6, y - 1.8, w + 3.2, h + 2.6), sc.across(lit(stone, .15), x - 2, x + w + 2), stroke=ink(stone), sw=.35)
    s.path(arch(x, y, w, h), s.linear([(0, '#3a4a7a'), (.5, '#6a5a9a'), (1, '#2a3050')], x, y, x + w, y + h, user=True), stroke=ink('#3a4a7a'), sw=.3)
    for k, c in ((.3, '#c8424f'), (.55, '#e3a53a'), (.78, '#4f8a5c')):
        s.rect(x + w * .2, y + h * k, w * .6, h * .12, c, .55)
    s.line(x + w / 2, y + 1, x + w / 2, y + h, '#1a1a2a', .4)
    s.line(x + .6, y + h * .2, x + w * .4, y + h * .08, '#ffffff', .4, .35)


def gravestone(sc, x, base, h, w=4.4, lean=0.0):
    s = sc.s
    c = '#a8a498'
    t = f'rotate({f(lean)} {f(x)} {f(base)})'
    g = Svg(RW, RH)
    g.path(f'M{f(x - w / 2)},{f(base)} L{f(x - w / 2)},{f(base - h + w / 2)} Q{f(x)},{f(base - h - w * .3)} {f(x + w / 2)},{f(base - h + w / 2)} L{f(x + w / 2)},{f(base)} Z',
           g.linear([(0, lit(c, .3)), (1, dk(c, .3))], x - w / 2, 0, x + w / 2, 0, user=True), stroke=ink(c), sw=.3)
    g.ellipse(x - w * .1, base - h * .3, w * .3, h * .16, '#6a8a4a', .5)
    s.group(g, t)


def room3():
    R = Room(3, 'green', 33)
    sc, s, r = R.sc, R.s, R.sc.r
    sc.sky('#6c92b8', '#d9c5b0', '#f8d09a', 122, sun=(168, 46))
    sc.clouds(5, 10, 44)
    sc.down_(84, 5, '#9aa07c', far=.75, fields=5)
    sc.haze(74, 28, '#f6dfb8', .5)
    sc.down_(100, 4, '#8a9462', far=.45, fields=8, n=7)
    sc.treeline(108, ['#7c5a44', '#a06c42', '#c68a4c', '#e0b06c'], far=.35)
    sc.haze(96, 24, '#f6dfb8', .42)
    s.rect(-2, 110, RW + 4, 84, sc.down('#8fa258', '#55702f', 110, 192))
    # mown stripes
    for k in range(9):
        x0 = -40 + k * 56
        s.path(f'M{x0 + 60},126 L{x0 + 82},126 L{x0 + 40},192 L{x0 - 10},192 Z', LIGHT, .07)

    # ---- St Aldhelm's ----
    sc.stones(226, 72, 160, 48, '#d8c8a6', 3.6)
    sc.fade(226, 72, 160, 8, SHADOW, .34)
    sc.tiles([(222, 44), (390, 44), (390, 74), (214, 74)], '#5c5a66', 7)
    s.rect(213, 73, 178, 2.2, sc.down('#4a4854', '#34323c', 73, 75.2), rx=.5)
    for x in (240, 264, 364):
        lancet(sc, x, 86, 9, 24)
    for x in (232, 254, 278, 358):                                              # buttresses
        s.path(f'M{x},120 L{x},92 L{x + 4},86 L{x + 4},120 Z', sc.across('#cdbd9c', x, x + 4), stroke=ink('#cdbd9c'), sw=.3)
    sc.stones(296, 18, 56, 102, '#dccdaa', 3.8)
    for k in range(5):                                                         # battlements
        bx = 294 + k * 12.4
        sc.stones(bx, 10, 9.4, 8.4, '#dccdaa', 2.8)
        s.rect(bx, 10, 9.4, 8.4, None, stroke=ink('#dccdaa'), sw=.3)
    s.rect(293, 17.4, 62, 2.4, sc.down('#e6d8ba', '#b8a482', 17.4, 19.8), rx=.4, stroke=ink('#cdbd9c'), sw=.3)
    s.rect(296, 18, 56, 102, None, stroke=ink('#dccdaa'), sw=.4)
    # the clock: its face only (the hands run backwards, so the game draws them)
    s.circle(324.6, 44.6, 11.6, SHADOW, .3)
    s.circle(324, 44, 11.4, sc.ball('#3a3a44', 324, 44, 11.4), stroke='#1a1a20', sw=.4)
    s.circle(324, 44, 9.6, sc.ball('#f6eedc', 324, 44, 9.6, .5))
    for k in range(12):
        a = k * math.pi / 6
        s.line(324 + math.sin(a) * 7.6, 44 - math.cos(a) * 7.6, 324 + math.sin(a) * 9, 44 - math.cos(a) * 9, '#2a2a2e', .9 if k % 3 == 0 else .45)
    # the belfry, open, the bell just seen
    s.path('M314.4,80 L314.4,64 Q324,53 333.6,64 L333.6,80 Z', sc.across('#cdbd9c', 314, 334), stroke=ink('#cdbd9c'), sw=.35)
    s.path('M316,80 L316,64.6 Q324,55.6 332,64.6 L332,80 Z', '#2a2430')
    s.path('M320.4,74 Q320.6,66 324,65 Q327.4,66 327.6,74 L329,76 L319,76 Z', sc.ball('#b08a3a', 324, 70, 6), stroke='#5a4418', sw=.3)
    for yy in (68, 72, 76):
        s.line(316, yy, 332, yy + 1.2, '#4a4450', .7, .7)
    s.path('M318,120 L318,100 Q324,93 330,100 L330,120 Z', sc.across('#5a3a2a', 318, 330), stroke=ink('#5a3a2a'), sw=.35)
    lancet(sc, 304, 84, 5, 12)
    lancet(sc, 339, 84, 5, 12)
    # the churchyard: stones leaning together, the wall
    for x, h, ln in ((246, 9, -6), (252, 7.4, 5), (270, 8.6, -3), (286, 7, 8), (345, 8, -5)):
        gravestone(sc, x, 119, h, 4.2, ln)
    sc.trunk(372, 120, 92, 5, 3, '#4a3426', roots=False, bark=3)
    sc.canopy(372, 84, 17, 30, DKGREEN, 8, 50)                                 # the yew: not even the rooks sit in it
    sc.stones(182, 116, 204, 12, '#c9b896', 3.0)
    for x in range(182, 386, 7):
        s.rect(x, 114.4, 6.6, 2.4, sc.down('#e0d2b4', '#b0a080', 114.4, 116.8), rx=1, stroke=ink('#c9b896', .4), sw=.25)
    s.rect(182, 127, 204, 3, SHADOW, .22)
    # the lychgate, chained
    for x in (205.5, 232):
        s.rect(x, 96, 2.8, 32, sc.across('#5a4030', x, x + 2.8), stroke=ink('#5a4030'), sw=.3)
    s.rect(208, 110, 24.4, 18, '#2a2430', .55)
    for x in range(210, 232, 4):
        s.rect(x, 111, 1.6, 17, sc.across('#6a4a34', x, x + 1.6), stroke=ink('#5a4030'), sw=.2)
    s.rect(207.6, 110, 25, 2, sc.down('#7a5a40', '#4a3424', 110, 112), stroke=ink('#5a4030'), sw=.25)
    s.rect(207.6, 120, 25, 1.8, sc.down('#7a5a40', '#4a3424', 120, 121.8), stroke=ink('#5a4030'), sw=.25)
    s.path('M214,115 q6,3.6 12,0', None, stroke='#c9ced6', sw=.7)
    s.circle(220, 117.4, 1.3, '#e7c066', stroke='#5a4418', sw=.25)
    s.path('M199,97.4 L220,84 L241,97.4 L238,97.4 L220,86.6 L202,97.4 Z', '#4a3424', stroke='#2a1e18', sw=.3)
    sc.tiles([(213, 85.6), (227, 85.6), (242, 97), (198, 97)], '#8a5040', 4)
    s.path('M198,97 L220,83 L242,97', None, stroke=ink('#8a5040'), sw=.5)
    # the parish noticeboard
    for x in (176.4, 194):
        s.rect(x, 108, 1.9, 21, sc.across('#3e5a48', x, x + 1.9), stroke=ink('#3e5a48'), sw=.25)
    s.rect(173, 105, 26, 17, sc.down('#476a54', '#2f4a3a', 105, 122), rx=1, stroke=ink('#3e5a48'), sw=.4)
    s.rect(174.6, 106.6, 22.8, 13.8, '#2a3a30')
    for (px, py, pw, ph) in ((175.6, 107.4, 9.4, 6), (186.2, 107.4, 10.2, 6), (175.6, 114.2, 9.4, 5.4), (186.2, 114.2, 10.2, 5.4)):
        s.rect(px, py, pw, ph, '#f6efdc', stroke='#b8a888', sw=.2)
        for k in range(3):
            s.line(px + 1, py + 1.3 + k * 1.4, px + pw - 1.4, py + 1.3 + k * 1.4, '#6a6258', .25, .8)
    s.path('M171,105 L186,101 L201,105 Z', sc.down('#476a54', '#2f4a3a', 101, 105), stroke=ink('#3e5a48'), sw=.35)

    # ---- the green ----
    path = 'M-5,150 C60,146 150,140 212,128 L238,128 C262,150 300,172 348,192 L268,192 C240,170 214,150 196,142 C140,150 60,158 -5,165 Z'
    path_ground(sc, path, '#e0d0aa', '#b8a47e', 128, 192)
    inner, lay = sc.clipped(path)
    psc = Scene(7, inner)
    psc.pebbles(0, 384, 128, 192, 260, ['#c9b894', '#e6dabc', '#a8946f', '#d8c8a0'], 1.3)
    lay()
    sc.tufts(0, 384, 128, 192, 240, GRASS, (1.5, 4.5))
    sc.flowers(0, 384, 132, 190, 50, ['#f4f1e8', '#f2d36b', '#f4f1e8'], (.5, .9))
    # the oak's crown and its shade
    s.path(smooth_d(lump(150, 168, 96, 9, r, 26, .08, .04)), SHADOW, .25)
    sc.branch(96, 78, 40, 44, 9, 3, '#5a4030')
    sc.branch(98, 76, 150, 40, 8, 3, '#5a4030')
    sc.branch(96, 74, 92, 22, 8, 3, '#5a4030')
    sc.canopy(94, 44, 100, 54, OAK, 15, 300)
    # the ring nobody admits to having seen
    for k in range(12):
        a = k * math.pi / 6
        x, y = 130 + 13 * math.cos(a), 171 + 4 * math.sin(a)
        s.rect(x - .35, y - 1.2, .7, 1.5, '#e6dcc4')
        s.ellipse(x, y - 1.4, 1.5, .8, sc.ball('#f4ecd8', x, y - 1.4, 1.5), stroke='#a89880', sw=.2)
    sc.litter(20, 200, 150, 188, 90, list(OAK) + AUTUMN)
    sc.litter(0, 384, 130, 190, 40, AUTUMN)
    sc.rays(-20, -40, 5, .05)
    sc.fade(0, 170, RW, 22, '#20160c', .3, up=True)
    sc.vignette(.3)

    # ---- piece: the Old Oak's trunk, vast, split and hollow, with a face if you're in that sort of mood ----
    fp = R.piece('oak', 58, 58, 78, 110, 160)
    ps = fp.s
    c = '#6a4c36'
    d = ('M70,165 Q78,160 80,148 Q83,120 82,100 Q80,84 72,72 L78,66 Q88,78 92,84 Q94,74 92,62 L100,60 Q102,76 104,86 Q110,76 122,68 L127,74 '
         'Q114,88 112,102 Q110,124 113,148 Q116,160 128,166 Q112,163 104,166 Q96,160 88,166 Q80,163 70,165 Z')
    ps.path(d, fp.across(c, 72, 124), stroke=ink(c), sw=.5)
    inner = Svg(RW, RH)
    isc = Scene(9, inner)
    for _ in range(46):
        bx, by, L = isc.r.uniform(76, 118), isc.r.uniform(70, 160), isc.r.uniform(6, 18)
        inner.path(f'M{f(bx)},{f(by)} q{f(isc.r.uniform(-2, 2))},{f(L / 2)} {f(isc.r.uniform(-1.2, 1.2))},{f(L)}', None, stroke=dk(c, .45), sw=isc.r.uniform(.35, .8), op=.6)
    for _ in range(16):
        bx, by, L = isc.r.uniform(78, 100), isc.r.uniform(74, 156), isc.r.uniform(5, 12)
        inner.path(f'M{f(bx)},{f(by)} q{f(isc.r.uniform(-1.5, 1.5))},{f(L / 2)} {f(isc.r.uniform(-1, 1))},{f(L)}', None, stroke=lit(c, .4), sw=.4, op=.5)
    inner.ellipse(84, 158, 9, 5, '#5a7a3a', .45)
    ps.group(inner, clip=ps.clip(d))
    ps.path('M93,150 Q88,136 92,124 Q96,117 100,124 Q104,138 100,150 Q96,153 93,150 Z', '#1e1410', stroke=dk(c, .5), sw=.5)   # the hollow
    ps.path('M94,148 Q91,137 94,127', None, stroke=lit(c, .3), sw=.5, op=.6)
    for ex in (91.5, 101.5):                                                   # two knots and a third
        ps.ellipse(ex, 104, 2.4, 1.7, dk(c, .55), stroke=dk(c, .7), sw=.3)
        ps.ellipse(ex + .3, 104.2, 1.1, .8, '#140c08')
        ps.path(f'M{ex - 3.4},{102.2} Q{ex},{99.6} {ex + 3.4},{102.4}', None, stroke=dk(c, .5), sw=.5)
    ps.path('M92.6,113.4 Q96.6,115.6 101,113', None, stroke=dk(c, .6), sw=.7)
    hp = R.piece('hands', 312, 32, 24, 24, 0)          # for the sheets only: in the game the hands move
    hp.s.line(324, 44, 319.4, 41.4, '#2a2a2e', 1.2)
    hp.s.line(324, 44, 329.6, 38.8, '#2a2a2e', .8)
    hp.s.circle(324, 44, .9, '#2a2a2e')
    return R


# ------------------------------------------------------------------ room 4: the Millpond
POND = [(122, 126), (196, 118), (300, 120), (364, 128), (374, 146), (346, 164), (260, 170), (170, 168), (128, 156), (116, 140)]
WILLOW = ('#5a6a2c', '#8a963c', '#b8b84e', '#e2d470')


def willow(sc, x, ground, top, spread=56):
    """A weeping willow: a leaning trunk, boughs that arch up and over,
    and fronds that hang from them in curtains, the far ones darker."""
    s, r = sc.s, sc.r
    crown = (x - 4, top)
    boughs = []
    for i in range(11):
        a = math.pi * (1.06 - 1.12 * i / 10) + r.uniform(-.06, .06)
        L = spread * r.uniform(.62, 1.0)
        ex, ey = crown[0] + math.cos(a) * L, crown[1] - math.sin(a) * L * .3 + abs(math.cos(a)) * 17
        mx, my = crown[0] + math.cos(a) * L * .55, crown[1] - math.sin(a) * L * .6 - 12
        boughs.append((a, (crown[0], crown[1] + 6), (mx, my), (ex, ey)))

    def at(b, t):
        _, p0, p1, p2 = b
        return ((1 - t) ** 2 * p0[0] + 2 * t * (1 - t) * p1[0] + t * t * p2[0], (1 - t) ** 2 * p0[1] + 2 * t * (1 - t) * p1[1] + t * t * p2[1])

    def fronds(layer, n, cols, wmul):
        for b in boughs:
            for k in range(n):
                t = r.uniform(.18, 1.0)
                fx, fy = at(b, t)
                fx += r.uniform(-2, 2)
                bottom = ground - r.uniform(1, 20) - layer * 3 + abs(fx - crown[0]) * .1
                L = max(10, bottom - fy)
                sway = r.uniform(-3, 3) + (fx - crown[0]) * .13
                c = r.choice(cols)
                d = f'M{f(fx)},{f(fy)} C{f(fx + sway * .2)},{f(fy + L * .35)} {f(fx + sway)},{f(fy + L * .7)} {f(fx + sway * .8)},{f(fy + L)}'
                s.path(d, None, stroke=dk(c, .18), sw=r.uniform(.4, .7) * wmul, op=.9)
                m = int(L / 3.6)
                for j in range(1, m):                         # narrow leaves, in pairs, down the frond
                    u = j / m
                    lx = fx + sway * (3 * u * u * (1 - u) + u ** 3 * .8) + sway * .6 * u * (1 - u) ** 2
                    ly = fy + L * u
                    side = 1 if j % 2 else -1
                    s.path(f'M{f(lx)},{f(ly)} q{f(side * 2.2)},{f(.8)} {f(side * 3.0)},{f(3.8)} q{f(-side * 2.3)},{f(-1.2)} {f(-side * 3.0)},{f(-3.8)} Z', c, .94)

    # far fronds, then the wood, then the masses of the crown, then the near fronds
    fronds(2, 4, [WILLOW[0], mix(WILLOW[0], WILLOW[1], .5), WILLOW[1]], 1.0)
    c = '#6a5a40'
    sc.trunk(x, ground, top + 4, 15, 8.5, c, lean=-5, bark=16)
    s.ellipse(x + 3.6, ground - 22, 2.4, 3.6, dk(c, .5), stroke=dk(c, .6), sw=.3)
    for b in boughs:
        pts = [at(b, t) for t in (0, .25, .5, .75, 1)]
        for (p, q), w in zip(zip(pts, pts[1:]), (4.4, 3.2, 2.2, 1.3)):
            s.line(p[0], p[1], q[0], q[1], ink(c, .4), w + .6)
        for (p, q), w in zip(zip(pts, pts[1:]), (4.4, 3.2, 2.2, 1.3)):
            s.line(p[0], p[1], q[0], q[1], c, w)
    for b in boughs:
        for t in (.45, .7, .95):
            px, py = at(b, t)
            sc.mass(px + r.uniform(-3, 3), py + r.uniform(-1, 3), r.uniform(7, 11), r.uniform(5, 7.5), r.choice([WILLOW[1], mix(WILLOW[0], WILLOW[1], .6)]), .8, op=.96)
    fronds(1, 5, [WILLOW[1], WILLOW[2], WILLOW[1]], 1.0)
    for b in boughs[1:-1]:
        for t in (.5, .85):
            px, py = at(b, t)
            sc.mass(px - 3 + r.uniform(-3, 3), py - 2 + r.uniform(-2, 2), r.uniform(6, 9), r.uniform(4, 6), WILLOW[2], .9, op=.95)
    fronds(0, 4, [WILLOW[2], WILLOW[3], WILLOW[3], lit(WILLOW[3], .3)], .9)


def mill_wheel(sc, cx, cy, R_):
    s, r = sc.s, sc.r
    w = '#6a4e36'
    s.circle(cx + 1.4, cy + 1.4, R_, SHADOW, .35)
    for k in range(16):                                    # the floats round the rim
        a = k * math.pi / 8 + .1
        x0, y0 = cx + math.cos(a) * (R_ - 5.4), cy + math.sin(a) * (R_ - 5.4)
        x1, y1 = cx + math.cos(a) * (R_ + .6), cy + math.sin(a) * (R_ + .6)
        nx, ny = -math.sin(a) * 1.5, math.cos(a) * 1.5
        s.path(poly_d([(x0 + nx, y0 + ny), (x1 + nx, y1 + ny), (x1 - nx, y1 - ny), (x0 - nx, y0 - ny)]), sc.ball(dk(w, .1), cx, cy, R_), stroke=ink(w), sw=.3)
    for rr, sw_ in ((R_ - 1.2, 3.2), (R_ - 9, 2.4)):
        s.circle(cx, cy, rr, None, stroke=ink(w), sw=sw_ + .8)
        s.circle(cx, cy, rr, None, stroke=w, sw=sw_)
        s.path(f'M{f(cx - rr * .92)},{f(cy - rr * .38)} A{f(rr)},{f(rr)} 0 0 1 {f(cx - rr * .2)},{f(cy - rr * .98)}' if False else
               smooth_d([(cx + rr * math.cos(t), cy + rr * math.sin(t)) for t in [math.pi * (1.05 + .4 * i / 6) for i in range(7)]], False),
               None, stroke=lit(w, .4), sw=sw_ * .35, op=.8)
    for k in range(8):
        a = k * math.pi / 4 + .25
        s.line(cx + math.cos(a) * 4, cy + math.sin(a) * 4, cx + math.cos(a) * (R_ - 2), cy + math.sin(a) * (R_ - 2), ink(w), 2.6)
        s.line(cx + math.cos(a) * 4, cy + math.sin(a) * 4, cx + math.cos(a) * (R_ - 2), cy + math.sin(a) * (R_ - 2), w, 1.8)
    s.circle(cx, cy, 5, sc.ball('#4a3626', cx, cy, 5), stroke='#1e140e', sw=.4)
    s.circle(cx, cy, 1.6, '#2a2a2e')
    for _ in range(26):                                    # fifty years of moss
        a, d = r.uniform(0, 6.3), r.uniform(.35, 1.0)
        x, y = cx + math.cos(a) * R_ * d, cy + math.sin(a) * R_ * d
        q = r.uniform(1.2, 2.8)
        s.path(smooth_d(lump(x, y, q, q * .8, r, 10)), sc.ball(r.choice(['#4f7a3c', '#6a8a3c', '#3e6a34']), x, y, q), .85)
    for a in (.9, 2.1):                                    # and a nest in the spokes
        pass
    s.ellipse(cx - 9, cy - 9.6, 4.4, 1.8, '#8a6a3a', stroke='#4a3418', sw=.3)
    s.ellipse(cx - 9, cy - 10.2, 3, 1, '#3a2a18')


def room4():
    R = Room(4, 'millpond', 44)
    sc, s, r = R.sc, R.s, R.sc.r
    sc.sky('#6f97bd', '#dccfb9', '#f6cf98', 124, sun=(214, 44))
    sc.clouds(6, 10, 46)
    sc.down_(86, 6, '#9aa07c', far=.75, fields=6)
    sc.haze(76, 28, '#f6dfb8', .5)
    sc.down_(102, 4, '#8a9462', far=.4, fields=7, n=7)
    sc.treeline(110, ['#5a6248', '#8a7a4c', '#b08a52', '#d0aa66'], far=.35)
    sc.haze(98, 24, '#f6dfb8', .42)
    s.rect(-2, 112, RW + 4, 82, sc.down('#8c9f58', '#526c30', 112, 192))
    # reeds along the far bank
    for x in range(150, 370, 3):
        hh = r.uniform(4, 10)
        s.line(x + r.uniform(-1, 1), 122 + (x - 150) * .01, x + r.uniform(-2, 2), 122 - hh, r.choice(['#6d7a3a', '#8c9446', '#a6a856']), .5, .85)

    # ---- the mill ----
    sc.stones(8, 56, 92, 66, '#d2c2a0', 3.8)
    sc.fade(8, 56, 92, 9, SHADOW, .36)
    sc.tiles([(16, 26), (92, 26), (107, 58), (1, 58)], '#5c5a66', 8)
    s.rect(0, 57, 108, 2.3, sc.down('#4a4854', '#34323c', 57, 59.3), rx=.5)
    # the hoist: a little house on the roof, a beam, a hook
    s.rect(44, 30, 20, 20, sc.across('#8a6a4a', 44, 64), stroke=ink('#8a6a4a'), sw=.35)
    s.path('M41,31 L54,22 L67,31 Z', sc.down('#6a6874', '#4a4854', 22, 31), stroke=ink('#5c5a66'), sw=.35)
    s.rect(49, 36, 10, 14, '#2a2430')
    s.rect(52.8, 26.6, 2.4, 3.4, '#4a3424')
    s.line(54, 30, 54, 44, '#2a2a2e', .4)
    s.path('M54,44 q1.6,1.8 0,3.2 q-1.4,-.4 -1,-1.6', None, stroke='#2a2a2e', sw=.5)
    sc.window(22, 70, 14, 13, 2, 2, glow=None, stone='#b8a888')
    sc.window(62, 70, 14, 13, 2, 2, glow=None, stone='#b8a888')
    s.rect(36.4, 94.4, 19.2, 28, dk('#d2c2a0', .42))
    sc.planks(38, 96, 16, 26.4, '#7a8a7a', 4)                                  # the door, painted shut
    s.rect(38, 96, 16, 26.4, None, stroke=ink('#7a8a7a'), sw=.4)
    for x in (41, 46.4, 51):
        s.path(f'M{x},96 q.4,5 0,{f(r.uniform(5, 12))}', None, stroke=lit('#7a8a7a', .35), sw=.7, op=.7)
    s.rect(36, 121.6, 20, 2, sc.down('#cdbfa2', '#9a8a6e', 121.6, 123.6), rx=.4, stroke=ink('#a89678', .4), sw=.3)
    for x in (10, 14, 92, 96):                                                 # ivy at the corners
        for k in range(7):
            sc.mass(x + r.uniform(-3, 3), 120 - k * 6 + r.uniform(-2, 2), r.uniform(2.4, 4), r.uniform(2, 3.4), r.choice(DKGREEN[1:]), .9)
    # the wheel in its pit
    s.rect(98, 104, 30, 20, s.linear([(0, '#2a2a30'), (1, '#4a5a5a')], 0, 104, 0, 124, user=True))
    mill_wheel(sc, 104, 97, 24)
    sc.stones(96, 120, 34, 5, '#b8a888', 2.4)

    # ---- the pond ----
    s.path(smooth_d([(x, y + 2.4) for x, y in POND]), '#3e4a2a', .7)
    pond_d = smooth_d(POND)
    s.path(pond_d, s.linear([(0, '#f2dcae'), (.22, '#b8c4c4'), (.6, '#5f8494'), (1, '#33525e')], 0, 118, 0, 171, user=True))
    w, lay = sc.clipped(pond_d)
    wsc = Scene(45, w)
    # what the water holds: the far bank, the willow, the light
    w.path(smooth_d([(x, y) for x, y in [(116, 118), (196, 116), (300, 118), (374, 126), (374, 131), (300, 123.4), (196, 121.4), (118, 129)]]), '#3a4a2c', .45)
    for _ in range(90):
        x = wsc.r.uniform(292, 384)
        y0 = wsc.r.uniform(124, 150)
        w.line(x, y0, x + wsc.r.uniform(-1, 1), y0 + wsc.r.uniform(8, 26), wsc.r.choice([WILLOW[1], WILLOW[2], WILLOW[0]]), wsc.r.uniform(.6, 1.4), .3)
    w.ellipse(214, 131, 60, 6, w.radial([(0, '#fff6d8', .75), (1, '#fff6d8', 0)]))
    for _ in range(46):
        y = wsc.r.uniform(124, 168)
        t = (y - 124) / 44
        w.ellipse(wsc.r.uniform(120, 372), y, wsc.r.uniform(3, 9) * (1 + t), .35 + t * .3, '#f8f0dc', wsc.r.uniform(.25, .55))
    for _ in range(16):
        y = wsc.r.uniform(140, 168)
        w.ellipse(wsc.r.uniform(130, 360), y, wsc.r.uniform(5, 12), .5, '#1e3a44', .25)
    pads = [(wsc.r.uniform(146, 340), wsc.r.uniform(142, 166)) for _ in range(15)]
    for x, y in sorted(pads, key=lambda p: p[1]):
        q = 2.6 + (y - 140) * .07
        w.ellipse(x + .5, y + .5, q * 1.4, q * .52, '#1e3a34', .4)
        w.path(f'M{f(x)},{f(y)} L{f(x + q * 1.4)},{f(y - q * .2)} A{f(q * 1.4)},{f(q * .5)} 0 1 0 {f(x + q * 1.3)},{f(y + q * .26)} Z',
               w.linear([(0, '#7aa04a'), (1, '#3e6a34')], x - q, 0, x + q, 0, user=True), stroke='#2a4a28', sw=.25)
        if wsc.r.random() < .4:
            for k in range(6):
                a = k * math.pi / 3
                w.ellipse(x - q * .4 + math.cos(a) * .8, y - q * .3 + math.sin(a) * .45, .7, .45, '#fbe6ee')
            w.circle(x - q * .4, y - q * .3, .45, '#f2d36b')
    lay()
    s.path(pond_d, None, stroke='#e6d6a8', sw=.8, op=.55)
    s.path(smooth_d([(x, y - .8) for x, y in POND[4:9]], False), None, stroke='#4a5a30', sw=1.4, op=.7)
    # the path down from the High Street and round the bank
    pth = 'M40,118 L95,118 Q108,140 96,170 Q150,182 390,177 L390,192 L-5,192 L-5,170 Q40,150 40,118 Z'
    path_ground(sc, pth, '#d8c8a2', '#a8946f', 118, 192)
    inner, lay2 = sc.clipped(pth)
    Scene(46, inner).pebbles(0, 384, 120, 192, 200, ['#c9b894', '#e6dabc', '#a8946f'], 1.4)
    lay2()
    sc.tufts(0, 384, 122, 192, 260, GRASS, (1.5, 4.5))
    for x, y in POND[4:9]:
        sc.tufts(x - 22, x + 22, y + 1, y + 5, 16, GRASS, (2.5, 5.5))
    sc.flowers(110, 384, 170, 178, 16, ['#f4f1e8', '#f2d36b'])

    # ---- the willow, trailing its fingers in the water ----
    s.path(smooth_d(lump(352, 134, 30, 4, r, 20, .08, .04)), SHADOW, .3)
    willow(sc, 338, 133, 62, 64)
    sc.litter(0, 384, 150, 190, 70, AUTUMN + [WILLOW[3], WILLOW[2]])
    sc.fade(0, 170, RW, 22, '#20160c', .3, up=True)
    sc.vignette(.3)

    # ---- pieces ----
    sg = R.piece('sign', 62, 116, 54, 42, 154)
    ps = sg.s
    ps.ellipse(91, 154.4, 6, 1.1, SHADOW, .3)
    ps.rect(87.6, 132, 2.8, 22.4, sg.across('#6a4e36', 87.6, 90.4), stroke=ink('#6a4e36'), sw=.3)
    ps.path('M66,121.4 L112,120.6 L112.4,135.4 L65.6,136.2 Z', sg.down('#f6efdc', '#d6cab0', 120, 136), stroke=ink('#6a4e36'), sw=.5)
    sign_text(ps, 'BEWARE OF', 89, 123.2, 3.6, '#8a1c1c', sw=.5, centre=True)
    sign_text(ps, 'THE BOG-BARROW', 89, 129.4, 3.0, '#8a1c1c', sw=.42, centre=True)
    for x in (68, 110):
        ps.circle(x, 122.6, .5, '#3a3a40')
    fp = R.piece('reeds', 110, 124, 60, 60, 176)
    ps, rr = fp.s, fp.r
    for _ in range(64):
        x, base, hh, lean = rr.uniform(116, 164), rr.uniform(168, 181), rr.uniform(16, 46), rr.uniform(-5, 5)
        c = rr.choice(['#6d7a3a', '#8c9446', '#a6a856', '#5a6a30', '#b8a85a'])
        ps.path(f'M{f(x - .9)},{f(base)} Q{f(x + lean * .4)},{f(base - hh * .6)} {f(x + lean)},{f(base - hh)} Q{f(x + lean * .3 + .7)},{f(base - hh * .5)} {f(x + .9)},{f(base)} Z',
                ps.linear([(0, lit(c, .3)), (1, dk(c, .25))], x - 1, 0, x + 1, 0, user=True))
    for _ in range(9):
        x, top = rr.uniform(120, 160), rr.uniform(130, 146)
        ps.line(x, top - 3, x, top + 36, '#6d6a3a', .7)
        ps.rect(x - 1.3, top, 2.6, 8, fp.across('#5a3a22', x - 1.3, x + 1.3), rx=1.3, stroke='#2e1c10', sw=.25)
    return R


# ------------------------------------------------------------------ room 5: the Briar-Toll
BEECH = ('#7a3415', '#b4561f', '#e08c3a', '#f6c060')


def beech(sc, x, ground, w, top=-8, far=0.0, lean=0.0):
    """A beech: tall, smooth and silver, with rings where old boughs fell."""
    s, r = sc.s, sc.r
    c = mix('#b9b6ae', '#f3dcb0', far)
    xt = x + lean
    flare = w * .5
    d = (f'M{f(x - w / 2 - flare)},{f(ground)} Q{f(x - w / 2)},{f(ground - w * .5)} {f(x - w / 2)},{f(ground - w * 1.6)} L{f(xt - w * .42)},{f(top)} '
         f'L{f(xt + w * .42)},{f(top)} L{f(x + w / 2)},{f(ground - w * 1.6)} Q{f(x + w / 2)},{f(ground - w * .5)} {f(x + w / 2 + flare)},{f(ground)} Z')
    k = 1 - far * .7
    s.path(d, s.linear([(0, mix(lit(c, .4), '#f3dcb0', far)), (.35, c), (1, mix(dk(c, .42), '#f3dcb0', far))], x - w / 2, 0, x + w / 2, 0, user=True),
           stroke=mix(ink(c, .45), '#f3dcb0', far), sw=.4 * k + .1)
    if far < .6:
        inner, lay = sc.clipped(d)
        for _ in range(int((ground - top) / 9)):
            yy = r.uniform(top + 4, ground - 6)
            inner.path(f'M{f(x - w / 2 - 1)},{f(yy)} q{f(w / 2)},{f(r.uniform(.6, 1.8))} {f(w + 2)},{f(r.uniform(-.6, .8))}', None, stroke=dk(c, .3), sw=r.uniform(.3, .6), op=.6 * k)
        for _ in range(2):
            ex, ey = x + r.uniform(-w * .2, w * .2), r.uniform(top + 20, ground - 20)
            inner.ellipse(ex, ey, w * .18, w * .1, dk(c, .45), .8 * k)
            inner.path(f'M{f(ex - w * .3)},{f(ey - w * .12)} Q{f(ex)},{f(ey - w * .34)} {f(ex + w * .3)},{f(ey - w * .1)}', None, stroke=dk(c, .35), sw=.4, op=.7)
        inner.ellipse(x - w * .1, ground - 1, w * .8, w * .5, '#6a8a3a', .4 * k)
        lay()


def briars(sc, x0, x1, y0, y1, n, gap=None):
    """A wall of briars. gap (x0, x1): where they've drawn back from the path."""
    s, r = sc.s, sc.r
    stems = []
    for _ in range(26):                               # the dark of it, behind
        bx = r.uniform(x0, x1)
        if gap and gap[0] - 10 < bx < gap[1] + 10:
            continue
        by = r.uniform(y0 + 58, y1)
        s.path(smooth_d(lump(bx, by, r.uniform(12, 20), r.uniform(10, 18), r, 14)), '#2a1c1c', .5)
    for _ in range(n):
        ax = r.uniform(x0 - 6, x1 + 6)
        if gap and gap[0] - 4 < ax < gap[1] + 4:
            continue
        ay = y1 + r.uniform(0, 4)
        hh = r.uniform(.3, 1.0) * (y1 - y0)
        dx = r.uniform(-34, 34)
        if gap:                                       # lean away from the gap
            dx = -abs(dx) if ax < (gap[0] + gap[1]) / 2 else abs(dx)
        stems.append((ax, ay, dx, hh, r.uniform(.8, 2.0), r.random()))
    stems.sort(key=lambda t: t[5])
    for ax, ay, dx, hh, w, _ in stems:
        c = r.choice(['#4a2e26', '#5c3a2a', '#3a2a2a', '#6a4430', '#2e3a26'])
        dx *= 1.7
        mx, my = ax + dx * .45, ay - hh * 1.5
        ex, ey = ax + dx, ay - hh * r.uniform(-.05, .5)
        d = f'M{f(ax)},{f(ay)} Q{f(mx)},{f(my)} {f(ex)},{f(ey)}'
        s.path(d, None, stroke=ink(c, .5), sw=w + .5)
        s.path(d, None, stroke=c, sw=w)
        s.path(f'M{f(ax - w * .2)},{f(ay)} Q{f(mx - w * .2)},{f(my)} {f(ex)},{f(ey - w * .2)}', None, stroke=lit(c, .35), sw=w * .3, op=.7)
        for k in range(int(hh / 7) + 2):
            t = r.uniform(.1, 1)
            px = (1 - t) ** 2 * ax + 2 * t * (1 - t) * mx + t * t * ex
            py = (1 - t) ** 2 * ay + 2 * t * (1 - t) * my + t * t * ey
            sg = r.choice((-1, 1))
            s.path(f'M{f(px)},{f(py - .5)} l{f(sg * 2.2)},{f(-1.4)} l{f(-sg * 1.6)},{f(2)} Z', c)                 # a thorn
            if r.random() < .5:
                lc = r.choice(['#4a6a34', '#6a7a34', '#8a4a2a', '#a8562a', '#35502c'])
                lx, ly = px + r.uniform(-3, 3), py + r.uniform(-3, 3)
                s.path(f'M{f(lx - 2.2)},{f(ly)} Q{f(lx)},{f(ly - 2)} {f(lx + 2.4)},{f(ly - .4)} Q{f(lx)},{f(ly + 1.6)} {f(lx - 2.2)},{f(ly)} Z',
                       sc.ball(lc, lx, ly, 2.4), stroke=ink(lc, .4), sw=.2)
            if r.random() < .16:
                bx, by = px + r.uniform(-2, 2), py + r.uniform(0, 3)
                for (ox, oy) in ((0, 0), (.9, .3), (.3, 1.0), (-.6, .7)):
                    s.circle(bx + ox, by + oy, .75, '#1e1428')
                s.circle(bx - .2, by - .2, .25, '#8a7aa8', .8)


def room5():
    R = Room(5, 'briartoll', 55)
    sc, s, r = R.sc, R.s, R.sc.r
    s.rect(0, 0, RW, RH, s.linear([(0, '#f0d49a'), (.5, '#f6e2b4'), (1, '#e8b878')], 0, 0, 0, 130, user=True))
    s.circle(60, 30, 190, s.radial([(0, '#fff6d6', .85), (.4, '#ffeec0', .4), (1, '#ffeec0', 0)], 60, 30, 190, user=True))
    for i in range(34):                                                       # the wood going back into the mist
        x = r.uniform(-6, 390)
        beech(sc, x, 116 + r.uniform(-2, 3), r.uniform(1.8, 3.6), far=.86)
    sc.haze(80, 44, '#f8e6c0', .55)
    for i in range(16):
        x = r.uniform(-6, 390)
        beech(sc, x, 120 + r.uniform(-2, 4), r.uniform(3.4, 5.6), far=.62)
    sc.haze(92, 36, '#f8e6c0', .4)
    # the floor: leaves, ankle-deep
    s.rect(-2, 112, RW + 4, 82, sc.down('#c8743a', '#7a3a1c', 112, 192))
    s.rect(-2, 112, RW + 4, 14, s.linear([(0, '#f8e6c0', .55), (1, '#f8e6c0', 0)], 0, 112, 0, 126, user=True))
    pth = 'M56,118 L112,118 C132,136 200,146 290,147 L390,143 L390,178 C300,182 150,180 60,170 L-5,178 L-5,148 C30,140 50,128 56,118 Z'
    path_ground(sc, pth, '#e0a868', '#b06a34', 118, 180)
    # beyond the briars: the way to the Whispering Downs, golden and very quiet
    s.ellipse(372, 150, 60, 44, s.radial([(0, '#fff2c4', .95), (.5, '#ffe6a4', .5), (1, '#ffe6a4', 0)]))
    for x, g, w in ((30, 124, 7), (146, 126, 8), (300, 126, 7.4), (352, 124, 6.6), (98, 123, 6.4), (232, 128, 8.6)):
        s.ellipse(x + w, g + .6, w * 2.2, 1.6, SHADOW, .28)
        beech(sc, x, g, w, far=.3)
    for x, g, w in ((18, 152, 13), (330, 140, 11)):
        s.path(poly_d([(x - w * .4, g), (x + w, g), (x + w * 6, g + 12), (x + w * 4, g + 14)]), SHADOW, .18)
        beech(sc, x, g, w, far=0)
    for _ in range(40):                                                       # dapples of sun and shade on the leaves
        x, y = r.uniform(0, 384), r.uniform(124, 190)
        q = 6 + (y - 120) * .22
        s.ellipse(x, y, q * r.uniform(1.4, 2.6), q * .3, r.choice([LIGHT, LIGHT, SHADOW]), r.uniform(.08, .16))
    sc.litter(0, 384, 118, 150, 260, list(BEECH) + AUTUMN)
    sc.litter(0, 384, 140, 192, 420, list(BEECH) + AUTUMN)
    # copper leaves still up, at the top of the picture
    for _ in range(54):
        x, y = r.uniform(-10, 394), r.uniform(-10, 18)
        sc.mass(x, y, r.uniform(12, 22), r.uniform(7, 13), r.choice(BEECH[:3]), .9, op=.94)
    for _ in range(90):
        x, y, q = r.uniform(0, 384), r.uniform(0, 34), r.uniform(.8, 1.7)
        s.ellipse(x, y, q * 1.3, q * .8, r.choice(BEECH[1:]), r.uniform(.6, .95))
    sc.rays(-30, -50, 7, .09)
    # the toll-stone
    tx, tb = 250, 161
    s.ellipse(tx + 5, tb + .6, 17, 2.4, SHADOW, .32)
    st = '#a8a69a'
    d = f'M{tx - 12},{tb} Q{tx - 13.4},{tb - 16} {tx - 9.4},{tb - 26} Q{tx - 2},{tb - 33} {tx + 8},{tb - 28} Q{tx + 13},{tb - 18} {tx + 12.4},{tb} Z'
    s.path(d, sc.across(st, tx - 13, tx + 13), stroke=ink(st), sw=.5)
    inner, lay = sc.clipped(d)
    for _ in range(9):
        mx_, my_ = r.uniform(tx - 12, tx + 12), r.uniform(tb - 9, tb)
        inner.path(smooth_d(lump(mx_, my_, r.uniform(2, 4.4), r.uniform(1.6, 3), r, 10)), sc.ball(r.choice(['#5a8a3a', '#6a9a44', '#4a7a34']), mx_, my_, 3), .9)
    inner.ellipse(tx - 6, tb - 22, 5, 3, '#7a9a5a', .35)
    lay()
    sign_text(s, 'TOLL', tx - .6, tb - 24.4, 5.2, dk(st, .6), sw=.8, centre=True)
    sign_text(s, 'TOLL', tx - .9, tb - 24.7, 5.2, lit(st, .4), sw=.25, centre=True)
    sign_text(s, 'ONE TRUE THING', tx - .4, tb - 16.6, 1.5, dk(st, .55), sw=.26, centre=True)
    sc.fade(0, 170, RW, 22, '#20100a', .34, up=True)
    sc.vignette(.32)

    # ---- pieces: the briars shut, the briars parted, the near beech ----
    shut = R.piece('briars', 276, 50, 108, 142, 192)
    briars(shut, 282, 392, 62, 190, 120)
    parted = R.piece('parted', 276, 50, 108, 142, 192)
    briars(parted, 282, 392, 62, 190, 120, gap=(300, 372))
    near = R.piece('beech', 164, -6, 48, 184, 172)
    near.s.ellipse(196, 173, 20, 2.6, SHADOW, .3)
    beech(near, 188, 173, 17, top=-10)
    # fallen beech, sawn into logs and stacked by somebody tidy: gone once she takes them
    lp = R.piece('logpile', 98, 144, 38, 20, 160)
    log_pile(lp, 117, 159.4)
    return R


def log(sc, x, y, ln, r, ang=0.0, bark='#7a5a40', wood='#e8c890'):
    """A sawn log lying across the view: bark along it, its cut end towards us
    (on the left), lit from the upper left."""
    s = sc.s
    ca, sa = math.cos(math.radians(ang)), math.sin(math.radians(ang))
    def p(u, v):
        return (x + u * ca - v * sa, y + u * sa + v * ca)
    body = [p(0, -r), p(ln, -r), p(ln + r * .3, 0), p(ln, r), p(0, r)]
    s.path(poly_d(body), s.linear([(0, lit(bark, .3)), (.45, bark), (1, dk(bark, .45))], *p(0, -r), *p(0, r), user=True),
           stroke=ink(bark), sw=.3)
    for k in range(3):                                                         # bark ridges
        v = -r * .5 + k * r * .5
        a_, b_ = p(r * .6, v), p(ln - r * .2, v + r * .1)
        s.line(a_[0], a_[1], b_[0], b_[1], dk(bark, .5), .2, .6)
    cx, cy = p(0, 0)
    s.ellipse(cx, cy, r * .55, r, s.radial([(0, lit(wood, .2)), (.7, wood), (1, dk(wood, .3))], cx - r * .2, cy - r * .3, r * 1.2, user=True),
              stroke=ink(bark), sw=.3)
    for k in (.35, .65):
        s.ellipse(cx, cy, r * .55 * k, r * k, None, stroke=dk(wood, .25), sw=.15)


def log_pile(sc, x, base):
    """Five or six logs, stacked two rows high, x the middle, base the ground."""
    s = sc.s
    s.ellipse(x + 2, base, 19, 2.4, SHADOW, .32)
    for i, (dx, row, ln, r) in enumerate(((-14, 0, 20, 2.9), (-7, 0, 19, 3.1), (0.5, 0, 20, 2.8), (8, 0, 18, 3),
                                           (-10.5, 1, 19, 2.7), (-3, 1, 20, 2.9), (4.5, 1, 18, 2.6))):
        log(sc, x + dx, base - r - row * 5.2, ln * .55, r, ang=-8 + i * 2.2)


# ------------------------------------------------------------------ room 6: inside Bramble Cottage
DOOR6 = dict(x=44, top=58, bottom=118, w=30)


def garden_through(sc, x, top, bottom, w, arch=6.0):
    """What shows through the cottage door from inside: the garden path, the lane, the afternoon."""
    s = sc.s
    d = (f'M{f(x)},{f(bottom)} L{f(x)},{f(top + arch)} ' + ' '.join(f'L{f(x + w * u)},{f(top + arch - arch * math.sin(math.pi * u))}' for u in [i / 10 for i in range(1, 10)]) +
         f' L{f(x + w)},{f(top + arch)} L{f(x + w)},{f(bottom)} Z')
    s.path(d, s.linear([(0, '#a8c4dc'), (.45, '#f8dca8'), (.46, '#8aa055'), (1, '#62793a')], 0, top, 0, bottom, user=True))
    inner, lay = sc.clipped(d)
    isc = Scene(61, inner)
    isc.canopy(x + w * .8, top + 16, 12, 10, APPLE, 5, 20)
    inner.rect(x, bottom - 24, w, 3, '#c2ab88')
    for k in range(9):
        isc.picket(inner, x - 2 + k * 4, bottom - 33, 9, 2)
    inner.rect(x, bottom - 29, w, 1.2, '#e4dac4')
    for k, (px, py) in enumerate(((x + 15, bottom - 3), (x + 13, bottom - 9), (x + 16, bottom - 14), (x + 14, bottom - 18))):
        inner.ellipse(px, py, 6 - k, 1.6 - k * .2, '#cfc2a6', stroke='#8a7a5e', sw=.2)
    isc.flowers(x, x + w, bottom - 20, bottom - 2, 12, ['#f4f1e8', '#f2d36b', '#e88ab0'], (.5, .9))
    inner.rect(x, top, w, bottom - top, inner.radial([(0, '#fff6d8', .5), (1, '#fff6d8', 0)], x + w / 2, top + 20, 40, user=True))
    lay()
    s.path(d, None, stroke='#3a2a1e', sw=.6)


def jar(sc, x, base, w, h, c, lid='#8a6a4a'):
    s = sc.s
    s.rect(x, base - h, w, h, s.linear([(0, lit(c, .45), .95), (.5, c, .95), (1, dk(c, .3), .95)], x, 0, x + w, 0, user=True), rx=w * .25, stroke=ink(c, .5), sw=.25)
    s.rect(x + w * .1, base - h - 1, w * .8, 1.4, lid, rx=.3, stroke=ink(lid), sw=.2)
    s.line(x + w * .25, base - h + 1, x + w * .25, base - 1.2, '#ffffff', .35, .5)


def room6():
    R = Room(6, 'inside', 66)
    sc, s, r = R.sc, R.s, R.sc.r
    WALL, BEAM, FLOOR = '#e9dcc0', '#4a3426', '#b8a68a'
    # the back wall, limewashed, warm in the lamplight
    s.rect(0, 0, RW, 120, s.linear([(0, dk(WALL, .28)), (.3, WALL), (1, dk(WALL, .08))], 0, 0, 0, 120, user=True))
    s.rect(0, 0, RW, 120, s.linear([(0, DARK, .3), (.12, DARK, 0), (.9, DARK, 0), (1, DARK, .3)], 0, 0, RW, 0, user=True))
    s.circle(262, 96, 120, s.radial([(0, '#9ab8d8', .16), (1, '#9ab8d8', 0)], 262, 96, 120, user=True))      # cold light off the hearth
    # the floor: flagstones, going back
    fl = 'M-5,118 L390,118 L390,192 L-5,192 Z'
    path_ground(sc, fl, dk(FLOOR, .12), FLOOR, 118, 192)
    inner, lay = sc.clipped(fl)
    y, row = 118.0, 0
    while y < 192:
        h = 5 + (y - 118) * .16
        x = -30 + (row % 2) * 14 - (y - 118) * .3
        while x < 400:
            w = (16 + (y - 118) * .26) * r.uniform(.8, 1.3)
            c = mix(FLOOR, r.choice(['#d8c8a8', '#9a8a72', '#c4b294', '#a89a86']), r.uniform(.1, .5))
            inner.rect(x + .3, y + .3, w - .6, h - .6, inner.linear([(0, lit(c, .14)), (1, dk(c, .12))], 0, y, 0, y + h, user=True), rx=.8, stroke=dk(c, .45), sw=.3)
            x += w
        y += h
        row += 1
    inner.ellipse(262, 122, 110, 30, inner.radial([(0, '#ffb85a', .45), (1, '#ffb85a', 0)]))
    inner.path(f"M{DOOR6['x']},118 L{DOOR6['x'] + DOOR6['w']},118 L{DOOR6['x'] + DOOR6['w'] + 46},168 L{DOOR6['x'] + 8},168 Z",
               inner.linear([(0, '#fff2c8', .0), (1, '#fff2c8', 0)], 0, 118, 0, 168, user=True))
    lay()
    s.rect(0, 115.4, RW, 3.2, sc.down('#7a6048', '#4a3828', 115.4, 118.6))                       # the skirting
    # the ceiling: oak beams, bunches of herbs hung to dry
    s.rect(0, 0, RW, 14, sc.down('#2a1e18', '#5a4636', 0, 14))
    for x in range(-10, 400, 48):
        s.path(poly_d([(x, 0), (x + 13, 0), (x + 10, 18), (x - 1, 18)]), sc.across(BEAM, x, x + 13), stroke=ink(BEAM, .4), sw=.3)
    s.rect(0, 13, RW, 6.4, sc.down(lit(BEAM, .12), dk(BEAM, .2), 13, 19.4), stroke=ink(BEAM, .4), sw=.3)
    sc.fade(0, 19.4, RW, 9, SHADOW, .32)
    for x, c in ((118, '#7a8a5a'), (132, '#8a6cc0'), (146, '#9a9a5a'), (160, '#c8a04a'), (300, '#7a8a5a'), (314, '#b8704a'), (328, '#8a9a6a')):
        s.line(x, 19, x, 23, '#8a7a5a', .4)
        for k in range(7):
            s.line(x, 23, x + (k - 3) * 1.4, 33 + abs(k - 3) * -.8 + r.uniform(0, 2), dk(c, .1), .6, .9)
        s.rect(x - 1.2, 22.4, 2.4, 1.6, '#c9b594')

    # ---- the front door, and the window beside it ----
    D = DOOR6
    arch = [(D['x'] - 4, 118.6), (D['x'] - 4, D['top'] + 6)] + [(D['x'] - 4 + (D['w'] + 8) * u, D['top'] + 6 - 10 * math.sin(math.pi * u)) for u in [i / 12 for i in range(1, 12)]] + [(D['x'] + D['w'] + 4, D['top'] + 6), (D['x'] + D['w'] + 4, 118.6)]
    s.path(poly_d(arch), sc.across('#5a4030', D['x'] - 4, D['x'] + D['w'] + 4, .8), stroke=ink('#5a4030'), sw=.45)
    garden_through(sc, D['x'], D['top'], D['bottom'], D['w'])
    door_leaf(sc, D['x'] + D['w'], D['top'], D['bottom'], D['w'], 0, '#2f6a50', horizon=80, hinge_left=False)
    # pegs: her other coat, a hat, an umbrella in a crock
    s.rect(8, 64, 26, 1.6, BEAM, rx=.5)
    for x in (12, 21, 30):
        s.circle(x, 65.6, .9, '#2a1e18')
    s.path('M17,66 q-4,14 -3,34 l14,0 q1,-20 -3.4,-34 Z', sc.across('#8a5a3a', 14, 28), stroke=ink('#8a5a3a'), sw=.35)
    s.path('M26,66 q5,-1 7,2 q-3,3 -9,2 Z', sc.across('#c8a04a', 24, 33), stroke=ink('#c8a04a'), sw=.3)
    s.path('M20,118 L20.6,104 L33.4,104 L34,118 Z', sc.across('#7a8a9a', 20, 34), stroke=ink('#7a8a9a'), sw=.35)
    s.line(27, 104, 28.6, 86, '#3a2a22', .8)
    s.path('M28.6,86 q2,-3 4,-.6', None, stroke='#3a2a22', sw=.8)
    sc.window(88, 62, 30, 26, 2, 2, frame='#f1e8d4', glow=None, stone='#c9b594', curtain='#c66a5a')
    s.rect(88, 62, 30, 26, s.linear([(0, '#a8c4dc', .9), (.6, '#f8dca8', .9), (1, '#8aa055', .9)], 0, 62, 0, 88, user=True))
    for i in (1,):
        s.rect(88 + 15 - .6, 62, 1.2, 26, '#f1e8d4')
        s.rect(88, 75 - .4, 30, .8, '#f1e8d4')
    for sgn in (0, 1):
        cx0 = 88 if sgn == 0 else 88 + 30 - 8
        s.path(f'M{cx0},62 L{cx0 + 8},62 L{cx0 + 8},75 Q{cx0 + 4},82 {cx0 + (0 if sgn == 0 else 8)},88 L{cx0 + (0 if sgn == 0 else 8)},62 Z', sc.across('#c66a5a', cx0, cx0 + 8), stroke=ink('#c66a5a'), sw=.3)
    # pot of geraniums on the sill
    s.path('M99,92 L107,92 L106,97 L100,97 Z' if False else 'M99,86 L107,86 L106,91.4 L100,91.4 Z', sc.across('#b5603a', 99, 107), stroke=ink('#b5603a'), sw=.3)
    for _ in range(5):
        x, y = r.uniform(99, 107), r.uniform(80, 85)
        s.circle(x, y, 1.3, sc.ball('#d6303f', x, y, 1.3), stroke='#7a1420', sw=.2)

    # ---- the dresser: plates, jars of herbs, her grandmother's ----
    dx, dw = 130, 52
    s.rect(dx + 2, 116, dw, 3.4, SHADOW, .3)
    s.rect(dx, 44, dw, 74, sc.across('#7a5638', dx, dx + dw, .8), rx=.8, stroke=ink('#7a5638'), sw=.5)
    s.rect(dx - 1.6, 41.4, dw + 3.2, 3.4, sc.down('#8a6444', '#5a3e28', 41.4, 44.8), rx=.6, stroke=ink('#7a5638'), sw=.35)
    s.rect(dx + 2.4, 47, dw - 4.8, 40, '#3a2a1e')
    for yy in (59.4, 73):
        s.rect(dx + 2.4, yy, dw - 4.8, 1.6, '#8a6444', stroke=ink('#7a5638'), sw=.25)
    for k in range(4):                                                         # willow-pattern plates
        px = dx + 9 + k * 11.4
        s.circle(px, 53.2, 5, sc.ball('#f4f0e6', px, 53.2, 5, .6), stroke='#8a8a9a', sw=.3)
        s.circle(px, 53.2, 3.2, None, stroke='#4a6a9a', sw=.5)
        s.circle(px, 53.2, 1.2, '#4a6a9a', .7)
    for k, c in enumerate(['#8aa05a', '#c8a04a', '#7a6aa8', '#b8704a', '#6a9a8a', '#d6c260']):
        jar(sc, dx + 4.6 + k * 7.6, 73, 5.4, 9.6 + (k % 2) * 1.6, c)
    for k, c in enumerate(['#b8704a', '#8aa05a', '#e6dcc4', '#c8a04a', '#6a9a8a']):
        jar(sc, dx + 5.4 + k * 9, 87, 6.4, 8.4 + (k % 3), c)
    s.rect(dx - 1, 88, dw + 2, 2.6, sc.down('#9a7450', '#6a4a30', 88, 90.6), rx=.5, stroke=ink('#7a5638'), sw=.3)
    for k in range(2):
        bx = dx + 2.6 + k * (dw / 2 - .6)
        s.rect(bx, 93, dw / 2 - 4, 22.4, sc.across('#8a6444', bx, bx + dw / 2 - 4, .6), rx=.6, stroke=ink('#7a5638'), sw=.35)
        s.rect(bx + 2.4, 95.4, dw / 2 - 8.8, 17.6, None, stroke=dk('#8a6444', .35), sw=.4)
        s.circle(bx + (dw / 2 - 6 if k == 0 else 2), 104, .9, '#e7c066', stroke='#5a4418', sw=.2)

    # ---- the hearth: an inglenook, a fire, the kettle singing ----
    hx, hw = 204, 104
    sc.stones(hx, 30, hw, 88, '#b8a488', 4.2, k=.6)
    s.rect(hx, 30, hw, 88, None, stroke=ink('#b8a488'), sw=.5)
    s.rect(hx - 3, 50, hw + 6, 6.4, sc.down('#6a4c34', '#3e2a1c', 50, 56.4), rx=.8, stroke=ink('#5a4030'), sw=.4)       # the bressummer
    op = f'M{hx + 12},118 L{hx + 12},72 Q{hx + hw / 2},60 {hx + hw - 12},72 L{hx + hw - 12},118 Z'
    s.path(op, s.linear([(0, '#140c0a'), (.7, '#2a1610'), (1, '#4a2414')], 0, 60, 0, 118, user=True), stroke='#0e0806', sw=.5)
    inner, lay = sc.clipped(op)
    inner.ellipse(hx + hw / 2, 116, 30, 10, inner.radial([(0, '#3a3030', .6), (1, '#3a3030', 0)]))
    for k in range(7):                                                         # sooty bricks at the back
        inner.line(hx + 14, 76 + k * 6, hx + hw - 14, 76 + k * 6, '#3a2018', .4, .6)
    lay()
    fx, fy = hx + hw / 2, 115
    # the grate: iron fire-dogs, and last night's ash, grey and cold
    for dx in (-16, 16):
        s.rect(fx + dx - 1.2, fy - 7, 2.4, 9, sc.across('#3a3436', fx + dx - 1.2, fx + dx + 1.2), rx=.6, stroke='#141012', sw=.25)
        s.circle(fx + dx, fy - 7.6, 1.6, sc.ball('#3a3436', fx + dx, fy - 7.6, 1.6), stroke='#141012', sw=.2)
    s.rect(fx - 17, fy - 2.4, 34, 1.6, '#2a2426', rx=.5)
    s.path(f'M{fx - 18},{fy + 2.6} Q{fx - 10},{fy - 3.4} {fx},{fy - 3.8} Q{fx + 11},{fy - 3.2} {fx + 18},{fy + 2.6} Z',
           s.linear([(0, '#a8a29c'), (1, '#6a6462')], 0, fy - 4, 0, fy + 2.6, user=True), stroke='#5a5452', sw=.25)
    for k in range(9):
        s.circle(fx - 12 + k * 3, fy - 1 + (k % 3) * .6, .5 + (k % 2) * .3, '#3a3232', .6)
    s.line(fx, 58, fx, 86, '#1a1418', .8)                                      # the pot-hook and kettle
    s.path(f'M{fx - 7},{94} Q{fx - 8.6},{87} {fx},{86} Q{fx + 8.6},{87} {fx + 7},{94} Q{fx},{97.4} {fx - 7},{94} Z', sc.ball('#3a3a44', fx, 90, 9), stroke='#141418', sw=.4)
    s.path(f'M{fx + 6.4},{90} q5,-1 6.6,-5', None, stroke='#2a2a30', sw=1.4)
    s.path(f'M{fx - 5},{87} Q{fx},{80} {fx + 5},{87}', None, stroke='#2a2a30', sw=.8)
    # the mantel: a clock, candlesticks, a toby jug, a letter she hasn't answered
    my_ = 50
    s.rect(fx - 7, my_ - 13, 14, 13, sc.across('#6a3a2a', fx - 7, fx + 7), rx=1.4, stroke=ink('#6a3a2a'), sw=.35)
    s.circle(fx, my_ - 7, 4.4, '#f6eedc', stroke='#b08a3a', sw=.6)
    s.line(fx, my_ - 7, fx, my_ - 10, '#2a2a2e', .4)
    s.line(fx, my_ - 7, fx + 2.2, my_ - 6, '#2a2a2e', .4)
    for cx in (fx - 30, fx + 30):
        s.rect(cx - .8, my_ - 9, 1.6, 9, sc.across('#e7c066', cx - .8, cx + .8), stroke='#5a4418', sw=.2)
        s.ellipse(cx, my_ - .6, 2.6, .9, '#e7c066', stroke='#5a4418', sw=.2)
        s.rect(cx - .6, my_ - 14.4, 1.2, 5.6, '#f6f0e0')
        s.path(f'M{cx},{my_ - 17.4} q1.2,1.8 0,3 q-1.2,-1.2 0,-3 Z', '#ffd860')
        s.circle(cx, my_ - 15.6, 5, s.radial([(0, '#ffe9a8', .5), (1, '#ffe9a8', 0)], cx, my_ - 15.6, 5, user=True))
    jar(sc, fx - 20, my_, 5, 7, '#4a6a9a')
    s.path(f'M{fx + 14},{my_ - .4} l7,-1.4 l.8,4 l-7,1.4 Z' if False else f'M{fx + 13},{my_ - 6} l8,0 l0,5.6 l-8,0 Z', '#f6efdc', stroke='#b8a888', sw=.25)
    s.path(f'M{fx + 13},{my_ - 6} l4,3 l4,-3', None, stroke='#b8a888', sw=.25)
    # a picture over it: the downs, by somebody's aunt
    s.rect(fx - 13, 31.4 - 12, 26, 13, '#8a6a3a', stroke='#4a3418', sw=.4) if False else None

    # ---- her work table under the lamp: maps to mend ----
    tx = 322
    s.rect(tx + 3, 117, 58, 3.2, SHADOW, .3)
    for lx in (tx + 2, tx + 51):
        s.rect(lx, 98, 3, 20, sc.across('#6a4a30', lx, lx + 3), stroke=ink('#6a4a30'), sw=.3)
    s.rect(tx - 2, 92.6, 60, 5.6, sc.down('#9a7450', '#6a4a30', 92.6, 98.2), rx=.8, stroke=ink('#6a4a30'), sw=.4)
    s.path(f'M{tx + 3},{92.8} l30,-2.2 l1.4,1.4 l-30,2.4 Z', '#f0e2be', stroke='#a89060', sw=.25)                       # a map, unrolled
    s.path(f'M{tx + 6},{92} q8,-2.4 14,-.8 q6,1.2 10,-.8', None, stroke='#8a4a2a', sw=.3)
    s.path(f'M{tx + 8},{93} q10,-.4 22,-1.6', None, stroke='#4a6a9a', sw=.25)
    for k in range(3):                                                         # more, rolled
        s.rect(tx + 36 + k * 1.2, 88.4 - k * 2.6, 19, 2.8, sc.down('#f0e2be', '#c8b488', 88.4 - k * 2.6, 91.2 - k * 2.6), rx=1.4, stroke='#a89060', sw=.25)
    s.rect(tx + 24, 86.6, 4, 5, sc.across('#3a4a7a', tx + 24, tx + 28), rx=.8, stroke='#1a2040', sw=.25)                # ink
    s.line(tx + 26, 86.6, tx + 30, 78, '#f6f0e0', .5)
    # the lamp
    s.rect(tx + 9, 79.6, 6, 12, sc.across('#e7c066', tx + 9, tx + 15), rx=1, stroke='#5a4418', sw=.3)
    s.path(f'M{tx + 8},{80} Q{tx + 6.6},{72} {tx + 12},{69} Q{tx + 17.4},{72} {tx + 16},{80} Z', '#fff2c0', .85, stroke='#c8a04a', sw=.3)
    s.circle(tx + 12, 75, 22, s.radial([(0, '#ffe9a8', .7), (1, '#ffe9a8', 0)], tx + 12, 75, 22, user=True))
    # a map of the parish on the wall, pins in it
    s.rect(tx + 2, 40, 44, 30, '#6a4a30', stroke='#3a2818', sw=.4)
    s.rect(tx + 4, 42, 40, 26, s.linear([(0, '#f4e8c8'), (1, '#dcc89c')], 0, 42, 0, 68, user=True))
    s.path(f'M{tx + 6},{60} q8,-10 16,-6 q8,4 14,-8 q4,-2 6,2', None, stroke='#4a6a9a', sw=.5)
    s.path(f'M{tx + 8},{48} q10,6 20,0 q6,-2 12,2', None, stroke='#8a4a2a', sw=.35)
    for (px, py) in ((tx + 14, 54), (tx + 26, 50), (tx + 34, 58), (tx + 22, 62)):
        s.circle(px, py, .8, '#c8242c')
    s.path(f'M{tx + 10},{64} l3,-3 l3,2 l4,-4', None, stroke='#4f8a5c', sw=.35)

    # ---- the armchair by the fire, a rug, the cat's basket ----
    ax = 172
    s.ellipse(ax + 14, 138, 22, 3.4, SHADOW, .32)
    ch = '#8a4a4a'
    s.path(f'M{ax},{136} L{ax},{104} Q{ax + 1},{92} {ax + 13},{91} Q{ax + 25},{92} {ax + 26},{104} L{ax + 26},{136} Z', sc.across(ch, ax, ax + 26), stroke=ink(ch), sw=.5)
    s.path(f'M{ax + 3},{104} Q{ax + 13},{99} {ax + 23},{104} L{ax + 23},{120} L{ax + 3},{120} Z', sc.across(lit(ch, .12), ax + 3, ax + 23), stroke=ink(ch), sw=.3)
    for sgn in (0, 1):
        bx = ax - 4 if sgn == 0 else ax + 23
        s.path(f'M{bx},{136} L{bx},{114} Q{bx + 3.5},{109} {bx + 7},{114} L{bx + 7},{136} Z', sc.across(ch, bx, bx + 7), stroke=ink(ch), sw=.45)
    s.path(f'M{ax + 3},{120} L{ax + 23},{120} L{ax + 24},{128} L{ax + 2},{128} Z', sc.down(lit(ch, .15), ch, 120, 128), stroke=ink(ch), sw=.35)
    s.path(f'M{ax + 5},{98} q8,3 16,0 l0,9 q-8,3 -16,0 Z', sc.across('#e8a936', ax + 5, ax + 21), stroke=ink('#e8a936'), sw=.3)      # a cushion
    rug = 'M150,150 Q230,144 316,150 Q324,164 316,178 Q230,184 150,178 Q142,164 150,150 Z'
    s.path(rug, sc.down('#a84a3a', '#7a2e2a', 146, 182), stroke=ink('#a84a3a'), sw=.5)
    s.path('M160,153 Q230,148 306,153 Q312,164 306,175 Q230,180 160,175 Q154,164 160,153 Z', None, stroke='#e8c878', sw=.9)
    s.path('M172,157 Q230,153 294,157 Q298,164 294,171 Q230,175 172,171 Q168,164 172,157 Z', None, stroke='#3e6a5a', sw=.7)
    for k in range(7):
        x = 190 + k * 14
        s.path(f'M{x},{160} l4,4 l-4,4 l-4,-4 Z', '#e8c878', .85)
    for k in range(30):
        s.line(148 + r.uniform(-1, 1), 151 + k * .9, 144.6, 151 + k * .9 + r.uniform(-.6, .6), '#e8c878', .3, .8)
        s.line(318 + r.uniform(-1, 1), 151 + k * .9, 321.4, 151 + k * .9 + r.uniform(-.6, .6), '#e8c878', .3, .8)
    s.ellipse(302, 131, 11, 2, SHADOW, .3)
    s.path('M290,130 Q289,122 301,121.4 Q313,122 312,130 Q301,134 290,130 Z', sc.across('#b08a4a', 290, 312), stroke=ink('#b08a4a'), sw=.4)
    s.ellipse(301, 124.4, 9.4, 2.6, '#5a4a6a')
    for k in range(6):
        s.line(291 + k * 4, 126, 291.6 + k * 4, 131, '#7a5a2a', .3, .7)
    # light and shade
    s.path(f"M{D['x']},118.6 L{D['x'] + D['w']},118.6 L{D['x'] + D['w'] + 40},160 L{D['x'] + 4},160 Z", '#fff2c8', .0)
    sc.fade(0, 172, RW, 20, '#140c08', .4, up=True)
    sc.vignette(.42)

    # ---- pieces: the door from inside, at four angles ----
    for i, ang in enumerate((0, 30, 60, 84)):
        dp = R.piece(f'door-{i}', 38, 50, 42, 70, 0)
        garden_through(dp, D['x'], D['top'], D['bottom'], D['w'])
        door_leaf(dp, D['x'] + D['w'], D['top'], D['bottom'], D['w'], ang, '#2f6a50', horizon=80, hinge_left=False)
    gp = R.piece('logs', 236, 100, 40, 18, 0)                                  # laid in the grate (the game draws the fire over them)
    for dx, row, ln, r, a in ((-15, 0, 15, 2.6, -6), (-3, 0, 16, 2.8, 5), (-9, 1, 15, 2.5, -2)):
        log(gp, 256 + dx, 115 - r - row * 4.4, ln, r, ang=a, bark='#6a4a34')
    lp = R.piece('doorlight', 40, 116, 96, 56, 0)                              # daylight across the flags, when the door is open
    lp.s.path(f"M{D['x']},118.6 L{D['x'] + D['w']},118.6 L{D['x'] + D['w'] + 50},168 L{D['x'] + 10},168 Z",
              lp.s.linear([(0, '#fff2c8', .55), (1, '#fff2c8', 0)], 0, 118, 0, 168, user=True))
    return R


ROOMS = [room1, room2, room3, room4, room5, room6]

if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for fn in ROOMS:
        R = fn()
        R.s.save(f'{out}/room{R.number}.svg')
        for name, ps, x, y, w, h, base in R.pieces:
            ps.save(f'{out}/room{R.number}-{name}.svg')
        print(R.number, R.name, R.s.count, 'shapes', len(R.s.text()) // 1024, 'KB', flush=True)
