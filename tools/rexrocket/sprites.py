#!/usr/bin/env python3
"""Rex Rocket's game art: every sprite, tile, backdrop and the logo, as SVG
for GS/OS's own Ink. The game reads them from its package's Pictures
folder and draws them at the window's size.

    tools/rexrocket/sprites.py OUT-FOLDER

Each picture's viewBox is in the game's own units (a tile is 16 by 16),
so a sprite's shape and size match the game's boxes exactly; only the
drawing is finer. The same designs as draft 1's pixel art, smooth and
shaded: dark outlines, gradients, highlights."""
import math, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from closeups import letters, lin, rad, INK

W = 0.75                                       # the outline, in game units

def svg(name, x, y, w, h, defs, body):
    return name, (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{x} {y} {w} {h}" aria-label="{name}">\n'
                  f'<defs>{"".join(defs)}</defs>\n{body}\n</svg>\n')

def path(d, fill, stroke=INK, sw=W, extra=''):
    s = f' stroke="{stroke}" stroke-width="{sw}" stroke-linejoin="round" stroke-linecap="round"' if stroke else ''
    return f'<path d="{d}" fill="{fill}"{s} {extra}/>'

def rrect(x, y, w, h, r, fill, stroke=INK, sw=W, extra=''):
    s = f' stroke="{stroke}" stroke-width="{sw}"' if stroke else ''
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}"{s} {extra}/>'

def circle(cx, cy, r, fill, stroke=INK, sw=W, extra=''):
    s = f' stroke="{stroke}" stroke-width="{sw}"' if stroke else ''
    return f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="{fill}"{s} {extra}/>'

def _gun_held():
    return (rrect(-0.6, -0.9, 4.6, 1.6, 0.35, 'url(#gun)', sw=0.5) + rrect(0, 0.2, 1.1, 1.4, 0.2, '#56607a', sw=0.4)
            + '<rect x="3.6" y="-0.6" width="0.6" height="1" fill="#ffa62b"/>')

def limb(points, colour, width, dark=INK):
    """A leg or an arm: a thick line with round ends, outlined."""
    d = 'M' + ' L'.join(f'{x} {y}' for x, y in points)
    return (f'<path d="{d}" stroke="{dark}" stroke-width="{width + 2 * W}" fill="none" stroke-linecap="round" stroke-linejoin="round"/>'
            f'<path d="{d}" stroke="{colour}" stroke-width="{width}" fill="none" stroke-linecap="round" stroke-linejoin="round"/>')

PICTURES = []

def picture(f):
    PICTURES.append(f)
    return f

# ---- Rex, 16 by 24, facing right ----

REX_DEFS = [
    lin('hair', [(0, '#fff7c2'), (0.45, '#ffd447'), (1, '#c9901a')]),
    rad('skin', [(0, '#ffe0bf'), (0.6, '#f3b27f'), (1, '#c9794f')], 0.4, 0.35, 0.7),
    lin('shades', [(0, '#1a1030'), (0.45, '#ff3fa0'), (0.55, '#ffb0d8'), (0.6, '#40e0ff'), (1, '#0a0716')]),
    lin('vest', [(0, '#ff5a5f'), (0.55, '#e0303a'), (1, '#8a1424')], 0, 0, 1, 1),
    lin('tee', [(0, '#ffffff'), (1, '#c8c8d8')]),
    lin('jeans', [(0, '#5a8ae8'), (1, '#284a94')]),
    lin('boot', [(0, '#8a5a30'), (1, '#4a2a12')]),
    lin('gun', [(0, '#d8e0ec'), (0.5, '#a9b4c8'), (1, '#56607a')]),
]

GUN_HELD = _gun_held()

def rex_top(dy=0, torso=5.8, held=None):
    """Head, flat-top, shades, the vest, and the arm with what it holds:
    drawn with the hand at 0 0 (draft 1's gun if nothing is given)."""
    t = f'<g transform="translate(0 {dy})">'
    t += path('M4.4 3.2 L4.4 6.8 Q4.6 8.4 6.4 8.6 L9.8 8.6 Q11.6 8.3 11.7 6.6 L11.7 3.2 Z', 'url(#skin)')
    t += circle(5.4, 5.6, 0.85, '#d98a5c', sw=0.5)
    t += path('M4 3.8 L3.9 1.0 Q4 0.3 4.7 0.3 L11.4 0.3 Q12.1 0.3 12.1 1.0 L12 3.8 Q8 3.2 4 3.8 Z', 'url(#hair)')
    t += ''.join(f'<path d="M{x} 0.9 L{x} 3.2" stroke="#c9901a" stroke-width="0.25" opacity="0.7"/>' for x in (5.6, 7.2, 8.8, 10.4))
    t += '<path d="M4.6 0.8 L11.6 0.8" stroke="#ffffff" stroke-width="0.4" opacity="0.6"/>'
    t += path('M7 4.2 L12.3 4.2 L12.1 5.6 Q11 6.5 9.9 5.8 L7.2 5.8 Z', 'url(#shades)', '#07050e', 0.6)
    t += '<path d="M8 4.6 L9.2 4.6" stroke="#ffffff" stroke-width="0.35" opacity="0.7"/>'
    t += '<path d="M9.6 7.5 Q10.4 7.6 11 7.2" stroke="#7a2a18" stroke-width="0.4" fill="none" stroke-linecap="round"/>'
    t += '<path d="M11.4 3.8 Q11.9 5.5 11.3 7.6" stroke="#46e0ff" stroke-width="0.4" fill="none" opacity="0.7"/>'
    t += rrect(6.6, 8.2, 2.8, 1.4, 0.3, '#c9794f', sw=0.5)
    y1 = 9 + torso
    t += path(f'M4.2 9.8 Q4.4 9 5.4 9 L10.6 9 Q11.6 9 11.8 9.8 L11.6 {y1} L4.4 {y1} Z', 'url(#vest)')
    t += f'<rect x="6.7" y="9.2" width="2.6" height="{torso - 0.4}" fill="url(#tee)"/>'
    t += f'<path d="M4.8 10.2 L5.6 {y1 - 1}" stroke="#ff9a9a" stroke-width="0.4" opacity="0.6"/>'
    t += f'<rect x="4.4" y="{y1 - 0.5}" width="7.2" height="0.9" fill="#3a2210"/>'
    t += limb([(10.6, 10.0), (11.4, 12.2)], '#f3b27f', 1.2)
    t += f'<g transform="translate(11.6 12.4)">{held if held is not None else GUN_HELD}</g>'
    t += circle(11.6, 12.4, 0.75, '#f3b27f', sw=0.45)
    return t + '</g>'

