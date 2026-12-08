"""rooms.py: Little Foxcroft's five rooms and the title, as SVGs.

    python3 tools/foxcroft/rooms.py [OUT]     (from the top of the tree)

Each room is 384 by 192 room units. Things Evelyn can walk behind are
drawn again as front pieces: their own SVGs, with their place, which the
room files list as `front = NAME X Y W H BASELINE` (this script writes
those lines into disk/foxcroft/rooms/N.txt).
"""
import math, os, random, re, sys
from svg import Svg, smooth_d, blob, mix, f, limb
from nature import *
from letters import sign_text, width

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.join(HERE, '..', '..')


class Room:
    def __init__(self, number, name):
        self.number, self.name = number, name
        self.bg = Svg(RW, RH)
        self.fronts = []                 # (name, Svg, x, y, w, h, baseline)

    def front(self, name, x, y, w, h, baseline):
        s = Svg(w, h, x, y)
        self.fronts.append((name, s, x, y, w, h, baseline))
        return s


# ------------------------------------------------------------------ shared buildings
def stone_wall(s, rnd, x, y, w, h, base='#e6d6b4', dark='#c7b08a', light='#f3e7cc'):
    s.rect(x, y, w, h, s.linear([(0, light), (1, base)], 0, y, 0, y + h, user=True))
    for _ in range(int(w * h / 40)):
        sx, sy = rnd.uniform(x + 1, x + w - 3), rnd.uniform(y + 1, y + h - 2)
        s.rect(sx, sy, rnd.uniform(2.5, 5), rnd.uniform(1.4, 2.2), rnd.choice([dark, light, base]), rnd.uniform(.25, .55), rx=.6)


def window(s, x, y, w, h, frame='#f2ead8', glass='#2a3442', glow_=None, sill='#8a6a48', arch=False):
    s.rect(x - 1.2, y - 1.2, w + 2.4, h + 2.4, frame, rx=1)
    s.rect(x, y, w, h, glass)
    if glow_:
        s.rect(x, y, w, h, s.linear([(0, glow_, .85), (1, glow_, .35)], 0, y, 0, y + h, user=True))
    # leaded diamonds
    for i in range(1, 4):
        s.line(x + w * i / 4, y, x + w * i / 4, y + h, '#3b3330', .35, .7)
    for i in range(1, 3):
        s.line(x, y + h * i / 3, x + w, y + h * i / 3, '#3b3330', .35, .7)
    s.line(x + w / 2, y, x + w / 2, y + h, frame, 1.1)
    s.line(x + 1, y + 1, x + w * .4, y + h * .45, '#ffffff', .6, .35)
    s.rect(x - 2, y + h + .6, w + 4, 2.2, sill, rx=.5)


def roses(s, rnd, x0, x1, y0, y1, n=60):
    for _ in range(n * 2):
        s.smooth(blob(rnd.uniform(x0, x1), rnd.uniform(y0, y1), rnd.uniform(1.2, 2.6), 6, .25, rnd),
                 rnd.choice(['#2e4a2a', '#3d5e33', '#4f7240']))
    for _ in range(n):
        cx, cy = rnd.uniform(x0, x1), rnd.uniform(y0, y1)
        c = rnd.choice(['#c8424f', '#e0687a', '#f09aa4', '#b23140', '#f5c1c4'])
        s.circle(cx, cy, rnd.uniform(.7, 1.3), c)
        s.circle(cx - .3, cy - .3, .4, '#ffe3e6', .6)


def hollyhock(s, rnd, x, ground, h, colour):
    s.line(x, ground, x + rnd.uniform(-1, 1), ground - h, '#4c6a3a', .8)
    for k in range(int(h / 3)):
        yy = ground - 4 - k * 3
        s.smooth(blob(x + rnd.uniform(-1.4, 1.4), yy, 1.8 - k * .06, 6, .2, rnd), '#4f7240')
        if k > 2:
            s.circle(x + rnd.uniform(-1.2, 1.2), yy - 1, 1.6 - k * .05, colour)
            s.circle(x + rnd.uniform(-1, 1), yy - 1, .5, '#f8e8a0', .8)


def thatch(s, rnd, pts_, base='#b98a4c', dark='#8a6232', light='#e0b46e'):
    d = smooth_d(pts_, True, .3)
    s.path(d, s.linear([(0, light), (.5, base), (1, dark)], 0, min(p[1] for p in pts_), 0, max(p[1] for p in pts_), user=True))
    x0, x1 = min(p[0] for p in pts_), max(p[0] for p in pts_)
    y0, y1 = min(p[1] for p in pts_), max(p[1] for p in pts_)
    return x0, x1, y0, y1


def straw(s, rnd, x0, x1, y0, y1, inside, n, colours):
    for _ in range(n):
        x, y = rnd.uniform(x0, x1), rnd.uniform(y0, y1)
        if not inside(x, y):
            continue
        l = rnd.uniform(2, 5)
        s.line(x, y, x + rnd.uniform(-.6, .6), y + l, rnd.choice(colours), rnd.uniform(.3, .6), rnd.uniform(.4, .8))


