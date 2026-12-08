#!/usr/bin/env python3
"""Ratbags' game art: the mouse and the rats in every pose, the cheese,
the tiles for both themes, the walls, the cat and the title screen, as
SVG for GS/OS's own Ink. The game reads them from its package's
Pictures folder and draws them at the window's size.

    tools/ratbags/sprites.py OUT-FOLDER

Each picture's viewBox is in the game's own units (a tile is 16 by 16),
so a sprite's shape and size match the game's cells exactly; only the
drawing is finer. The same characters as the design pack's pixel art
(docs/designs/ratbags-v2.html): the masked mouse burglar in a striped
jumper, the rats in dark stripes. Smooth and shaded now: dark outlines,
gradients, highlights. Characters face right; the game flips them."""
import math, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '../rexrocket'))
from closeups import letters, lin, rad, INK

W = 0.5                                        # the outline, in game units

def n(v):
    return f'{v:.2f}'.rstrip('0').rstrip('.')

def svg(name, w, h, defs, body):
    return name, (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" aria-label="{name}">\n'
                  f'<defs>{"".join(defs)}</defs>\n{body}\n</svg>\n')

def stroke(colour, sw):
    return f' stroke="{colour}" stroke-width="{n(sw)}" stroke-linejoin="round" stroke-linecap="round"' if colour else ''

def path(d, fill, line=INK, sw=W, extra=''):
    return f'<path d="{d}" fill="{fill}"{stroke(line, sw)} {extra}/>'

def rrect(x, y, w, h, r, fill, line=INK, sw=W, extra=''):
    return f'<rect x="{n(x)}" y="{n(y)}" width="{n(w)}" height="{n(h)}" rx="{n(r)}" fill="{fill}"{stroke(line, sw)} {extra}/>'

def circle(cx, cy, r, fill, line=INK, sw=W, extra=''):
    return f'<circle cx="{n(cx)}" cy="{n(cy)}" r="{n(r)}" fill="{fill}"{stroke(line, sw)} {extra}/>'

def ellipse(cx, cy, rx, ry, fill, line=INK, sw=W, extra=''):
    return f'<ellipse cx="{n(cx)}" cy="{n(cy)}" rx="{n(rx)}" ry="{n(ry)}" fill="{fill}"{stroke(line, sw)} {extra}/>'

def line(points, colour, width, extra=''):
    d = 'M' + ' L'.join(f'{n(x)} {n(y)}' for x, y in points)
    return f'<path d="{d}" fill="none"{stroke(colour, width)} {extra}/>'

def limb(points, colour, width):
    """A leg, an arm or a tail: a thick line with round ends, outlined."""
    return line(points, INK, width + 2 * W) + line(points, colour, width)

def curve(d, colour, width):
    """The same along a curved path."""
    return (f'<path d="{d}" fill="none"{stroke(INK, width + 2 * W)}/>'
            f'<path d="{d}" fill="none"{stroke(colour, width)}/>')

def group(body, x=0, y=0, turn=0):
    return f'<g transform="translate({n(x)} {n(y)}) rotate({n(turn)})">{body}</g>'

PICTURES = []

def picture(f):
    PICTURES.append(f)
    return f

# ---- The mouse and the rats ----

MOUSE = dict(kind='mouse', light='#fffbf2', fur='#efe4cc', shadow='#b5a27e', ear='#f4a0a8', nose='#f27a8a',
             tail='#f2a6ae', mask='#1c1a2a', dark='#2b2440', stripe='#f3f2ec', shoe='#1c1418', ear_r=2.3)
RAT = dict(kind='rat', light='#c4b6cc', fur='#8a7b90', shadow='#4a3f55', ear='#d98a98', nose='#e06a7c',
           tail='#c99aa4', mask=None, dark='#221c30', stripe='#5e5080', shoe='#16121c', ear_r=1.6)

def creature_defs(sp):
    return [
        rad('fur', [(0, sp['light']), (0.55, sp['fur']), (1, sp['shadow'])], 0.38, 0.32, 0.75),
        rad('inner', [(0, '#ffe4e8'), (1, sp['ear'])], 0.45, 0.4, 0.6),
        lin('shade', [(0, '#ffffff', 0.3), (0.4, '#ffffff', 0), (1, '#000000', 0.4)]),
        rad('glow', [(0, '#ffe0d0'), (0.35, '#ff4a3d'), (1, '#8a0a18')], 0.5, 0.5, 0.55),
        lin('shoe', [(0, '#5a4a52'), (1, sp['shoe'])]),
    ]