# Legs are posed, not plotted: a hip, a thigh and a shin of fixed lengths,
# and angles in degrees (0 straight down, more is forward, towards where
# Rex faces). So a knee always bends the right way and a leg never stretches.
THIGH, SHIN, ANKLE = 3.4, 3.3, 1.3       # the ankle: from the shin's end to the sole
GROUND = 23.5                            # the soles, at the bottom of Rex's box
HIP_X, HIP_TOP = 7.9, 15.2               # where the legs join, standing tall

def leg_points(hip, thigh, knee):
    """Hip, knee and ankle for a thigh angle and a knee bend."""
    hx, hy = hip
    t, sh = math.radians(thigh), math.radians(thigh - knee)
    kx, ky = hx + THIGH * math.sin(t), hy + THIGH * math.cos(t)
    return (hx, hy), (kx, ky), (kx + SHIN * math.sin(sh), ky + SHIN * math.cos(sh))

def boot(ankle, tilt):
    """A boot hung from the ankle; tilt in degrees, more lifts the toe."""
    x, y = ankle
    return (f'<g transform="translate({x:.2f} {y:.2f}) rotate({-tilt:.1f})">'
            + path('M-1.5 -0.4 L0.9 -0.4 Q2.3 -0.3 2.4 0.6 L2.4 1.3 L-1.5 1.3 Z', 'url(#boot)', sw=0.55)
            + '<path d="M-1.4 1.25 L2.35 1.25" stroke="#2a1608" stroke-width="0.45"/></g>')

def leg(hip, pose, jeans, crease):
    """One leg in its jeans: thigh wider than shin, outlined as one shape,
    a crease behind the knee, and the boot."""
    thigh, knee, tilt = pose
    h, k, a = leg_points(hip, thigh, knee)
    seg = lambda p, q, w, c: (f'<path d="M{p[0]:.2f} {p[1]:.2f} L{q[0]:.2f} {q[1]:.2f}" stroke="{c}" '
                              f'stroke-width="{w}" stroke-linecap="round" fill="none"/>')
    out = seg(h, k, 2.7 + 2 * W, INK) + seg(k, a, 2.2 + 2 * W, INK)
    out += seg(h, k, 2.7, jeans) + seg(k, a, 2.2, jeans)
    if knee > 15:                                   # the crease behind a bent knee
        t = math.radians(thigh - knee / 2)
        bx, by = k[0] - 0.9 * math.cos(t), k[1] + 0.9 * math.sin(t)
        out += (f'<path d="M{bx - 0.5 * math.sin(t):.2f} {by - 0.5 * math.cos(t):.2f} L{bx + 0.4 * math.sin(t):.2f} {by + 0.4 * math.cos(t):.2f}" '
                f'stroke="{crease}" stroke-width="0.4" stroke-linecap="round"/>')
    return out + boot(a, tilt)

def rex_body(back, front, torso=5.8, air=False, held=None):
    """Rex with his legs posed. On the ground the hip drops until the lower
    foot stands on the ground, so bent knees lower his body."""
    reach = max(leg_points((0, 0), *p[:2])[2][1] for p in (back, front)) + ANKLE
    hip_y = HIP_TOP if air else max(GROUND - reach, HIP_TOP)
    hip = (HIP_X, hip_y)
    return (leg(hip, back, '#2f5aa8', '#1a3470') + leg(hip, front, 'url(#jeans)', '#284a94')
            + rex_top(hip_y - 9.4 - torso, torso, held))