# ------------------------------------------------------------------ room 1: Evelyn's cottage
def room1():
    r = Room(1, 'cottage')
    s = r.bg
    rnd = random.Random(11)
    sky(s, '#7f9fbe', '#dcc6ae', '#f6c88c', 110)
    glow(s, 300, 40, 140, '#fff0c0', .6)
    clouds(s, rnd, 14, 50, 5)
    hill(s, rnd, 78, 6, '#a7a58e', n=6)
    haze(s, 70, 30, '#f0d6b0', .45)
    hill(s, rnd, 92, 5, '#8c9470', n=7)
    treeline(s, rnd, 99, ['#7c5a44', '#9a6a46', '#b88454', '#d0a46c'])
    haze(s, 88, 24, '#f3dcb8', .4)
    ground(s, 112, '#7d8c4e', '#4d5c30')
    # the apple tree over the lane
    tree(s, rnd, 222, 128, 72, 60, ['#2e3f24', '#4a5e32', '#6e7f3e', '#a39a4a', '#c9a24a'])
    for _ in range(14):
        s.circle(rnd.uniform(200, 246), rnd.uniform(70, 100), 1.3, rnd.choice(['#c0392b', '#d35400', '#e5b13a']))
    # the cobbler's, across the lane
    stone_wall(s, rnd, 250, 84, 120, 52, '#d9c4a0', '#b8a07a', '#eadbbd')
    s.poly([(244, 86), (310, 58), (376, 86)], '#6b4b3a')
    s.poly([(244, 86), (310, 58), (310, 62), (250, 87)], '#8a6450')
    for k in range(1, 6):
        s.line(244 + k * 11, 86 - k * 4.6, 376 - k * 11, 86 - k * 4.6, '#5a3d2e', .5, .5)
    s.rect(296, 103, 26, 33, '#3e2a20')
    s.rect(298, 105, 22, 31, '#5d3b2a')
    for k in range(4):
        s.line(298, 108 + k * 7, 320, 108 + k * 7, '#4a2e20', .5)
    window(s, 260, 100, 26, 18, glow_='#f6c46a')
    window(s, 334, 100, 26, 18, glow_='#f6c46a')
    s.rect(270, 88, 76, 9, '#2f4a3a', rx=1)          # the shop's board
    for k in range(9):                                # gold letters, too small to read
        s.rect(276 + k * 7.5, 91, 5, 3, '#e0bb62', .85, rx=.6)
    # a boot on a bracket
    s.line(366, 92, 376, 92, '#2a2a2a', .8)
    s.path('M370,93 L370,101 L376,101 Q378,104 374,104 L367,104 Z', '#4a2e1f')
    # the wandering gate, leaning on the cobbler's door
    gate = Svg(RW, RH)
    for k in range(6):
        gate.rect(292 + k * 6.2, 112, 2.2, 24, '#e9e2d0', rx=.6)
        gate.poly([(292 + k * 6.2, 112), (293.1 + k * 6.2, 110), (294.2 + k * 6.2, 112)], '#e9e2d0')
    gate.rect(291, 116, 34, 2.2, '#d9d0bc')
    gate.rect(291, 130, 34, 2.2, '#d9d0bc')
    gate.line(293, 131, 323, 117, '#d9d0bc', 2)
    s.group(gate, 'rotate(-4 308 136)')
    s.ellipse(308, 137, 18, 1.6, '#2a2418', .3)
    # the lane: packed earth and cobbles, running away east
    s.path('M-5,141 C80,139 200,140 260,138 C310,136 350,136 390,135 L390,192 L-5,192 Z',
           s.linear([(0, '#b7a283'), (1, '#8d7a5e')], 0, 136, 0, 192, user=True))
    for _ in range(260):
        x, y = rnd.uniform(0, 384), rnd.uniform(140, 192)
        sz = .6 + (y - 140) / 52 * 2.2
        s.ellipse(x, y, sz * 1.3, sz * .7, rnd.choice(['#a08c6e', '#c4b190', '#8a785c', '#b19c7c']), .6)
    tufts(s, rnd, 0, 384, 139, 145, 60, ['#6f7e45', '#8c9a55'], (2, 4))
    for k in (0, 1):                     # cart ruts, and a puddle with the sky in it
        s.path(f'M-5,{160 + k * 14} C120,{156 + k * 14} 260,{150 + k * 12} 390,{144 + k * 10}', None, stroke='#7a6a50', sw=2.2 + k, op=.35)
    s.ellipse(236, 168, 22, 4, '#9fb5c4', .8)
    s.ellipse(236, 167.4, 18, 2.6, '#d8c9b4', .6)
    leaves_litter(s, rnd, 0, 384, 142, 190, 120, AUTUMN)
    rays(s, rnd, 330, -10, 6)
    # the cottage
    stone_wall(s, rnd, 16, 64, 158, 59)
    s.rect(16, 120, 158, 3, '#9a8a6e')
    window(s, 28, 80, 22, 17, glow_='#f9cf7a')
    window(s, 104, 80, 22, 17, glow_='#f9cf7a')
    # the door: rounded, bottle green, a brass knocker
    s.path('M60,123 L60,99 Q72,86 84,99 L84,123 Z', '#efe5cf')
    s.path('M62,123 L62,100 Q72,89 82,100 L82,123 Z', '#2f5d48')
    s.line(72, 92, 72, 123, '#234737', .6)
    for k in range(3):
        s.line(63, 104 + k * 6, 81, 104 + k * 6, '#40765b', .4, .7)
    s.circle(72, 105, 1.4, '#e0bb62')
    s.circle(78.5, 113, .8, '#e0bb62')
    s.rect(58, 122, 28, 2, '#a89678')
    # chimney
    stone_wall(s, rnd, 136, 18, 14, 34, '#d6c3a0', '#b09a76', '#e6d6b8')
    s.rect(134, 16, 18, 4, '#9a8468')
    s.rect(138, 12, 4, 5, '#a0553a')
    s.rect(144, 12, 4, 5, '#a0553a')
    # thatch, with an eyebrow dormer
    roof = [(8, 70), (24, 40), (60, 30), (110, 28), (150, 34), (178, 52), (184, 70), (150, 66), (96, 68), (50, 67)]
    x0, x1, y0, y1 = thatch(s, rnd, roof)
    st = Svg(RW, RH)
    straw(st, rnd, x0, x1, y0, y1, lambda x, y: True, 1000, ['#8a6232', '#e0b46e', '#a47a40', '#c99a58'])
    s.group(st, clip=s.clip(smooth_d(roof, True, .3)))
    s.path(smooth_d([(84, 50), (98, 40), (114, 50), (110, 58), (88, 58)]), '#c89a58')
    window(s, 91, 48, 14, 9, glow_='#f9cf7a', sill='#a47a40')
    s.path('M8,70 Q50,72 96,70 T184,70 L182,73 Q96,74 10,73 Z', '#6e4c26')
    s.path(smooth_d([(84, 50), (98, 40), (114, 50)], False), None, stroke='#8a6232', sw=1.4)
    # climbing roses round the door, hollyhocks, herbs
    roses(s, rnd, 54, 90, 88, 104, 40)
    roses(s, rnd, 52, 58, 96, 122, 16)
    roses(s, rnd, 86, 92, 96, 122, 16)
    for x, c in ((20, '#e88ab0'), (25, '#f5f0f0'), (134, '#c34a6a'), (160, '#e88ab0'), (167, '#f2d36b')):
        hollyhock(s, rnd, x, 123, rnd.uniform(22, 30), c)
    # the garden: lawn, flagstones to the gate gap
    s.path('M0,122 L200,122 L204,140 L0,141 Z', s.linear([(0, '#7f9450'), (1, '#5e7438')], 0, 122, 0, 141, user=True))
    tufts(s, rnd, 0, 200, 124, 140, 160, ['#8fa65a', '#6d8540', '#a7b86a'], (1.5, 3.5))
    flowers(s, rnd, 4, 196, 124, 138, 50, ['#f4f1e8', '#f2d36b', '#c79ad0', '#e88ab0'])
    for k, (x, y) in enumerate([(72, 124.5), (78, 127.5), (88, 130.5), (102, 132.5), (118, 134.5), (136, 137), (152, 139.5)]):
        s.ellipse(x, y, 5.4 + k * .3, 1.5 + k * .1, '#b9ab8e')
        s.ellipse(x - .6, y - .3, 4.6 + k * .3, 1.0 + k * .1, '#cfc2a6')
    # the flowerpot by the door, red geraniums
    s.path('M90,116 L102,116 L100.4,124.6 L91.6,124.6 Z', '#b5603a')
    s.rect(89.4, 115, 13.2, 2.4, '#c97448', rx=.6)
    s.path('M92,117 L93,124 L94,124 L93.6,117 Z', '#d98a5e', .6)
    roses(s, rnd, 90, 102, 108, 114, 0)
    for _ in range(7):
        s.circle(rnd.uniform(91, 101), rnd.uniform(107, 113), 1.1, rnd.choice(['#d6303f', '#e8414f', '#b8222f']))
    s.ellipse(96, 125, 7, 1.2, '#2a2418', .3)
    # the lane's edge and the light
    shade(s, 160, 192, '#20160c', .3)
    vignette(s, .3)

    # front piece: the picket fence and its two gateposts (no gate, of course)
    fp = r.front('fence', 0, 126, 204, 16, 138)
    for x in list(range(2, 140, 6)) + list(range(166, 200, 6)):
        fp.rect(x, 129, 2.4, 11, '#ece4d0', rx=.5)
        fp.poly([(x, 129), (x + 1.2, 127), (x + 2.4, 129)], '#ece4d0')
        fp.rect(x + 1.6, 129.5, .8, 10.5, '#c9bfa6', .8)
    fp.rect(0, 131, 141, 1.8, '#ddd3bc')
    fp.rect(0, 136.5, 141, 1.8, '#ddd3bc')
    fp.rect(165, 131, 38, 1.8, '#ddd3bc')
    fp.rect(165, 136.5, 38, 1.8, '#ddd3bc')
    for x in (139.5, 161.5):
        fp.rect(x, 124.5, 4, 17, '#d8ceb6', rx=.6)
        fp.rect(x - .5, 123.6, 5, 2, '#efe8d8', rx=.6)
        fp.rect(x + 2.6, 125, 1.4, 16.5, '#b8ad94', .7)
    # hinges where the gate used to hang
    fp.rect(141.4, 129, 3, 1.1, '#4a4a4a')
    fp.rect(141.4, 136, 3, 1.1, '#4a4a4a')
    return r