def jumper(sp, cx, cy, w, h, turn=0):
    """The striped jumper: dark, with light stripes, shaded and outlined."""
    x, y = -w / 2, -h / 2
    body = f'<clipPath id="jb"><rect x="{n(x)}" y="{n(y)}" width="{n(w)}" height="{n(h)}" rx="{n(min(w, h) * 0.42)}"/></clipPath>'
    body += rrect(x, y, w, h, min(w, h) * 0.42, sp['dark'], None)
    body += '<g clip-path="url(#jb)">'
    k = y + 0.85
    while k < y + h:
        body += f'<rect x="{n(x)}" y="{n(k)}" width="{n(w)}" height="0.8" fill="{sp["stripe"]}"/>'
        k += 1.7
    body += f'<rect x="{n(x)}" y="{n(y)}" width="{n(w)}" height="{n(h)}" fill="url(#shade)"/></g>'
    body += rrect(x, y, w, h, min(w, h) * 0.42, 'none')
    return group(body, cx, cy, turn)

def shoe(x, y, turn=0):
    return group(ellipse(0.25, 0, 0.95, 0.55, 'url(#shoe)', sw=0.4), x, y, turn)

def leg(sp, hip, foot, turn=0):
    return limb([hip, foot], sp['fur'], 1.0) + shoe(foot[0], foot[1], turn)

def arm(sp, shoulder, hand):
    return limb([shoulder, hand], sp['dark'], 1.0) + circle(hand[0], hand[1], 0.55, sp['fur'], sw=0.35)

def eye(sp, x, y, look=0.3, big=1.0):
    if sp['kind'] == 'rat':
        return (circle(x, y, 0.62 * big, 'url(#glow)', None)
                + circle(x - 0.15, y - 0.2, 0.15 * big, '#ffffff', None))
    return (ellipse(x, y, 0.8 * big, 0.66 * big, '#ffffff', None)
            + circle(x + look, y, 0.38 * big, '#1c1418', None)
            + circle(x + look - 0.1, y - 0.15, 0.12, '#ffffff', None))

def x_eye(x, y):
    return line([(x - 0.5, y - 0.5), (x + 0.5, y + 0.5)], INK, 0.4) + line([(x - 0.5, y + 0.5), (x + 0.5, y - 0.5)], INK, 0.4)

def head_side(sp, mouth=None, dead=False):
    """The head side on, facing right, centred on 0 0."""
    rat = sp['kind'] == 'rat'
    er = sp['ear_r']
    b = ''
    for ex, ey in ((-1.2, -2.8), (0.7, -3.1)) if rat else ((-1.9, -3.2), (0.4, -3.7)):
        b += circle(ex, ey, er, sp['fur']) + circle(ex + 0.15, ey + 0.1, er * 0.58, 'url(#inner)', None)
    snout_rx, snout_x = (2.5, 2.9) if rat else (1.6, 2.5)
    b += ellipse(snout_x, 0.85, snout_rx, 1.0 if rat else 1.15, 'url(#fur)')
    b += ellipse(0, 0, 3.0, 2.65, 'url(#fur)')
    b += ellipse(1.6, 0.75, 1.5, 0.95, sp['fur'], None)                  # hides the seam
    nose_x = snout_x + snout_rx - 0.2
    b += circle(nose_x, 0.55, 0.55 if rat else 0.62, sp['nose'], sw=0.35)
    b += circle(nose_x - 0.15, 0.4, 0.15, '#ffffff', None, extra='opacity="0.8"')
    if sp['mask']:                                                       # the bandit's mask, tied behind
        b += path('M-3.3 -0.9 L-4.7 -1.9 L-4.5 -0.6 Z M-3.3 -0.5 L-4.6 0.5 L-3.7 0.7 Z', sp['mask'], sw=0.3)
        b += path('M-2.95 -1.5 Q0.4 -2.5 3.3 -1.3 L3.1 0.2 Q0.4 -0.6 -2.95 0.25 Z', sp['mask'], None)
        b += line([(-1.6, -1.55), (1.6, -1.75)], '#5a5470', 0.3, 'opacity="0.8"')
    else:                                                                # a rat's scowl
        b += line([(0.6, -1.7), (2.3, -1.1)], INK, 0.45)
    b += x_eye(1.7, -0.65) if dead else eye(sp, 1.7, -0.65)
    if rat:                                                              # the buck teeth
        b += rrect(4.3, 1.55, 0.5, 0.7, 0.1, '#fff8e0', sw=0.25)
    if not sp['mask']:
        pass
    else:
        b += circle(0.2, 0.9, 0.55, '#f4a0a8', None, extra='opacity="0.45"')
    if mouth:                                                            # gnawing: open, teeth showing
        mx = nose_x - 1.0
        b += path(f'M{n(mx - 0.9)} 1.5 Q{n(mx)} 2.9 {n(mx + 1.0)} 1.6 Z', '#5a1a24', sw=0.35)
        b += rrect(mx - 0.1, 1.55, 0.5, 0.55, 0.1, '#fff8e0', None)
    b += ''.join(line([(nose_x - 0.8, 0.9 + d), (nose_x + 1.1, 0.6 + 2 * d)], '#ffffff', 0.18, 'opacity="0.6"')
                 for d in (-0.35, 0.15))
    return b