# One leg's run, in six steps: (thigh, knee bend, toe lift). The other leg
# runs the same steps half a cycle later.
RUN = [
    (32, 12, 18),       # heel strikes, out in front
    (14, 34, 0),        # takes the weight: the knee gives, the body dips
    (-12, 22, -8),      # under and behind, pushing
    (-30, 38, -40),     # toe off
    (-8, 105, -70),     # heel kicks up behind
    (28, 75, -15),      # swings through, knee high, reaching
]
REX_POSES = {
    'stand': ((-5, 4, 0), (6, 6, 0), False),
    **{f'run{i + 1}': (RUN[(i + 3) % 6], RUN[i], False) for i in range(6)},
    'jump': ((-18, 70, -35), (45, 80, -10), True),
}

REX_POSES['duck'] = ((-15, 150, -5), (75, 125, 0), False, 4.4)

def rex(pose, held):
    """Rex in a pose, holding something (drawn with his hand at 0 0)."""
    back, front, air, *torso = REX_POSES[pose]
    return rex_body(back, front, *(torso or [5.8]), air=air, held=held)

# ---- Robots, 16 by 16 ----

ROBOT_DEFS = [
    lin('metal', [(0, '#e0e6f0'), (0.45, '#b8c2d0'), (1, '#5c6676')], 0, 0, 0.6, 1),
    lin('dark', [(0, '#6c7686'), (1, '#2c3240')]),
    rad('eye', [(0, '#ffe0e4'), (0.35, '#ff2f45'), (1, '#8a0a18')], 0.5, 0.5, 0.6),
    rad('lamp', [(0, '#fff6c0'), (0.5, '#ffcc33'), (1, '#b87a10')]),
    rad('flame', [(0, '#fff6c0'), (0.5, '#ffa62b'), (1, '#ff5a1a', 0)]),
]

def walker(n):
    feet = [(4.8, 4.0), (9.0, 8.4)] if n == 1 else [(6.0, 5.4), (8.2, 7.4)]
    body = ''
    for lx, fx in feet:
        body += rrect(lx + 0.2, 11.4, 1.4, 2.8, 0.4, 'url(#dark)', sw=0.5)
        body += rrect(fx - 0.4, 13.8, 3.6, 1.8, 0.6, 'url(#metal)', sw=0.55)
    body += rrect(2.4, 9.0, 9.2, 2.8, 0.8, 'url(#dark)')
    body += rrect(2.2, 0.4, 9.6, 9.4, 3.6, 'url(#metal)')
    body += rrect(3.6, 3.0, 6.8, 3.0, 1.3, '#1a1622', sw=0.5)
    body += f'<ellipse cx="{7.6}" cy="4.5" rx="2.4" ry="1.0" fill="url(#eye)"/>'
    body += '<path d="M4.2 1.6 Q7 0.6 9.6 1.6" stroke="#ffffff" stroke-width="0.5" fill="none" opacity="0.7" stroke-linecap="round"/>'
    body += circle(1.9, 8.2, 1.3, 'url(#lamp)', sw=0.5) + circle(12.1, 8.2, 1.3, 'url(#lamp)', sw=0.5)
    return svg(f'walker-{n}', 0, 0, 16, 16, ROBOT_DEFS, body)

def drone(n):
    blur = n == 2
    body = ''
    for x in (4.6, 10.6):
        body += f'<path d="M{x} 1.4 L{x} 3.6" stroke="{INK}" stroke-width="0.7"/>'
    rotor = ('<path d="M0.6 0.9 L6.4 0.9 M8.6 0.9 L14.6 0.9" stroke="#2c3240" stroke-width="0.9" stroke-linecap="round"/>' if not blur else
             '<ellipse cx="3.6" cy="0.9" rx="3.2" ry="0.7" fill="#8a94a6" opacity="0.6"/><ellipse cx="11.6" cy="0.9" rx="3.2" ry="0.7" fill="#8a94a6" opacity="0.6"/>')
    body += rotor
    body += f'<ellipse cx="7.6" cy="{12.6 if blur else 12.2}" rx="1.4" ry="{2.0 if blur else 1.4}" fill="url(#flame)"/>'
    body += rrect(6.2, 9.6, 2.8, 2.0, 0.5, 'url(#dark)', sw=0.5)
    body += rrect(0.4, 3.4, 14.4, 6.6, 3.2, 'url(#metal)')
    body += rrect(2.4, 5.2, 10.4, 2.6, 1.2, '#1a1622', sw=0.5)
    body += '<ellipse cx="7.6" cy="6.5" rx="4" ry="0.9" fill="url(#eye)"/>'
    body += '<path d="M2.4 4.4 Q7.6 3.4 12.8 4.4" stroke="#ffffff" stroke-width="0.5" fill="none" opacity="0.7"/>'
    return svg(f'drone-{n}', 0, 0, 16, 16, ROBOT_DEFS, body)

for _n in (1, 2):
    picture(lambda n=_n: walker(n))
    picture(lambda n=_n: drone(n))