# ------------------------------------------------------------------ room 2: the High Street
def timber_front(s, rnd, x, y, w, h, beams='#2a211c', plaster='#efe6d2'):
    s.rect(x, y, w, h, s.linear([(0, '#f7efdc'), (1, plaster)], 0, y, 0, y + h, user=True))
    for k in range(0, int(w) + 1, 14):
        s.rect(x + k - 1, y, 2.4, h, beams)
    s.rect(x, y, w, 2.6, beams)
    s.rect(x, y + h * .48, w, 2.4, beams)
    s.rect(x, y + h - 2.4, w, 2.4, beams)
    for k in range(0, int(w) - 13, 28):
        s.line(x + k, y + 2, x + k + 14, y + h * .48, beams, 1.6)


def room2():
    r = Room(2, 'highstreet')
    s = r.bg
    rnd = random.Random(22)
    sky(s, '#7a9cbc', '#dcc7b0', '#f4c48a', 110)
    glow(s, 190, 40, 110, '#fff0c0', .3)
    clouds(s, rnd, 10, 46, 5)
    treeline(s, rnd, 92, ['#7c5a44', '#9a6a46', '#b88454', '#d0a46c'])
    haze(s, 80, 26, '#f3dcb8', .45)
    # the street curving away: little houses down the hill, a spire beyond
    s.poly([(258, 30), (262, 14), (266, 30)], '#7d7468')
    s.rect(254, 30, 16, 40, '#8c8273')
    for k, (x, w, hgt, c) in enumerate([(132, 30, 30, '#d9c7a4'), (160, 26, 34, '#e3d2b0'), (184, 24, 30, '#cdb994'),
                                        (206, 28, 36, '#e0cba6'), (232, 22, 30, '#d4bf9a')]):
        top = 114 - hgt
        s.rect(x, top, w, hgt, c)
        s.poly([(x - 2, top), (x + w / 2, top - 10), (x + w + 2, top)], rnd.choice(['#7a5546', '#6b4b3a', '#8a6450']))
        s.rect(x + w * .3, top + hgt * .35, w * .35, hgt * .3, '#f6cc78', .85)
    haze(s, 76, 46, '#f3dcb8', .35)
    ground(s, 110, '#a4917a', '#7d6c58')
    # the post office, left
    stone_wall(s, rnd, 0, 58, 124, 72, '#dcc6a2', '#b89f7a', '#ecdcbc')
    s.poly([(-6, 60), (40, 26), (130, 26), (132, 60)], '#5f4436')
    for k in range(1, 7):
        s.line(-6 + k * 5, 60 - k * 5, 132, 60 - k * 5.6, '#4c352a', .5, .5)
    s.rect(4, 62, 116, 12, '#a3262d', rx=1)
    sign_text(s, 'POST OFFICE', 62, 64.5, 7, '#f2e2b4', centre=True)
    # the bow window: stamps, sweets and pickled onions
    s.path('M10,124 L10,86 Q36,78 62,86 L62,124 Z', '#f0e8d4')
    s.path('M13,122 L13,88 Q36,81 59,88 L59,122 Z', '#3b4048')
    s.path('M13,122 L13,88 Q36,81 59,88 L59,122 Z', s.linear([(0, '#f8d58a', .7), (1, '#f8d58a', .2)], 0, 82, 0, 122, user=True))
    for row in range(2):
        for k in range(5):
            jx, jy = 17 + k * 8.6, 104 + row * 9
            s.rect(jx, jy, 6.4, 8, '#dfe8e0', .75, rx=1)
            for b in range(3):
                s.circle(jx + 1.6 + (b % 2) * 3, jy + 6 - b * 2, 1.3, '#efe9c8')
            s.rect(jx, jy - 1, 6.4, 1.6, '#b0402e', rx=.5)
    for k in range(6):
        s.rect(16 + k * 7, 92, 5, 6, rnd.choice(['#c83c3c', '#3c6cc8', '#e0b040', '#3c9a5c']), rx=.3)
    for k in range(1, 4):
        s.line(13 + k * 11.5, 87, 13 + k * 11.5, 122, '#efe6d0', .8)
    s.rect(8, 123, 56, 3, '#8a6a48')
    # the door, and the hatch Mrs Pettigrew talks through
    s.rect(72, 90, 22, 40, '#efe6d0')
    s.rect(74, 92, 18, 38, '#a3262d')
    s.rect(77, 96, 12, 10, '#f6d690', .8)
    s.circle(89, 113, .9, '#e0bb62')
    # the pillar box
    s.rect(104, 104, 10, 26, '#c0262b', rx=4)
    s.rect(103, 102, 12, 5, '#a01e22', rx=2.5)
    s.rect(106, 112, 6, 1.2, '#2a1a1a')
    s.rect(104, 127, 10, 3, '#2a2a2a')
    # the Half-Crowned Hare, right: crooked, and proud of it
    pub = Svg(RW, RH)
    timber_front(pub, rnd, 262, 52, 132, 78)
    pub.poly([(254, 54), (300, 20), (400, 22), (400, 54)], '#4b3d38')
    for k in range(1, 7):
        pub.line(254 + k * 7, 54 - k * 5, 400, 54 - k * 5.2, '#3a2e2a', .5, .5)
    pub.rect(352, 6, 12, 20, '#8a5a44')
    for wx in (274, 334):
        window(pub, wx, 96, 30, 20, frame='#2a211c', glow_='#ffc867', sill='#2a211c')
        window(pub, wx + 3, 62, 24, 14, frame='#2a211c', glow_='#ffd98a', sill='#2a211c')
    pub.rect(310, 96, 18, 34, '#2a211c')
    pub.path('M312,130 L312,100 Q319,93 326,100 L326,130 Z', '#5c2e24')
    pub.rect(306, 86, 26, 6, '#2a211c')
    s.group(pub)
    s.rect(258, 128, 130, 3, '#6a5a48')
    # the hanging sign's bracket (the sign itself swings: the game draws it)
    s.line(262, 66, 236, 66, '#2a2a2a', 1.4)
    s.path('M262,72 Q250,70 240,66', None, stroke='#2a2a2a', sw=.8)
    # benches and a bicycle against the pub
    s.rect(344, 132, 30, 2.2, '#6b4a30')
    s.rect(346, 134, 2, 6, '#4a3020')
    s.rect(370, 134, 2, 6, '#4a3020')
    s.circle(268, 132, 6, None, stroke='#2a2a2a', sw=.8)
    s.circle(286, 132, 6, None, stroke='#2a2a2a', sw=.8)
    s.polyline([(268, 132), (275, 124), (286, 132), (278, 132), (275, 124), (284, 124)], '#2c5a8a', 1)
    # the street: cobbles, getting smaller as they go
    s.path('M-5,131 L128,129 L160,113 L228,113 L256,131 L390,134 L390,192 L-5,192 Z',
           s.linear([(0, '#a8977c'), (1, '#7f6e58')], 0, 112, 0, 192, user=True))
    for _ in range(700):
        y = rnd.uniform(113, 192)
        t = (y - 113) / 79
        half = 40 + t * 200
        x = rnd.uniform(194 - half, 194 + half)
        sz = .5 + t * 2.4
        s.ellipse(x, y, sz * 1.2, sz * .6, rnd.choice(['#b6a486', '#9a8a70', '#c6b696', '#8c7c64']), .75)
    leaves_litter(s, rnd, 0, 384, 132, 190, 80, AUTUMN)
    tufts(s, rnd, 0, 128, 128, 133, 30, ['#6f7e45', '#8c9a55'], (1.5, 3))
    # the path down to the millpond, at the front
    s.path('M150,192 Q170,176 178,168 L214,168 Q222,178 246,192 Z', '#6f7d48', .5)
    shade(s, 160, 192, '#20160c', .35)
    vignette(s, .3)

    # front piece: the signpost, all three arms pointing to NOWHERE
    fp = r.front('signpost', 162, 104, 64, 50, 152)
    fp.rect(193, 108, 3, 44, '#6b4f36')
    fp.rect(194.6, 108, 1.2, 44, '#8a6a4a', .7)
    fp.ellipse(194.5, 152, 5, 1.2, '#20160c', .35)
    for (x0, y0, w, h, flip) in ((196, 110, 30, 7, 0), (163, 119, 30, 7, 1), (196, 128, 26, 6, 0)):
        if flip:
            fp.poly([(x0 + 5, y0), (x0 + w, y0), (x0 + w, y0 + h), (x0 + 5, y0 + h), (x0, y0 + h / 2)], '#efe6d0')
        else:
            fp.poly([(x0, y0), (x0 + w - 5, y0), (x0 + w, y0 + h / 2), (x0 + w - 5, y0 + h), (x0, y0 + h)], '#efe6d0')
        sign_text(fp, 'NOWHERE', x0 + w / 2 + (1.5 if flip else -1.5), y0 + h * .22, h * .56, '#2a211c', sw=.45, centre=True)
    fp.circle(194.5, 107.5, 2.2, '#6b4f36')
    return r