def head_front(sp, shock=False):
    """The head face on, centred on 0 0."""
    rat = sp['kind'] == 'rat'
    er = sp['ear_r']
    b = ''
    for s in (-1, 1):
        ex, ey = s * (2.3 if rat else 2.6), -2.4 if rat else -2.6
        b += circle(ex, ey, er, sp['fur']) + circle(ex, ey + 0.1, er * 0.58, 'url(#inner)', None)
    b += ellipse(0, 0, 3.0, 2.6, 'url(#fur)')
    if sp['mask']:
        b += path('M-3.2 -1.3 Q0 -2.3 3.2 -1.3 L3.0 0.3 Q0 -0.5 -3.0 0.3 Z', sp['mask'], None)
    else:
        b += line([(-2.2, -1.6), (-0.7, -1.1)], INK, 0.4) + line([(2.2, -1.6), (0.7, -1.1)], INK, 0.4)
    big = 1.25 if shock else 1.0
    b += eye(sp, -1.35, -0.55, 0, big) + eye(sp, 1.35, -0.55, 0, big)
    b += ellipse(0, 1.1, 1.5 if rat else 1.25, 0.95, sp['fur'], sw=0.35)
    b += circle(0, 0.75, 0.5, sp['nose'], sw=0.3)
    if shock:
        b += ellipse(0, 1.75, 0.45, 0.55, '#5a1a24', sw=0.3)
    elif rat:
        b += rrect(-0.45, 1.6, 0.9, 0.65, 0.1, '#fff8e0', sw=0.25)
    return b

def head_back(sp):
    """The back of the head, climbing away from us: ears and the mask's knot."""
    er = sp['ear_r']
    b = ''
    for s in (-1, 1):
        b += circle(s * 2.5, -2.4, er, sp['fur']) + circle(s * 2.5, -2.3, er * 0.45, 'url(#inner)', None, extra='opacity="0.6"')
    b += ellipse(0, 0, 2.9, 2.6, 'url(#fur)')
    if sp['mask']:
        b += path('M-2.9 -0.9 Q0 -0.3 2.9 -0.9 L2.8 0.2 Q0 0.8 -2.8 0.2 Z', sp['mask'], None)
        b += path('M0 -0.2 L-1.4 1.8 L-0.5 1.9 Z M0 -0.2 L1.3 1.9 L0.4 2.0 Z', sp['mask'], sw=0.3)
        b += circle(0, -0.2, 0.5, sp['mask'], sw=0.3)
    return b

def tail(sp, d):
    return curve(d, sp['tail'], 0.75 if sp['kind'] == 'mouse' else 0.6)

# Side on, facing right. Feet stand at y 15.4. `legs` and `arms` are
# (back, front): a hip and a foot, a shoulder and a hand. `bob` lifts
# the body (negative is up) but not the feet.
def side(sp, legs, arms, tail_d, lean=0, head=(8.9, 6.7), head_turn=0, bob=0, mouth=None):
    lift = lambda p: (p[0], p[1] + bob)
    (bh, bf), (fh, ff) = legs
    (bs, bp), (fs, fp) = arms
    b = tail(sp, tail_d)
    b += leg(sp, lift(bh), bf) + arm(sp, lift(bs), lift(bp))
    b += jumper(sp, 7.6, 11.6 + bob, 6.0, 4.6, lean)
    b += leg(sp, lift(fh), ff)
    b += group(head_side(sp, mouth), head[0], head[1] + bob, head_turn)
    b += arm(sp, lift(fs), lift(fp))
    return b

STAND_LEGS = (((6.8, 13.4), (6.4, 15.0)), ((8.6, 13.4), (9.2, 15.0)))
STAND_ARMS = (((6.4, 10.4), (5.6, 12.6)), ((9.3, 10.4), (10.6, 12.4)))
TAIL_REST = 'M4.9 13 C2.6 14.6 0.6 13.2 1.1 10.6'
RUN = [  # back foot, front foot, back hand, front hand, bob, the tail's tip
    ((4.0, 14.3), (11.2, 15.0), (11.0, 11.6), (6.6, 12.8), 0, (0.4, 11.8)),
    ((7.0, 15.0), (9.0, 13.9), (9.6, 12.6), (8.6, 12.6), -0.5, (0.4, 12.8)),
    ((11.0, 15.0), (4.4, 14.3), (6.8, 12.8), (11.4, 11.6), 0, (0.4, 11.6)),
    ((9.0, 13.9), (7.0, 15.0), (8.6, 12.6), (9.6, 12.6), -0.5, (0.4, 12.6)),
]