@picture
def turret():
    body = rrect(7.4, 6.6, 8.2, 1.8, 0.6, 'url(#dark)', sw=0.55)
    body += '<rect x="14.4" y="6.9" width="1.0" height="1.2" fill="#ff2f45"/>'
    body += path('M4.6 9.4 Q4.6 4.2 7.6 4.2 Q10.6 4.2 10.6 9.4 Z', 'url(#metal)')
    body += circle(7.6, 6.6, 1.1, 'url(#eye)', sw=0.45)
    body += rrect(3.2, 9.2, 9.0, 2.6, 0.8, 'url(#dark)')
    body += rrect(2.0, 11.4, 11.4, 4.2, 1.0, 'url(#metal)')
    body += circle(4.4, 13.5, 0.9, 'url(#lamp)', sw=0.4) + circle(11.0, 13.5, 0.9, 'url(#lamp)', sw=0.4)
    return svg('turret', 0, 0, 16, 16, ROBOT_DEFS, body)

# ---- Things to pick up, 16 by 16 ----

@picture
def soda():
    d = [lin('can', [(0, '#8a1020'), (0.35, '#ff4a5a'), (0.6, '#e0303a'), (1, '#6a0c18')], 0, 0, 1, 0),
         lin('rim', [(0, '#e0e6f0'), (1, '#8a94a6')], 0, 0, 1, 0)]
    b = rrect(4.4, 2.6, 7.2, 11.6, 1.2, 'url(#can)')
    b += rrect(4.6, 1.8, 6.8, 1.6, 0.7, 'url(#rim)', sw=0.5) + rrect(4.6, 13.4, 6.8, 1.4, 0.6, 'url(#rim)', sw=0.5)
    b += '<path d="M4.6 7.4 Q8 9.4 11.4 6.8 L11.4 8.6 Q8 11 4.6 9.2 Z" fill="#ffffff"/>'
    b += '<rect x="5.6" y="3.6" width="0.9" height="9" fill="#ffffff" opacity="0.45"/>'
    return svg('soda', 0, 0, 16, 16, d, b)

@picture
def pizza():
    d = [lin('crust', [(0, '#ffcc66'), (1, '#b8741a')]), rad('cheese', [(0, '#fff2a0'), (1, '#ffc23a')], 0.5, 0.3, 0.8)]
    b = path('M2 3.4 Q8 0.6 14 3.4 L8.2 15 Z', 'url(#cheese)')
    b += path('M1.8 3.6 Q8 0.4 14.2 3.6 L13.8 4.8 Q8 2.0 2.2 4.8 Z', 'url(#crust)', sw=0.55)
    for x, y in ((6, 6.6), (9.8, 7.2), (7.8, 10.4)):
        b += circle(x, y, 1.15, '#d8282e', sw=0.45) + circle(x - 0.35, y - 0.35, 0.35, '#ff8a8a', None)
    b += '<path d="M10.2 9.6 Q10.6 11.4 10 12.2" stroke="#fff2a0" stroke-width="0.9" fill="none" stroke-linecap="round"/>'
    return svg('pizza', 0, 0, 16, 16, d, b)

@picture
def floppy():
    d = [lin('blue', [(0, '#4a8aff'), (1, '#1d3a8a')], 0, 0, 1, 1), lin('metal', [(0, '#f0f4fa'), (1, '#8a94a6')], 0, 0, 1, 0),
         lin('rainbow', [(0, '#61bb46'), (0.2, '#61bb46'), (0.2, '#fdb827'), (0.4, '#fdb827'), (0.4, '#f5821f'), (0.6, '#f5821f'),
                         (0.6, '#e03a3e'), (0.8, '#e03a3e'), (0.8, '#963d97'), (1, '#963d97')])]
    b = path('M2 2 L12.6 2 L14 3.4 L14 14 L2 14 Z', 'url(#blue)')
    b += rrect(4.6, 2.0, 6.6, 3.8, 0.4, 'url(#metal)', sw=0.5) + '<rect x="9" y="2.6" width="1.4" height="2.6" fill="#2a2a34"/>'
    b += rrect(4.0, 8.0, 8.0, 5.0, 0.5, 'url(#rainbow)', sw=0.5)
    b += '<path d="M2.8 3 L2.8 13" stroke="#ffffff" stroke-width="0.4" opacity="0.5"/>'
    return svg('floppy', 0, 0, 16, 16, d, b)

def card(colour, light, dark, key):
    d = [lin('card', [(0, light), (0.5, colour), (1, dark)], 0, 0, 1, 1)]
    b = rrect(2.4, 3.6, 11.2, 8.8, 1.4, 'url(#card)')
    b += rrect(3.8, 5.2, 3.4, 2.6, 0.5, '#ffe08a', sw=0.45)
    b += ''.join(f'<path d="M8.6 {y} L12.2 {y}" stroke="#ffffff" stroke-width="0.6" opacity="0.8"/>' for y in (5.8, 7.4, 9.0))
    b += '<path d="M3.4 11.2 L12.6 4.4" stroke="#ffffff" stroke-width="0.8" opacity="0.25"/>'
    return svg(f'card-{key}', 0, 0, 16, 16, d, b)

picture(lambda: card('#ff4050', '#ff9aa4', '#9a1424', 'r'))
picture(lambda: card('#40a0ff', '#a8d8ff', '#1a4a9a', 'b'))
picture(lambda: card('#ffd030', '#fff2a8', '#a87a10', 'y'))