# ------------------------------------------------------------------ room 3: the green and St Aldhelm's
def room3():
    r = Room(3, 'green')
    s = r.bg
    rnd = random.Random(33)
    sky(s, '#7896b6', '#d8c3ae', '#f2c08a', 120)
    glow(s, 70, 30, 160, '#fff0c0', .5)
    clouds(s, rnd, 10, 46, 6)
    hill(s, rnd, 86, 5, '#a3a08a', n=6)
    treeline(s, rnd, 104, ['#6e5a48', '#8c6a4c', '#aa845a', '#c6a272'])
    haze(s, 90, 30, '#f3dcb8', .45)
    ground(s, 112, '#7f9150', '#4f6232')
    # St Aldhelm's: the nave, then the tower with its clock
    stone_wall(s, rnd, 226, 70, 158, 52, '#c9b897', '#a89676', '#ddcfb0')
    s.poly([(220, 72), (250, 46), (390, 46), (390, 72)], '#6d655e')
    for k in range(1, 6):
        s.line(220 + k * 6, 72 - k * 5, 390, 72 - k * 5.2, '#5a534d', .5, .5)
    for wx in (238, 262, 352):
        s.path(f'M{wx},112 L{wx},88 Q{wx + 6},80 {wx + 12},88 L{wx + 12},112 Z', '#e6dcc4')
        s.path(f'M{wx + 1.5},111 L{wx + 1.5},89 Q{wx + 6},83 {wx + 10.5},89 L{wx + 10.5},111 Z', '#46506a')
        for k in range(1, 4):
            s.line(wx + 1.5, 89 + k * 5.5, wx + 10.5, 89 + k * 5.5, '#c9a24a', .4, .6)
        s.line(wx + 6, 84, wx + 6, 111, '#c9a24a', .4, .6)
    stone_wall(s, rnd, 296, 18, 56, 104, '#cdbd9c', '#a89676', '#e2d4b6')
    for k in range(5):
        s.rect(294 + k * 12, 12, 8, 7, '#cdbd9c')
    s.rect(294, 18, 60, 3, '#a89676')
    s.path('M316,82 L316,64 Q324,56 332,64 L332,82 Z', '#3a3a44')
    for k in range(4):
        s.line(318 + k * 4, 64, 318 + k * 4, 82, '#6a6052', .8)
    # the clock face (the hands are the game's: they go backwards)
    s.circle(324, 44, 11, '#2a2a2a')
    s.circle(324, 44, 9.6, '#f2ebd8')
    for k in range(12):
        a = k * math.pi / 6
        s.line(324 + math.cos(a) * 7.4, 44 + math.sin(a) * 7.4, 324 + math.cos(a) * 8.8, 44 + math.sin(a) * 8.8, '#2a2a2a', .7 if k % 3 else 1.2)
    # the churchyard: a wall, a yew, a few old stones
    canopy(s, rnd, 372, 90, 16, 30, ['#14241a', '#1f3424', '#2c4630', '#3c5a3c'], n=18)
    for gx in (276, 300, 340):
        s.path(f'M{gx},124 L{gx},114 Q{gx + 4},109 {gx + 8},114 L{gx + 8},124 Z', '#a8a094')
        s.path(f'M{gx + 5},124 L{gx + 5},115 Q{gx + 7},112 {gx + 8},114 L{gx + 8},124 Z', '#86807a', .6)
    stone_wall(s, rnd, 182, 116, 202, 12, '#bfae8e', '#9c8a6c', '#d6c6a6')
    s.rect(182, 115, 202, 2, '#8a7a60')
    # the lychgate
    s.rect(204, 100, 3, 28, '#4a3628')
    s.rect(232, 100, 3, 28, '#4a3628')
    s.poly([(198, 102), (219, 86), (240, 102)], '#5a4234')
    s.poly([(200, 101), (219, 88), (219, 92), (204, 102)], '#6e5444')
    s.rect(207, 116, 25, 12, '#2a221c')
    for k in range(5):
        s.rect(208 + k * 5, 117, 2, 11, '#6a5040')
    # the noticeboard
    s.rect(176, 112, 2, 18, '#4a3628')
    s.rect(192, 112, 2, 18, '#4a3628')
    s.rect(173, 106, 24, 15, '#3e5a3a', rx=1)
    s.rect(175, 108, 20, 11, '#c9b48a')
    for k in range(4):
        s.rect(176 + (k % 2) * 9, 109 + (k // 2) * 5, 7, 4, '#f2ead6', rx=.3)
    # the green and its gravel path
    s.path('M-5,126 L384,128 L390,192 L-5,192 Z', s.linear([(0, '#86995a'), (1, '#55693a')], 0, 126, 0, 192, user=True))
    s.path('M-5,148 C60,146 150,140 214,129 L226,129 C240,146 300,170 330,192 L270,192 C240,170 210,150 190,142 C150,150 60,158 -5,160 Z',
           s.linear([(0, '#d6c7a4'), (1, '#b8a682')], 0, 128, 0, 192, user=True))
    for _ in range(240):
        y = rnd.uniform(130, 192)
        x = rnd.uniform(0, 330)
        s.circle(x, y, rnd.uniform(.3, .7), rnd.choice(['#a89676', '#e6dabc', '#8c7c64']), .5)
    tufts(s, rnd, 0, 384, 128, 192, 380, ['#90a65e', '#6d8540', '#a7b86a', '#5c7236'], (1.5, 4.5))
    flowers(s, rnd, 0, 384, 130, 190, 50, ['#f4f1e8', '#f2d36b'])
    leaves_litter(s, rnd, 0, 220, 130, 192, 160, AUTUMN)
    # the old oak's shadow and roots (the trunk is a front piece)
    s.ellipse(96, 162, 52, 7, '#1e2614', .35)
    canopy(s, rnd, 96, 58, 96, 54, ['#3a2a18', '#5e3e1c', '#86542a', '#b0763a', '#d6a252', '#ecc472'], n=30, size=(.18, .32))
    shade(s, 166, 192, '#20160c', .3)
    vignette(s, .3)

    fp = r.front('oak', 60, 60, 74, 106, 160)
    fp.path('M78,164 C84,150 86,120 84,96 C82,84 74,74 70,66 L80,70 C86,78 92,82 96,78 C100,70 104,66 112,62 L108,72 '
            'C104,84 106,120 110,150 C112,158 118,163 128,165 L66,165 Z', '#4a3826')
    fp.path('M98,80 C100,110 104,140 110,160 L118,164 C110,150 106,120 106,96 C106,86 104,80 98,80 Z', '#2e2218', .6)
    fp.path('M80,150 C82,120 84,100 82,88', None, stroke='#6e5640', sw=1.6, op=.6)
    for k in range(14):
        y0 = 92 + k * 5
        fp.path(f'M{79 + (k % 3)},{y0} Q{88},{y0 + 1.6} {104 - (k % 2) * 2},{y0 - .6}', None, stroke='#2e2218', sw=.5, op=.6)
    # the knot that looks a little like a face, if you're in that sort of mood
    fp.ellipse(94, 119, 3.4, 2.6, '#1a120c')
    fp.ellipse(90, 108, 1.6, 1.1, '#1a120c')
    fp.ellipse(98, 108, 1.6, 1.1, '#1a120c')
    for side_ in (-1, 1):
        fp.path(f'M{94 + side_ * 14},164 Q{94 + side_ * 22},160 {94 + side_ * 34},165 L{94 + side_ * 12},165 Z', '#4a3826')
    return r


# ------------------------------------------------------------------ room 4: the millpond
POND = [(122, 126), (196, 118), (300, 120), (364, 128), (374, 146), (346, 164), (260, 170), (170, 168), (128, 156), (116, 140)]


def room4():
    r = Room(4, 'millpond')
    s = r.bg
    rnd = random.Random(44)
    sky(s, '#7ea4c4', '#dcd0bc', '#f4cc94', 120)
    glow(s, 230, 36, 150, '#fff2c8', .55)
    clouds(s, rnd, 10, 50, 6)
    hill(s, rnd, 84, 6, '#a9ab92', n=6)
    treeline(s, rnd, 104, ['#5a6248', '#7a7a50', '#a08656', '#c6a66a'])
    haze(s, 92, 26, '#f3dcb8', .45)
    ground(s, 112, '#7f9450', '#4d6230')
    # the mill: stone, a slate roof, a wheel that hasn't turned in years
    stone_wall(s, rnd, 8, 56, 92, 66, '#d2c2a0', '#ad9a78', '#e4d6b8')
    s.poly([(2, 58), (54, 24), (106, 58)], '#5c5a5e')
    for k in range(1, 6):
        s.line(2 + k * 8.7, 58 - k * 5.7, 106 - k * 8.7, 58 - k * 5.7, '#48464a', .5, .6)
    window(s, 22, 70, 14, 12, glow_=None)
    window(s, 60, 70, 14, 12, glow_=None)
    s.rect(38, 96, 16, 26, '#4a3a2c')
    s.circle(104, 98, 24, '#4a3624')
    s.circle(104, 98, 21, '#6b5038')
    s.circle(104, 98, 16, '#4a3624')
    s.circle(104, 98, 5, '#2e2218')
    for k in range(12):
        a = k * math.pi / 6 + .1
        s.line(104 + math.cos(a) * 5, 98 + math.sin(a) * 5, 104 + math.cos(a) * 23, 98 + math.sin(a) * 23, '#5a422c', 1.6)
    for k in range(10):
        s.circle(104 + rnd.uniform(-18, 18), 98 + rnd.uniform(-18, 18), rnd.uniform(1, 2.4), '#4f7a3c', .6)
    # the willow, trunk now, fronds later (some hang in front)
    trunk(s, 334, 132, 70, 12, 8, '#5a4a36', '#3a2e22', lean=4)
    canopy(s, rnd, 330, 58, 54, 32, ['#4a5a2c', '#6a7a38', '#8c9a48', '#b0b45c', '#d0c66e'], n=22)
    for _ in range(120):
        x = rnd.uniform(282, 384)
        y0 = rnd.uniform(46, 76)
        L = rnd.uniform(30, 64)
        s.path(f'M{f(x)},{f(y0)} Q{f(x + 3)},{f(y0 + L * .5)} {f(x + rnd.uniform(-2, 4))},{f(y0 + L)}', None,
               stroke=rnd.choice(['#8c9a48', '#b0b45c', '#6a7a38', '#d0c66e']), sw=rnd.uniform(.5, 1.1), op=.85)
    # the bank and the pond
    s.path('M-5,118 L384,118 L390,192 L-5,192 Z', s.linear([(0, '#86995a'), (1, '#58703a')], 0, 118, 0, 192, user=True))
    tufts(s, rnd, 0, 384, 120, 192, 300, ['#90a65e', '#6d8540', '#a7b86a', '#5c7236'], (1.5, 4.5))
    s.path(smooth_d([(x, y + 2) for x, y in POND]), '#4c5a34', .6)
    s.path(smooth_d(POND), s.linear([(0, '#e7d8b8'), (.25, '#a9bccb'), (1, '#4c6c7c')], 0, 118, 0, 170, user=True))
    wc = s.clip(smooth_d(POND))
    w = Svg(RW, RH)
    # reflections: the willow, the sky's glow, ripples of light
    w.ellipse(330, 150, 34, 10, '#6a7a38', .15)
    w.ellipse(230, 132, 60, 5, '#fff2c8', .35)
    for _ in range(40):
        y = rnd.uniform(124, 168)
        w.ellipse(rnd.uniform(120, 370), y, rnd.uniform(4, 14), .5, '#f6efdc', rnd.uniform(.2, .5))
    for _ in range(14):                  # lily pads, a few flowers
        x, y = rnd.uniform(140, 340), rnd.uniform(140, 166)
        w.ellipse(x, y, 3.4, 1.3, '#4e7a3a')
        w.poly([(x, y), (x + 3.4, y - .4), (x + 3.4, y + .4)], '#41623a')
        if rnd.random() < .35:
            w.circle(x - 1, y - .8, .9, '#f6d6e0')
    s.group(w, clip=wc)
    s.path(smooth_d(POND), None, stroke='#5c6a3e', sw=1.2, op=.7)
    # the path down from the High Street and round the bank
    s.path('M40,118 L95,118 Q108,140 96,170 Q150,182 384,178 L384,192 L-5,192 L-5,170 Q40,150 40,118 Z',
           s.linear([(0, '#c9b896', .8), (1, '#a89474', .9)], 0, 118, 0, 192, user=True))
    for _ in range(200):
        s.circle(rnd.uniform(0, 384), rnd.uniform(150, 192), rnd.uniform(.3, .8), rnd.choice(['#8c7c64', '#e6dabc']), .5)
    leaves_litter(s, rnd, 0, 384, 150, 192, 90, AUTUMN)
    shade(s, 168, 192, '#20160c', .3)
    vignette(s, .3)

    # front piece: the sign on its post
    sg = r.front('sign', 64, 120, 50, 36, 154)
    sg.rect(88, 132, 2, 22, '#5a4230')
    sg.rect(66, 122, 46, 14, '#efe6d0', rx=.6)
    sg.rect(66.6, 122.6, 44.8, 12.8, None, stroke='#5a4230', sw=.4)
    sign_text(sg, 'BEWARE OF', 89, 124.4, 3.4, '#7a2020', sw=.4, centre=True)
    sign_text(sg, 'THE BOG-BARROW', 89, 129.6, 3.0, '#7a2020', sw=.4, centre=True)
    sg.ellipse(89, 154, 4, 1, '#20160c', .3)
    # front piece: reeds and bulrushes on the near bank
    fp = r.front('reeds', 112, 128, 56, 54, 176)
    for _ in range(60):
        x = rnd.uniform(116, 164)
        base = rnd.uniform(168, 180)
        h = rnd.uniform(16, 44)
        lean = rnd.uniform(-4, 4)
        fp.path(f'M{f(x - .7)},{f(base)} Q{f(x + lean * .4)},{f(base - h * .6)} {f(x + lean)},{f(base - h)} '
                f'Q{f(x + lean * .3 + .5)},{f(base - h * .5)} {f(x + .7)},{f(base)} Z',
                rnd.choice(['#6d7a3a', '#8c9446', '#a6a856', '#5a6a30']))
    for _ in range(8):
        x = rnd.uniform(120, 160)
        top = rnd.uniform(132, 146)
        fp.line(x, top, x, top + 34, '#6d6a3a', .6)
        fp.rect(x - 1.1, top, 2.2, 7, '#5a3a22', rx=1)
    return r


# ------------------------------------------------------------------ room 5: the Briar-Toll
def beech(s, rnd, x, ground_, w, top=-5, light='#e4e2da'):
    s.path(f'M{f(x - w / 2)},{f(ground_)} C{f(x - w * .42)},{f(ground_ - 40)} {f(x - w * .38)},{f(top + 40)} {f(x - w * .36)},{f(top)} '
           f'L{f(x + w * .36)},{f(top)} C{f(x + w * .38)},{f(top + 40)} {f(x + w * .42)},{f(ground_ - 40)} {f(x + w / 2)},{f(ground_)} Z',
           s.linear([(0, '#8c8a84'), (.35, '#b8b6ae'), (1, '#6a6862')], x - w / 2, 0, x + w / 2, 0, user=True))
    s.path(f'M{f(x - w * .2)},{f(top)} C{f(x - w * .22)},{f(top + 50)} {f(x - w * .25)},{f(ground_ - 30)} {f(x - w * .3)},{f(ground_)}',
           None, stroke=light, sw=w * .12, op=.4)
    for _ in range(int((ground_ - top) / 14)):
        y = rnd.uniform(top + 5, ground_ - 6)
        s.path(f'M{f(x - w * .3)},{f(y)} Q{f(x)},{f(y + 1.4)} {f(x + w * .3)},{f(y)}', None, stroke='#6a6862', sw=.4, op=.5)
    s.path(f'M{f(x - w / 2 - 3)},{f(ground_ + 1)} Q{f(x - w / 2)},{f(ground_ - 5)} {f(x)},{f(ground_ - 4)} '
           f'Q{f(x + w / 2)},{f(ground_ - 5)} {f(x + w / 2 + 3)},{f(ground_ + 1)} Z', '#7a7872')
    s.ellipse(x, ground_ + 1, w * .9, 1.8, '#1e1610', .3)


def briars(s, rnd, x0, x1, y0, y1, n, parted=False):
    for _ in range(n):
        x = rnd.uniform(x0, x1)
        y = rnd.uniform(y0, y1)
        if parted and 120 + 0 < y < 182 and abs(x - 336) < 22 + (y - 120) * .25:
            continue
        L = rnd.uniform(16, 40)
        a = rnd.uniform(0, 2 * math.pi)
        c = rnd.choice(['#3a2a24', '#4a3226', '#5a3a2a', '#2e3a24'])
        pts_ = [(x, y)]
        for k in range(4):
            a += rnd.uniform(-.8, .8)
            x += math.cos(a) * L / 4
            y += math.sin(a) * L / 4
            pts_.append((x, y))
        s.path(smooth_d(pts_, closed=False), None, stroke=c, sw=rnd.uniform(.8, 1.8))
        for px, py in pts_[1:]:
            s.poly([(px, py), (px + rnd.uniform(-2, 2), py - 2), (px + 1, py)], '#6a4a3a')
        if rnd.random() < .3:
            s.smooth(blob(pts_[-1][0], pts_[-1][1], 2, 5, .3, rnd), rnd.choice(['#5a6a34', '#7a5a2a', '#8a3a24']))
        if rnd.random() < .15:
            s.circle(pts_[2][0], pts_[2][1], 1.1, '#2a1424')
            s.circle(pts_[2][0] - .3, pts_[2][1] - .3, .35, '#8a6a8a')


def room5():
    r = Room(5, 'briartoll')
    s = r.bg
    rnd = random.Random(55)
    sky(s, '#c8b090', '#e8cfa0', '#f6d8a0', 192)
    # deep in the wood, golden light; a pale glow where the path goes east
    glow(s, 340, 120, 120, '#fff6d6', .8)
    for k, col in enumerate(['#b89a7a', '#a88a6a', '#987a5c']):
        for _ in range(8):
            beech(s, rnd, rnd.uniform(0, 384), 112 + k * 4, rnd.uniform(3, 6) + k, -5, '#efe6d6')
        haze(s, 40 + k * 20, 90, '#f6dcb0', .3)
    canopy(s, rnd, 190, 6, 240, 30, BEECH, n=50, size=(.04, .1))
    ground(s, 112, '#b0703a', '#6a3a1e')
    leaves_litter(s, rnd, 0, 384, 112, 192, 900, BEECH + ['#5a3a22'])
    rays(s, rnd, 260, -20, 8, '#fff2c8', .12)
    for x, g_, w in ((24, 178, 22), (96, 140, 12), (150, 128, 8), (246, 132, 10)):
        beech(s, rnd, x, g_, w, -5)
    # the path: east, into the light, and up to the green
    s.path('M-5,152 C80,150 180,146 280,140 L384,134 L384,150 C300,156 200,170 120,178 L-5,182 Z', '#c9a072', .55)
    s.path('M60,118 L110,118 C120,132 140,140 170,146 L120,150 C96,140 70,130 60,118 Z', '#c9a072', .5)
    # the toll-stone
    s.path('M236,158 L238,132 Q250,124 262,132 L264,158 Z', '#9a968a')
    s.path('M250,128 Q262,132 264,158 L254,158 Z', '#7a766a', .6)
    for k in range(12):
        s.smooth(blob(rnd.uniform(237, 262), rnd.uniform(146, 158), 2.2, 6, .3, rnd), rnd.choice(['#5a7a34', '#6e8a3c', '#4a6a2c']))
    sign_text(s, 'TOLL', 250, 133, 4, '#4a463e', sw=.5, centre=True)
    s.line(242, 140, 258, 140, '#4a463e', .4)
    s.line(242, 143, 256, 143, '#4a463e', .4)
    s.ellipse(250, 158, 16, 2, '#1e1610', .35)
    s.circle(342, 140, 30, s.radial([(0, '#fffbe8', .8), (1, '#fff2c8', 0)], 342, 140, 30, user=True))
    shade(s, 164, 192, '#1a0e06', .35)
    vignette(s, .4)

    # the briars, shut, and (once the toll is paid) parted
    shut = r.front('briars', 276, 54, 108, 138, 192)
    briars(shut, random.Random(5), 284, 384, 60, 186, 240)
    opened = r.front('parted', 276, 54, 108, 138, 192)
    briars(opened, random.Random(5), 284, 384, 60, 186, 240, parted=True)
    # a near beech trunk Evelyn can walk behind
    near = r.front('beech', 168, -5, 40, 180, 172)
    beech(near, rnd, 188, 172, 18, -5)
    return r


# ------------------------------------------------------------------ the title
def title():
    s = Svg(RW, 216)
    rnd = random.Random(77)
    g = s.linear([(0, '#141a33'), (.5, '#3a3a5e'), (.8, '#8a5a6a'), (1, '#d68a5a')], 0, 0, 0, 150, user=True)
    s.rect(0, 0, RW, 216, g)
    for _ in range(90):
        s.circle(rnd.uniform(0, RW), rnd.uniform(0, 90), rnd.uniform(.2, .7), '#fff6e0', rnd.uniform(.3, .9))
    glow(s, 300, 40, 60, '#fff6d6', .5)
    s.circle(300, 40, 13, '#f6ecd0')
    s.circle(296, 37, 3, '#e6dcc0', .6)
    s.circle(304, 44, 2, '#e6dcc0', .6)
    for k, (y, col) in enumerate([(120, '#4a3e5a'), (132, '#3a3048'), (146, '#2a2236')]):
        hill(s, rnd, y, 7, col, 216, n=6)
        haze(s, y - 4, 16, '#d68a7a', .18)
    # the village in the valley: roofs, lit windows, the spire
    for k in range(16):
        x = 70 + k * 15 + rnd.uniform(-4, 4)
        y = 160 + rnd.uniform(-4, 6)
        w = rnd.uniform(9, 14)
        s.rect(x, y, w, 10, '#221c2a')
        s.poly([(x - 1.5, y), (x + w / 2, y - 6), (x + w + 1.5, y)], '#1a1622')
        if rnd.random() < .8:
            s.rect(x + w * .3, y + 3, 2.4, 2.4, '#ffc867')
    s.rect(206, 128, 10, 32, '#1a1622')
    s.poly([(204, 128), (211, 104), (218, 128)], '#1a1622')
    mist(s, rnd, 172, 6, .22, '#e8c8c8')
    s.path('M-5,216 L-5,180 C60,170 140,178 200,186 C260,192 330,176 390,182 L390,216 Z', '#100c18')
    tufts(s, rnd, 0, 384, 182, 214, 200, ['#1a1622', '#221c2a'], (3, 8), 1)
    # a lone figure on the hill, looking down at it all
    s.ellipse(80, 177.6, 3.2, 3.4, '#100c18')
    s.path('M76.6,180 L83.4,180 L85,196 L75,196 Z', '#100c18')
    s.path('M77,176 Q74,182 75,186 L78,180 Z', '#100c18')
    # rooks
    for _ in range(9):
        x, y = rnd.uniform(40, 360), rnd.uniform(60, 110)
        k = rnd.uniform(.8, 1.4)
        s.path(f'M{f(x - 4 * k)},{f(y)} Q{f(x - 2 * k)},{f(y - 2 * k)} {f(x)},{f(y)} Q{f(x + 2 * k)},{f(y - 2 * k)} {f(x + 4 * k)},{f(y)} '
               f'Q{f(x + 2 * k)},{f(y - .8 * k)} {f(x)},{f(y + .8 * k)} Q{f(x - 2 * k)},{f(y - .8 * k)} {f(x - 4 * k)},{f(y)} Z', '#0c0a12')
    vignette(s, .5)
    return s


ROOMS = [room1, room2, room3, room4, room5]


def write_room(r, out):
    r.bg.save(os.path.join(out, f'room{r.number}.svg'))
    lines = []
    for name, sv, x, y, w, h, base in r.fronts:
        sv.save(os.path.join(out, f'room{r.number}-{name}.svg'))
        lines.append(f'front = room{r.number}-{name} {x} {y} {w} {h} {base}')
    path = os.path.join(TOP, 'disk', 'foxcroft', 'rooms', f'{r.number}.txt')
    if os.path.exists(path):
        t = open(path).read()
        t = re.sub(r'^front = .*\n', '', t, flags=re.M)
        t = t.replace('# fronts (written by tools/foxcroft/rooms.py)\n',
                      '# fronts (written by tools/foxcroft/rooms.py)\n' + ''.join(l + '\n' for l in lines))
        open(path, 'w').write(t)
    return lines


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(TOP, 'disk', 'foxcroft', 'pictures')
    os.makedirs(out, exist_ok=True)
    only = sys.argv[2:]
    for make in ROOMS:
        if only and make.__name__ not in only:
            continue
        r = make()
        print(make.__name__, r.bg.count, 'shapes', len(r.bg.text()) // 1024, 'KB', write_room(r, out))
    if not only or 'title' in only:
        title().save(os.path.join(out, 'title.svg'))