def pose(sp, name):
    if name == 'stand':
        return side(sp, STAND_LEGS, STAND_ARMS, TAIL_REST)
    if name.startswith('run'):
        bf, ff, bp, fp, bob, (tx, ty) = RUN[int(name[3]) - 1]
        return side(sp, (((6.8, 13.4), bf), ((8.6, 13.4), ff)), (((6.6, 10.4), bp), ((9.2, 10.4), fp)),
                    f'M4.8 {n(12.6 + bob)} C3.2 {n(12.2 + bob)} 2 {n(ty + 1.2)} {n(tx)} {n(ty)}',
                    lean=7, head=(9.6, 6.9), head_turn=4, bob=bob)
    if name.startswith('hang'):
        one = name == 'hang1'
        b = tail(sp, 'M6.4 13.4 C4.6 14.8 3.2 14.6 2.4 13.0' if one else 'M6.4 13.4 C5.2 15.2 3.6 15.6 2.8 14.6')
        b += arm(sp, (5.8, 10.0), (4.9, 3.9)) + arm(sp, (10.2, 10.0), (11.1, 3.9))
        b += leg(sp, (7.0, 13.4), (6.2, 15.3) if one else (6.6, 14.9)) + leg(sp, (9.0, 13.4), (9.7, 14.9) if one else (10.0, 15.3))
        b += jumper(sp, 8, 11.6, 5.6, 4.4, -2 if one else 2)
        b += group(head_front(sp), 8, 7.3)
        return b
    if name == 'fall':
        b = tail(sp, 'M6.4 13.2 C4.4 12.8 3.2 11.2 3.0 9.6')
        b += arm(sp, (5.8, 10.0), (3.0, 1.8)) + arm(sp, (10.2, 10.0), (13.0, 1.8))
        b += leg(sp, (7.0, 13.4), (4.6, 15.0), -25) + leg(sp, (9.0, 13.4), (11.4, 15.0), 25)
        b += jumper(sp, 8, 11.6, 5.6, 4.4)
        b += group(head_front(sp, True), 8, 6.9)
        return b
    if name.startswith('climb'):
        one = name == 'climb1'
        b = tail(sp, 'M8.2 13.6 C8.6 15 9.8 15.6 11.6 15.2')
        left, right = ((4.4, 1.2), (11.6, 4.6)) if one else ((4.4, 4.6), (11.6, 1.2))
        b += leg(sp, (7.0, 13.4), (5.4, 15.2) if one else (5.8, 13.8)) + leg(sp, (9.0, 13.4), (10.2, 13.8) if one else (10.6, 15.2))
        b += jumper(sp, 8, 11.2, 5.6, 4.6)
        b += group(head_back(sp), 8, 6.6)
        b += arm(sp, (5.8, 9.8), left) + arm(sp, (10.2, 9.8), right)
        return b
    if name.startswith('gnaw'):
        one = name == 'gnaw1'
        b = tail(sp, 'M3.8 12.4 C2 11.4 1.4 9.6 2.2 8.2')
        b += leg(sp, (5.2, 13.6), (4.4, 15.1)) + leg(sp, (8.0, 14.0), (8.6, 15.2))
        b += jumper(sp, 6.8, 12.6, 6.2, 3.8, 14)
        b += group(head_side(sp, mouth=True), 11.0, 11.0 if one else 11.6, 28 if one else 36)
        b += arm(sp, (9.2, 12.4), (12.4, 14.4) if one else (12.8, 14.8))
        if not one:                                         # bits of brick flying
            for x, y, r in ((14.6, 12.2, 0.45), (15.2, 13.8, 0.35), (13.6, 11.2, 0.3)):
                b += circle(x, y, r, '#d8b48a', sw=0.25)
        return b
    if name == 'dead':
        b = tail(sp, 'M3.6 14.2 C2.2 14.6 1.2 14.0 0.6 14.6')
        b += leg(sp, (6.0, 12.6), (5.2, 10.4), 160) + leg(sp, (8.4, 12.6), (9.0, 10.6), 200)
        b += jumper(sp, 7.4, 13.6, 7.6, 3.4)
        b += group(head_side(sp, dead=True), 12.2, 12.6, -90)
        for x, y in ((10.6, 7.6), (13.0, 6.8), (14.8, 8.4)):  # seeing stars
            b += path(f'M{n(x)} {n(y - 0.9)} L{n(x + 0.3)} {n(y - 0.3)} L{n(x + 0.9)} {n(y)} L{n(x + 0.3)} {n(y + 0.3)} '
                      f'L{n(x)} {n(y + 0.9)} L{n(x - 0.3)} {n(y + 0.3)} L{n(x - 0.9)} {n(y)} L{n(x - 0.3)} {n(y - 0.3)} Z',
                      '#ffe27a', sw=0.25)
        return b
    raise ValueError(name)