def blaster():
    d = ROBOT_DEFS + [lin('gun', [(0, '#e8eef6'), (0.5, '#a9b4c8'), (1, '#56607a')])]
    b = rrect(1.6, 5.2, 12.6, 4.0, 1.0, 'url(#gun)') + rrect(3.2, 8.6, 3.0, 4.4, 0.7, 'url(#dark)', sw=0.55)
    b += '<rect x="13.6" y="6.2" width="1.4" height="2" fill="#ffa62b"/>' + rrect(7.4, 6.0, 4.2, 1.4, 0.5, '#50e0ff', None)
    return svg('blaster', 0, 0, 16, 16, d, b)

# ---- Tiles, 16 by 16, for each theme ----

THEMES = [  # wall, light, dark, mortar, beam, beam light
    ('#6a4a7a', '#8c6aa0', '#47305a', '#2a1c38', '#e0a030', '#ffd070'),
    ('#4a5e3c', '#6a7f52', '#2f3d26', '#1c2618', '#7a8a90', '#aabbc0'),
    ('#5a6070', '#7c8496', '#3a3f4c', '#23262f', '#d0a020', '#f0d060'),
    ('#3c3458', '#5a5080', '#26203a', '#14101f', '#b0b8c8', '#e0e8f0'),
]

def wall_body(t):
    wall, hi, lo, mortar, _, _ = THEMES[t]
    d = [lin('brick', [(0, hi), (0.4, wall), (1, lo)])]
    if t == 2:                                 # factory: riveted panels
        b = f'<rect width="16" height="16" fill="{mortar}"/>' + rrect(0.5, 0.5, 15, 15, 1.2, 'url(#brick)', mortar, 0.6)
        b += ''.join(circle(x, y, 0.8, hi, lo, 0.4) for x, y in ((3, 3), (13, 3), (3, 13), (13, 13)))
        b += f'<path d="M1.4 1.2 L14.6 1.2" stroke="{hi}" stroke-width="0.6" opacity="0.8"/>'
    else:                                      # bricks
        b = f'<rect width="16" height="16" fill="{mortar}"/>'
        for row, y in enumerate((0, 8)):
            for x, w in ((-4, 15.4), (12, 8)) if row else ((0, 11.4), (12, 8)):
                b += rrect(x + 0.4, y + 0.4, w - 0.8, 6.8, 1.0, 'url(#brick)', None)
                b += f'<path d="M{x + 1} {y + 1} L{x + w - 1.4} {y + 1}" stroke="#ffffff" stroke-width="0.5" opacity="0.25"/>'
    return d, b

def tiles(t):
    out = []
    wall, hi, lo, mortar, beam, beam_hi = THEMES[t]
    d, b = wall_body(t)
    out.append(svg(f'wall-{t}', 0, 0, 16, 16, d, b))
    crack = '<path d="M7.4 0 L7 2.6 L6 4.4 L7.4 6.4 L8.6 8.4 L7.4 10.8 L6.2 13.2 L6.8 16 M8.6 8.4 L11.4 9.4 L12.8 9.2 M6 4.4 L3.6 5.6" stroke="#0c0810" stroke-width="0.9" fill="none" stroke-linejoin="round"/>'
    out.append(svg(f'cracked-{t}', 0, 0, 16, 16, d, b + crack + crack.replace('#0c0810', hi).replace('0.9', '0.3').replace('<path ', '<path transform="translate(0.5 0.4)" ')))
    gd = [lin('beam', [(0, beam_hi), (0.3, beam), (1, '#3a2810')])]
    gb = rrect(0.2, 0.4, 15.6, 15.2, 0.8, 'url(#beam)', '#201810', 0.6)
    gb += '<path d="M1 4 L5 12 L9 4 L13 12 L15 8" stroke="#201810" stroke-width="1.2" fill="none" opacity="0.7"/>'
    gb += ''.join(circle(x, y, 0.7, beam_hi, '#201810', 0.35) for x, y in ((2, 2.4), (14, 2.4), (2, 13.6), (14, 13.6)))
    out.append(svg(f'girder-{t}', 0, 0, 16, 16, gd, gb))
    ld = [lin('plank', [(0, beam_hi), (1, beam)])]
    lb = rrect(2.2, 3.4, 1.6, 4.2, 0.4, lo, None) + rrect(12.2, 3.4, 1.6, 4.2, 0.4, lo, None)
    lb += rrect(0.1, 0.2, 15.8, 4.2, 0.8, 'url(#plank)', '#100c14', 0.6)
    out.append(svg(f'ledge-{t}', 0, 0, 16, 16, ld, lb))
    return out

for _t in range(4):
    for _i in range(4):
        picture(lambda t=_t, i=_i: tiles(t)[i])

@picture
def crate():
    d = [lin('wood', [(0, '#e0a868'), (0.5, '#b07a3c'), (1, '#6a4420')], 0, 0, 1, 1)]
    b = rrect(0.4, 0.4, 15.2, 15.2, 1.0, 'url(#wood)', '#2a180a', 0.8)
    b += rrect(2.2, 2.2, 11.6, 11.6, 0.6, 'none', '#7a4e22', 0.8)
    b += '<path d="M2.6 2.6 L13.4 13.4 M13.4 2.6 L2.6 13.4" stroke="#7a4e22" stroke-width="1.4"/>'
    b += '<path d="M2.6 2.6 L13.4 13.4" stroke="#e8b878" stroke-width="0.4" transform="translate(0 -0.6)"/>'
    b += '<path d="M1.2 1.2 L14.8 1.2" stroke="#ffe0b0" stroke-width="0.5" opacity="0.8"/>'
    return svg('crate', 0, 0, 16, 16, d, b)

@picture
def steel():
    d = [lin('steel', [(0, '#c8d2e0'), (0.45, '#6c7888'), (1, '#3a424e')], 0, 0, 1, 1)]
    b = rrect(0.4, 0.4, 15.2, 15.2, 1.2, 'url(#steel)', '#1c2028', 0.8)
    b += rrect(3, 7, 10, 2, 0.6, '#4c5664', None) + '<path d="M3.4 7.2 L12.6 7.2" stroke="#b8c4d4" stroke-width="0.5"/>'
    b += ''.join(circle(x, y, 0.9, '#dce4ee', '#2a3038', 0.4) for x, y in ((3.2, 3.2), (12.8, 3.2), (3.2, 12.8), (12.8, 12.8)))
    b += '<path d="M1.4 1.4 L10 1.4" stroke="#ffffff" stroke-width="0.6" opacity="0.6"/>'
    return svg('steel', 0, 0, 16, 16, d, b)

@picture
def spikes():
    d = [lin('spike', [(0, '#ffffff'), (0.5, '#c8d0e0'), (1, '#6c7688')], 0, 0, 1, 0), lin('base', [(0, '#6a6f80'), (1, '#2a2e3a')])]
    b = ''.join(path(f'M{x} 13.4 L{x + 2} 3.6 L{x + 4} 13.4 Z', 'url(#spike)', '#2a2e3a', 0.5) for x in (0, 4, 8, 12))
    b += rrect(0, 12.8, 16, 3.2, 0.4, 'url(#base)', '#1a1c24', 0.5)
    return svg('spikes', 0, 0, 16, 16, d, b)

@picture
def belt():
    d = [lin('rubber', [(0, '#4c5060'), (0.3, '#22242c'), (1, '#111218')])]
    b = rrect(0, 0.4, 16, 15.2, 2.4, 'url(#rubber)', '#08080c', 0.6)
    b += ''.join(circle(x, 8, 1.4, '#3c404c', '#08080c', 0.4) for x in (3, 13))
    return svg('belt', 0, 0, 16, 16, d, b)

@picture
def belt_arrow():
    b = '<path d="M0.6 4.6 L3.2 8 L0.6 11.4" stroke="#ffcc33" stroke-width="1.6" fill="none" stroke-linecap="round" stroke-linejoin="round"/>'
    return svg('belt-arrow', 0, 0, 4, 16, [], b)

def acid(n):
    d = [lin('acid', [(0, '#a0ff6a'), (0.25, '#3cc020'), (1, '#0e4a0a')])]
    wave = 'M0 3 ' + ' '.join(f'Q{x + 2} {1.6 + (((x // 4) + n) % 2) * 2.2} {x + 4} 3' for x in range(0, 16, 4)) + ' L16 16 L0 16 Z'
    b = path(wave, 'url(#acid)', None)
    b += f'<path d="{wave.split(" L16")[0]}" stroke="#d8ffb0" stroke-width="0.6" fill="none"/>'
    b += circle(4 + n * 4, 9 - n, 0.9, '#d8ffb0', None, extra='opacity="0.7"')
    return svg(f'acid-{n}', 0, 0, 16, 16, d, b)

for _n in range(3):
    picture(lambda n=_n: acid(n))

def door(key, colour, light, dark):
    d = [lin('door', [(0, light), (0.5, colour), (1, dark)], 0, 0, 1, 0), lin('frame', [(0, '#a9b4c8'), (1, '#4c5664')], 0, 0, 1, 0)]
    b = f'<rect width="16" height="16" fill="#181420"/>' + f'<rect x="2" width="12" height="16" fill="url(#door)"/>'
    b += rrect(0, 0, 2.2, 16, 0.3, 'url(#frame)', None) + rrect(13.8, 0, 2.2, 16, 0.3, 'url(#frame)', None)
    return svg(f'door-{key}', 0, 0, 16, 16, d, b)

picture(lambda: door('r', '#ff4050', '#ff9aa4', '#9a1424'))
picture(lambda: door('b', '#40a0ff', '#a8d8ff', '#1a4a9a'))
picture(lambda: door('y', '#ffd030', '#fff2a8', '#a87a10'))

def exit_door(n):
    d = [lin('frame', [(0, '#c8d2e0'), (1, '#4c5664')], 0, 0, 1, 0),
         lin('screen', [(0, '#2a5a34' if n else '#1e4a2a'), (1, '#0e2414')])]
    b = rrect(-1, -16, 18, 32, 1.4, 'url(#frame)', INK, 0.8)
    b += rrect(1, -14, 14, 30, 0.8, '#0a0a12', None) + rrect(2, -13, 12, 28, 0.6, 'url(#screen)', None)
    b += path('M8 -9 L12.4 -4.4 L9.6 -4.4 L9.6 2 L6.4 2 L6.4 -4.4 L3.6 -4.4 Z', '#61ff7a', None, extra=f'opacity="{1 if n else 0.75}"')
    b += '<path d="M3 -12 L13 -12" stroke="#ffffff" stroke-width="0.5" opacity="0.3"/>'
    return svg(f'exit-{n}', -1, -16, 18, 32, d, b)