POSES = ['stand', 'run1', 'run2', 'run3', 'run4', 'climb1', 'climb2', 'hang1', 'hang2', 'fall', 'gnaw1', 'gnaw2', 'dead']

for _sp in (MOUSE, RAT):
    for _p in POSES:
        picture(lambda sp=_sp, p=_p: svg(f'{sp["kind"]}-{p}', 16, 16, creature_defs(sp), pose(sp, p)))

# ---- Cheese ----

def cheese_defs():
    return [lin('top', [(0, '#fff3c4'), (1, '#ffd45a')]),
            lin('front', [(0, '#ffcf3a'), (0.6, '#fdb827'), (1, '#d9861b')]),
            lin('rind', [(0, '#e9952a'), (1, '#a85f12')])]

def wedge(x=0, y=0, s=1.0):
    """A wedge of cheese, 13 wide and 8 high, its feet on y 15.6."""
    b = path('M1.4 15.6 L1.4 11.6 L11.4 8.0 L14.6 9.4 L14.6 13.8 L11.6 15.6 Z', 'url(#front)', sw=0.55)
    b += path('M1.4 11.6 L11.4 8.0 L14.6 9.4 L4.6 13.2 Z', 'url(#top)', sw=0.45)
    b += path('M11.6 15.6 L11.6 11.8 L14.6 9.4 L14.6 13.8 Z', 'url(#rind)', sw=0.45)
    b += path('M4.6 13.2 L4.6 15.6', 'none', '#c9781a', 0.35)
    for hx, hy, r in ((3.4, 14.1, 0.6), (7.0, 13.6, 0.9), (9.2, 14.9, 0.5), (8.3, 11.0, 0.5), (12.9, 12.6, 0.45)):
        b += ellipse(hx, hy, r, r * 0.8, '#c9861b', None) + ellipse(hx + 0.12, hy + 0.12, r * 0.6, r * 0.45, '#a8650f', None)
    b += line([(2.2, 11.6), (10.8, 8.5)], '#ffffff', 0.4, 'opacity="0.8"')
    return group(b, x, y) if s == 1 else f'<g transform="translate({n(x)} {n(y)}) scale({n(s)})">{b}</g>'

@picture
def cheese():
    return svg('cheese', 16, 16, cheese_defs(), wedge())

@picture
def carry():
    """A crumb of cheese in the paws, drawn over a rat that's running off with one."""
    return svg('carry', 16, 16, cheese_defs(), wedge(8.6, 3.0, 0.45))

# ---- Tiles, 16 by 16, for each theme ----

THEMES = [  # the game's palettes (ratbags.c), named
    dict(bg='#0e171f', stud='#14212c', brick='#b65f3d', hi='#df8a5e', lo='#8a4329', mortar='#3b1d16',
         beam='#566577', steel='#93a6b8', rail='#d8c49b', cable='#e48b4c', paper='#122030'),
    dict(bg='#141327', stud='#22213f', brick='#6f5a96', hi='#a28acb', lo='#4f3f70', mortar='#221b36',
         beam='#3f5a6e', steel='#7fb2c9', rail='#79d2c0', cable='#ff7aa8', paper='#1b1a36'),
]

def brick_defs(t):
    p = THEMES[t]
    return [lin('brick', [(0, p['hi']), (0.35, p['brick']), (1, p['lo'])]),
            lin('copper', [(0, '#ffd2a0'), (0.4, p['cable']), (1, '#7a3a14')]),
            lin('beam', [(0, p['steel']), (0.25, p['beam']), (1, '#1c2430')]),
            lin('rail', [(0, '#ffffff'), (0.3, p['rail']), (1, '#5a4c3a')], 0, 0, 1, 0),
            lin('green', [(0, '#d4ffb0'), (0.3, '#61bb46'), (1, '#24601a')], 0, 0, 1, 0),
            lin('hollow', [(0, '#020306'), (1, '#121822')])]

def bricks(t, joint=None):
    """Two courses of bricks in their mortar."""
    p = THEMES[t]
    b = f'<rect width="16" height="16" fill="{p["mortar"]}"/>'
    for y, spans in ((0, ((-1, 11), (11, 17))), (8, ((-1, 3), (3, 17)))):
        for x0, x1 in spans:
            b += rrect(x0 + 0.5, y + 0.5, x1 - x0 - 1, 7, 0.9, 'url(#brick)', None)
            b += line([(max(x0 + 1.2, 0.6), y + 1.1), (min(x1 - 1.4, 15.4), y + 1.1)], '#ffffff', 0.45, 'opacity="0.3"')
    if joint:                                   # a trapdoor: its joints look a touch wrong
        b += f'<rect x="10.5" y="0.5" width="1" height="7" fill="{joint}"/><rect x="2.5" y="8.5" width="1" height="7" fill="{joint}"/>'
    for x, y in ((4.2, 3.6), (7.8, 5.2), (13.6, 2.8), (6.4, 11.6), (11.8, 13.2), (1.4, 12.4)):
        b += circle(x, y, 0.35, p['lo'], None, extra='opacity="0.8"')
    return b

def copper(t):
    """The copper seam through wired brick, with its clips."""
    return (rrect(-0.5, 6.7, 17, 1.6, 0.6, 'url(#copper)', '#2a1006', 0.4)
            + ''.join(rrect(x, 6.3, 1.2, 2.4, 0.3, THEMES[t]['steel'], INK, 0.3) for x in (2, 9.4)))

def rope(y0=3):
    """A cable to shimmy along, 16 long, its top at y0."""
    b = rrect(-0.5, y0, 17, 2, 1, 'url(#copper)', '#2a1006', 0.4)
    b += ''.join(line([(x, y0 + 0.3), (x + 1.4, y0 + 1.7)], '#2a1006', 0.3, 'opacity="0.6"') for x in range(0, 16, 2))
    b += line([(0, y0 + 0.5), (16, y0 + 0.5)], '#ffffff', 0.3, 'opacity="0.4"')
    return b + rrect(0, y0 + 2.2, 16, 0.6, 0.3, '#000000', None, extra='opacity="0.3"')

def ladder(fill):
    b = ''.join(rrect(4.4, y, 7.2, 1.3, 0.5, fill, sw=0.4) for y in (1.2, 5.2, 9.2, 13.2))
    b += rrect(2.9, -0.5, 2, 17, 0.8, fill, sw=0.45) + rrect(11.1, -0.5, 2, 17, 0.8, fill, sw=0.45)
    return b

def vent(t, open_):
    p = THEMES[t]
    b = rrect(1, 2, 14, 14, 1.2, 'url(#beam)', '#0c1016', 0.6)
    b += rrect(3, 4, 10, 12, 0.6, 'url(#hollow)', None)
    if open_:                                   # the way out: a green arrow, up
        b += path('M8 5.2 L12 9.6 L9.6 9.6 L9.6 14.6 L6.4 14.6 L6.4 9.6 L4 9.6 Z', 'url(#green)', '#0c2a08', 0.5)
        b += line([(8, 6.2), (10.6, 9.0)], '#ffffff', 0.35, 'opacity="0.6"')
    else:
        b += ''.join(rrect(3.2, y, 9.6, 1.6, 0.4, 'url(#beam)', '#0c1016', 0.3) for y in (5, 8, 11, 14))
    return b

def tiles(t):
    p = THEMES[t]
    d = brick_defs(t)
    yield svg(f'brick-{t}', 16, 16, d, bricks(t))
    yield svg(f'trap-{t}', 16, 16, d, bricks(t, p['lo']))
    yield svg(f'wired-{t}', 16, 16, d, bricks(t) + copper(t))
    beam = rrect(0, 0, 16, 16, 0.6, 'url(#beam)', '#0c1016', 0.5)
    beam += f'<rect x="0.3" y="0.3" width="15.4" height="1.6" fill="{p["steel"]}"/>'
    beam += line([(0.6, 0.6), (15.4, 0.6)], '#ffffff', 0.4, 'opacity="0.6"')
    beam += ''.join(circle(x, y, 0.85, p['steel'], '#0c1016', 0.35) for x in (4, 12) for y in (5.6, 10.6))
    beam += f'<rect x="15.2" y="2" width="0.8" height="14" fill="#0c1016" opacity="0.6"/>'
    yield svg(f'beam-{t}', 16, 16, d, beam)
    yield svg(f'ladder-{t}', 16, 16, d, ladder('url(#rail)'))
    yield svg(f'cable-{t}', 16, 16, d, rope())
    yield svg(f'vent-{t}', 16, 16, d, vent(t, False))
    yield svg(f'open-{t}', 16, 16, d, vent(t, True))
    recess = rrect(1, 2, 14, 14, 2, p['beam'], '#0c1016', 0.5)
    recess += path('M3 16 L3 7 Q3 4 8 4 Q13 4 13 7 L13 16 Z', 'url(#hollow)', None)
    recess += line([(1.6, 3.4), (1.6, 15.6)], p['rail'], 0.6) + line([(14.4, 3.4), (14.4, 15.6)], p['rail'], 0.6)
    yield svg(f'recess-{t}', 16, 16, d, recess)

for _t in range(2):
    for _i in range(9):
        picture(lambda t=_t, i=_i: list(tiles(t))[i])

@picture
def secret_ladder():
    return svg('ladder-s', 16, 16, brick_defs(0), ladder('url(#green)'))

# ---- The walls behind each house, 448 by 256 ----