for _n in range(2):
    picture(lambda n=_n: exit_door(n))

# ---- Shots and flashes ----

def shot():
    d = [rad('glow', [(0, '#ffffff'), (0.4, '#ffe08a'), (1, '#ffa62b', 0)])]
    return svg('shot', -1, -2, 8, 6, d, '<ellipse cx="3" cy="1" rx="4" ry="2.6" fill="url(#glow)"/><ellipse cx="4" cy="1" rx="2" ry="0.9" fill="#ffffff"/>')

@picture
def bolt():
    d = [rad('glow', [(0, '#ffffff'), (0.35, '#ff9aa8'), (1, '#ff2f45', 0)])]
    return svg('bolt', -1, -1, 6, 6, d, '<circle cx="2" cy="2" r="3" fill="url(#glow)"/>')

@picture
def flash():
    d = [rad('glow', [(0, '#ffffff'), (0.4, '#ffe08a'), (1, '#ffa62b', 0)])]
    star = 'M3 0 L3.8 2.2 L6 3 L3.8 3.8 L3 6 L2.2 3.8 L0 3 L2.2 2.2 Z'
    return svg('flash', 0, 0, 6, 6, d, f'<circle cx="3" cy="3" r="3" fill="url(#glow)"/><path d="{star}" fill="#ffffff"/>')

# ---- The Mega-Mech, 44 by 44 (its box), facing right; drawn 8 wider each side for its arm ----

def mech(n):
    d = ROBOT_DEFS + [lin('hull', [(0, '#a8b2c6'), (0.4, '#5a6478'), (1, '#262c3a')]),
                      rad('dome', [(0, '#a8e0ff', 0.6), (1, '#3a6080', 0.9)], 0.35, 0.3, 0.8),
                      rad('face', [(0, '#e8ffb0'), (1, '#8ab040')])]
    s = n
    b = ''
    for x, up in ((6, s), (28, 1 - s)):          # legs
        b += rrect(x + 1, 30 + up, 8, 12 - up, 1.4, 'url(#dark)')
        b += rrect(x - 3, 39.6, 16, 4, 1.4, 'url(#hull)')
    b += rrect(34, 15, 14, 6.4, 1.6, 'url(#dark)') + rrect(44, 14.2, 3.4, 8, 0.8, INK, None)
    b += rrect(2, 12, 40, 22, 4, 'url(#hull)')
    b += '<path d="M6 13.6 L38 13.6" stroke="#ffffff" stroke-width="0.8" opacity="0.4"/>'
    b += rrect(14, 18, 16, 5, 2, INK, None) + rrect(23, 19, 6, 3, 1.4, 'url(#eye)', None)
    b += rrect(12, 2, 20, 12, 5, '#3a6080', INK, 0.9)
    b += rrect(18, 5, 8, 7, 2.2, 'url(#face)', '#2a3a10', 0.5)
    b += rrect(18, 3.8, 8, 2.4, 1.0, '#e8e8f0', None)
    b += circle(20, 7.6, 0.6, INK, None) + circle(24, 7.6, 0.6, INK, None)
    b += '<path d="M20.4 10.2 Q22 9.4 23.6 10.2" stroke="#6a1020" stroke-width="0.6" fill="none"/>'
    b += rrect(12, 2, 20, 12, 5, 'url(#dome)', None)
    b += '<path d="M15 4.6 Q17 3 20 3" stroke="#ffffff" stroke-width="1" fill="none" opacity="0.7" stroke-linecap="round"/>'
    return svg(f'mech-{n}', -8, 0, 60, 44, d, b)      # room for the arm on either side when flipped

for _n in range(2):
    picture(lambda n=_n: mech(n))

# ---- Backdrops, 512 by 176 (they repeat across), and the sky ----

SKIES = [('#0d0624', '#8a2f6a'), ('#070a07', '#1d2a1a'), ('#12131a', '#3a2a3a'), ('#03030b', '#2a1650')]

def rnd(seed):
    while True:
        seed = (seed * 1103515245 + 12345) & 0x7fffffff
        yield seed >> 8