def wall(t):
    p = THEMES[t]
    d = [lin('room', [(0, p['paper']), (1, p['bg'])]),
         lin('stud', [(0, '#000000', 0.5), (0.3, p['stud']), (0.7, p['stud']), (1, '#ffffff', 0.08)], 0, 0, 1, 0),
         rad('lamp', [(0, '#ffffff', 0.07), (1, '#ffffff', 0)], 0.5, 0.0, 0.8),
         lin('dark', [(0, '#000000', 0), (1, '#000000', 0.45)])]
    b = '<rect width="448" height="256" fill="url(#room)"/>'
    for x in range(0, 448, 8):                                   # faint wallpaper stripes
        b += f'<rect x="{x}" y="0" width="1" height="256" fill="#ffffff" opacity="0.025"/>'
    for x in range(40, 448, 64):                                 # the studs
        b += f'<rect x="{x - 2}" y="0" width="6" height="256" fill="url(#stud)"/>'
    b += '<rect width="448" height="256" fill="url(#lamp)"/>'
    b += '<rect y="160" width="448" height="96" fill="url(#dark)"/>'
    return svg(f'wall-{t}', 448, 256, d, b)

for _t in range(2):
    picture(lambda t=_t: wall(t))

# ---- The cat, peering out of a recess: 37 by 27 ----

@picture
def cat():
    d = [rad('eye', [(0, '#fbffd0'), (0.45, '#cad775'), (1, '#5a6a14')], 0.5, 0.5, 0.6),
         lin('fur', [(0, '#1e1c2a'), (1, '#08080e')])]
    b = path('M2 27 L2 12 Q2 6 6 4 L7 0 L12 5 Q18.5 3.6 25 5 L30 0 L31 4 Q35 6 35 12 L35 27 Z', 'url(#fur)', '#000000', 0.6)
    b += path('M6.8 1.6 L10.4 5.2 L7.6 5.8 Z M30.2 1.6 L26.6 5.2 L29.4 5.8 Z', '#3a2030', None)
    for x in (6, 23):
        b += ellipse(x + 3.5, 14.6, 3.6, 1.9, 'url(#eye)', '#000000', 0.4)
        b += ellipse(x + 3.5, 14.6, 0.6, 1.7, '#090a08', None)
        b += circle(x + 2.4, 13.9, 0.45, '#ffffff', None, extra='opacity="0.8"')
    b += path('M16.8 19 L20.2 19 L18.5 20.6 Z', '#5a3048', None)
    b += ''.join(line([(15, 20.4 + k), (5, 19 + 2 * k)], '#c8c8d8', 0.3, 'opacity="0.5"') +
                 line([(22, 20.4 + k), (32, 19 + 2 * k)], '#c8c8d8', 0.3, 'opacity="0.5"') for k in (0, 1))
    return svg('cat', 37, 27, d, b)

# ---- The title screen, 448 by 272 ----

def rnd(seed):
    while True:
        seed = (seed * 1103515245 + 12345) & 0x7fffffff
        yield seed

# The title's mouse holes (their top left), standing on the two floors,
# clear of the ladder and the cheese. ratbags.c has the same list, for
# the rats' eyes.
HOLES = ((56, 184), (136, 184), (360, 184), (96, 234), (312, 234))
# And its wired brick (left, floor top, width), which sparks: ratbags.c
# has this list too. Ladders (x, top, bottom) and ropes (from one
# ladder's rail to the other's, and their top) are only in the picture.
WIRES = ((56, 206, 64), (248, 206, 48), (136, 256, 64), (344, 256, 48))
LADDERS = ((208, 160, 256), (392, 160, 256), (32, 160, 208))
ROPES = ((221, 395, 163), (221, 395, 229))

@picture
def title():
    d = brick_defs(0) + cheese_defs() + [
        lin('sky', [(0, '#05081a'), (0.6, '#141c40'), (1, '#2a2450')]),
        rad('moon', [(0, '#fffbe0'), (0.55, '#ffd76a'), (1, '#c9902a')], 0.4, 0.38, 0.65),
        rad('halo', [(0, '#ffd76a', 0.25), (1, '#ffd76a', 0)]),
        lin('roof', [(0, '#3a2228'), (1, '#140a0c')]),
        lin('inside', [(0, '#2a1a14'), (1, '#120a08')]),
        lin('gold', [(0, '#fffbe0'), (0.35, '#ffdb80'), (0.65, '#fdb827'), (1, '#c9781a')],
            extra='gradientUnits="userSpaceOnUse" y1="29" y2="71"'),
        lin('hole', [(0, '#000000'), (1, '#0e0a10')]),
        lin('ground', [(0, '#10141e'), (1, '#05070c')]),
    ]
    b = '<rect width="448" height="272" fill="url(#sky)"/>'
    r = rnd(7)
    for _ in range(90):                                          # stars
        x, y, k = next(r) % 448, next(r) % 140, next(r) % 10
        b += circle(x, y, 0.4 + k * 0.06, '#dfe4f4', None, extra=f'opacity="{n(0.35 + k * 0.06)}"')
    for x, y in ((60, 22), (170, 56), (300, 18), (380, 96)):     # a few bright ones
        b += path(f'M{x} {y - 3} L{x + 0.6} {y - 0.6} L{x + 3} {y} L{x + 0.6} {y + 0.6} L{x} {y + 3} '
                  f'L{x - 0.6} {y + 0.6} L{x - 3} {y} L{x - 0.6} {y - 0.6} Z', '#ffffff', None, extra='opacity="0.85"')
    b += circle(404, 44, 44, 'url(#halo)', None) + circle(404, 44, 22, 'url(#moon)', None)
    for x, y, rr in ((396, 38, 3.4), (410, 52, 2.6), (412, 36, 1.8), (398, 54, 1.4)):
        b += circle(x, y, rr, '#e0a83a', None, extra='opacity="0.55"')
    b += '<rect y="236" width="448" height="36" fill="url(#ground)"/>'
    # the house: a roof, and a cut-away to show the floors inside
    b += path('M224 92 L440 152 L8 152 Z', 'url(#roof)', '#05030a', 1)
    for k in range(6):
        y = 104 + k * 8
        half = (y - 92) * 216 / 60
        b += line([(224 - half, y), (224 + half, y)], '#000000', 0.8, 'opacity="0.35"')
    b += rrect(330, 104, 18, 30, 1, '#2a1a1e', '#05030a', 1) + rrect(327, 100, 24, 6, 1, '#3a2228', '#05030a', 1)
    b += rrect(24, 150, 400, 122, 0, 'url(#inside)', None)
    for x in range(56, 424, 64):
        b += f'<rect x="{x}" y="150" width="4" height="122" fill="#000000" opacity="0.25"/>'
    brick, wired = bricks(0), bricks(0) + copper(0)
    on_wire = lambda x, y: any(wx <= x < wx + ww and wy == y for wx, wy, ww in WIRES)
    for x in range(24, 424, 16):
        b += group(wired if on_wire(x, 256) else brick, x, 256)
        if not (200 <= x < 232 or x == 392):                     # gaps for the two tall ladders
            b += group(wired if on_wire(x, 206) else brick, x, 206)
    for x, y0, y1 in LADDERS:
        for y in range(y0, y1, 16):
            b += group(ladder('url(#rail)'), x, y)
    for x0, x1, y in ROPES:                                     # strung between ladder rails, clamped on
        b += rrect(x0, y, x1 - x0, 2, 1, 'url(#copper)', '#2a1006', 0.4)
        b += ''.join(line([(x, y + 0.3), (x + 1.4, y + 1.7)], '#2a1006', 0.3, 'opacity="0.6"') for x in range(x0 + 2, x1 - 2, 2))
        b += line([(x0 + 1, y + 0.5), (x1 - 1, y + 0.5)], '#ffffff', 0.3, 'opacity="0.4"')
        for x in (x0, x1):
            b += rrect(x - 1.8, y - 1.0, 3.6, 4.0, 0.8, 'url(#beam)', INK, 0.4)
            b += circle(x, y + 1, 0.6, THEMES[0]['steel'], INK, 0.3)
    for x, y in HOLES:                                            # mouse holes on the floors, rats inside
        b += path(f'M{x} {y + 22} L{x} {y + 10} Q{x} {y} {x + 14} {y} Q{x + 28} {y} {x + 28} {y + 10} L{x + 28} {y + 22} Z',
                  'url(#hole)', '#3a2216', 1)
    b += wedge(296, 174, 2)
    b += rrect(30, 150.6, 388, 2, 1, 'url(#copper)', '#2a1006', 0.4)
    # the name, and what to press
    text = letters('RATBAGS', 224, 29, 6, None, 0.6, True)
    b += f'<path d="{text}" fill="#05030a" transform="translate(3 3)"/><path d="{text}" fill="#7a3a08" transform="translate(1.5 1.5)"/>'
    b += f'<path d="{text}" fill="url(#gold)"/>'
    sub = letters('A CHEESE HEIST IN SIX HOUSES', 224, 83, 1, None, 0, True)
    b += f'<path d="{sub}" fill="#05030a" transform="translate(1 1)"/><path d="{sub}" fill="#c9d1e0"/>'
    go = letters('PRESS SPACE TO RAID', 224, 121, 2, None, 0, True)
    b += f'<path d="{go}" fill="#05030a" transform="translate(2 2)"/><path d="{go}" fill="#ffffff"/>'
    return svg('title', 448, 272, d, b)

if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    names = []
    for make in PICTURES:
        name, text = make()
        open(os.path.join(out, name + '.svg'), 'w').write(text)
        names.append(name)
    print(len(names), 'pictures:', ' '.join(names))