def backdrop(t, near):
    r = rnd(12345 + t * 777 + near * 31)
    nxt = lambda n: next(r) % n
    d, b = [], ''
    x = 0
    if t in (0, 3):
        body = ('#1a1230', '#0e0a1e') if t == 3 else ('#1a1230', '#2a1d4a')
        body = body[0] if near else body[1]
        d.append(lin('bld', [(0, '#3a2c66' if not near else '#2a1e4a'), (1, body)]))
        lights = ['#ff7ad5', '#7ef9ff'] if near else ['#ffd36b']
        while x < 512:
            w = 20 + nxt(36)
            h = (30 + nxt(60) if near else 50 + nxt(80)) if t == 0 else (6 + nxt(20) if near else 20 + nxt(40))
            w = min(w, 512 - x)
            b += rrect(x, 176 - h, w, h + 2, 1.2, 'url(#bld)', '#0a0614', 0.6)
            for wy in range(176 - h + 5, 172, 6):
                for wx in range(x + 3, x + w - 3, 5):
                    if (wx * 7 + wy * 13 + near) % 11 < (2 if near else 3):
                        c = lights[(wx + wy) % len(lights)]
                        b += f'<rect x="{wx}" y="{wy}" width="2" height="3" rx="0.4" fill="{c}" opacity="0.9"/>'
            if not near and nxt(4) == 0:
                b += f'<path d="M{x + w / 2} {176 - h} L{x + w / 2} {176 - h - 8}" stroke="#2a1d4a" stroke-width="1"/>'
                b += circle(x + w / 2, 176 - h - 8, 0.9, '#ff2f45', None)
            x += w + nxt(10)
        if not near:
            for i in range(70):
                sx, sy = nxt(512), nxt(136)
                b = circle(sx, sy, 0.35 + nxt(3) * 0.15, '#e8e8ff', None, extra=f'opacity="{0.5 + nxt(5) / 10}"') + b
    elif t == 1:                                 # the sewer: brick vaults and pipes
        if near:
            d.append(lin('pipe', [(0, '#6a8a5a'), (0.3, '#3c5232'), (1, '#18240f')]))
            while x < 512:
                w = 40 + nxt(40); h = 40 + nxt(50); w = min(w, 512 - x)
                b += rrect(x, 176 - h, w, h + 4, 3, 'url(#pipe)', '#0e140c', 0.8)
                b += ''.join(rrect(x + i, 176 - h + 2, 2.4, h, 0.6, '#52704a', None, extra='opacity="0.6"') for i in range(4, w - 4, 16))
                x += w + 30 + nxt(60)
        else:
            d.append(lin('vault', [(0, '#1e2a1a'), (1, '#0a0e08')]))
            b += '<rect width="512" height="176" fill="url(#vault)"/>'
            for row in range(0, 176, 6):
                off = 6 if (row // 6) % 2 else 0
                for bx in range(-12 + off, 512, 12):
                    b += f'<rect x="{bx + 0.4}" y="{row + 0.4}" width="11.2" height="5.2" rx="1" fill="#141c12" opacity="0.8"/>'
    else:                                        # the factory: panels, pipes, hazard stripes
        d.append(lin('wallp', [(0, '#2a2e3c'), (1, '#16181f')]))
        while x < 512:
            w = 30 + nxt(40); h = (50 + nxt(70)) if near else (90 + nxt(60)); w = min(w, 512 - x)
            b += rrect(x, 176 - h, w, h + 2, 1, 'url(#wallp)', '#0c0e14', 0.6)
            if near:
                b += ''.join(f'<path d="M{x + i} {176 - h} l3 0 l-3 4 l-3 0 Z" fill="#6a4a28"/>' for i in range(3, w - 3, 8))
            else:
                b += ''.join(f'<path d="M{x} {176 - h + j} L{x + w} {176 - h + j}" stroke="#262a38" stroke-width="0.6"/>' for j in range(10, h, 10))
            x += w + nxt(10)
    return svg(f'{"near" if near else "far"}-{t}', 0, 0, 512, 176, d, b)

for _t in range(4):
    for _near in (0, 1):
        picture(lambda t=_t, near=_near: backdrop(t, near))

def sky(t):
    top, low = SKIES[t]
    return svg(f'sky-{t}', 0, 0, 320, 176, [lin('sky', [(0, top), (1, low)])], '<rect width="320" height="176" fill="url(#sky)"/>')

for _t in range(4):
    picture(lambda t=_t: sky(t))

@picture
def moon():
    d = [rad('moon', [(0, '#fffbe0'), (0.7, '#fff0c0'), (1, '#e8d8a0')], 0.4, 0.4, 0.6), rad('halo', [(0, '#fff0c0', 0.35), (1, '#fff0c0', 0)])]
    b = circle(20, 20, 20, 'url(#halo)', None) + circle(20, 20, 14, 'url(#moon)', None)
    b += circle(16, 23, 3.4, '#e8d8a0', None, extra='opacity="0.7"') + circle(23, 15, 2, '#e8d8a0', None, extra='opacity="0.6"')
    return svg('moon', 0, 0, 40, 40, d, b)

# ---- The logo ----

@picture
def logo():
    text = letters('REX ROCKET', 120, 2, 4, None, 0.6, True)
    d = [lin('gold', [(0, '#fff7c2'), (0.45, '#ffd447'), (0.55, '#ff9a30'), (1, '#e0303a')], extra='gradientUnits="userSpaceOnUse" y1="2" y2="30"')]
    b = (f'<path d="{text}" fill="{INK}" transform="translate(1.6 1.6)"/><path d="{text}" fill="{INK}" transform="translate(0.8 0.8)"/>'
         f'<path d="{text}" fill="url(#gold)"/>')
    return svg('logo', 0, 0, 240, 34, d, b)

if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    import weapons                             # Rex holding each, and what they fire
    import shop                                # Maddox Grim's record shop
    names = []
    for make in PICTURES + weapons.PICTURES + shop.PICTURES:
        name, text = make()
        open(os.path.join(out, name + '.svg'), 'w').write(text)
        names.append(name)
    print(len(names), 'pictures:', ' '.join(names))
