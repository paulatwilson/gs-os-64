#!/usr/bin/env python3
"""Bastard Cat's art: the house (three times of day), its furniture, the
cat in every pose, the human, the intruders, the messes and the title
screen, as SVG for GS/OS's own Ink. The game reads them from its
package's Pictures folder and draws them at the window's size.

    tools/bastardcat/sprites.py OUT-FOLDER

The house is isometric. A floor cell is a diamond 32 game units wide and
16 high. A picture standing on a footprint W cells along x by H along y
is (W + H) * 16 wide; its left edge is the footprint's left corner and
its bottom is the footprint's front corner (bastardcat.c, `place`).
Inside, iso(x, y, z) gives the point x cells along, y cells down and z
units up, from the footprint's back corner. Characters face right (down
the x axis, or up the y axis from behind); the game flips them.

The look follows Codex's mock-ups (work/bastard-cat-mockups.html): dusk
violets, a black cat with a lavender rim light, dark ink outlines."""
import math, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '../rexrocket'))
from closeups import letters, lin, rad

# The same numbers as bastardcat.c.
HW, HH = 16, 8                 # half a cell's diamond
GW, GH = 14, 10                # the house, in cells
OX, OY = 192, 58               # the back corner of the house, in the game's 448 by 272
WALL = 44                      # the back walls' height
LOW = 14                       # the cut-away walls inside
# Windows: (wall, from, to) with wall 'x' (the left back wall, x = 0,
# from and to along y) or 'y' (the right back wall, y = 0, along x).
WINDOWS = (('x', 1.0, 3.5), ('y', 9.0, 12.0), ('x', 7.6, 9.8))
WIN_LO, WIN_HI = 12, 34
PANE_MARGIN = 0.5              # the wall kept round a window in its pane picture

INK = '#171729'
RIM = '#9494c5'

def n(v):
    return f'{v:.2f}'.rstrip('0').rstrip('.')

def svg(name, w, h, defs, body):
    return name, (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {n(w)} {n(h)}" aria-label="{name}">\n'
                  f'<defs>{"".join(defs)}</defs>\n{body}\n</svg>\n')

def stroke(colour, sw):
    return f' stroke="{colour}" stroke-width="{n(sw)}" stroke-linejoin="round" stroke-linecap="round"' if colour else ''

def path(d, fill, line=INK, sw=0.8, extra=''):
    return f'<path d="{d}" fill="{fill}"{stroke(line, sw)} {extra}/>'

def poly(points, fill, line=INK, sw=0.8, extra=''):
    return path('M' + ' L'.join(f'{n(x)} {n(y)}' for x, y in points) + ' Z', fill, line, sw, extra)

def circle(cx, cy, r, fill, line=INK, sw=0.8, extra=''):
    return f'<circle cx="{n(cx)}" cy="{n(cy)}" r="{n(r)}" fill="{fill}"{stroke(line, sw)} {extra}/>'

def ellipse(cx, cy, rx, ry, fill, line=INK, sw=0.8, extra=''):
    return f'<ellipse cx="{n(cx)}" cy="{n(cy)}" rx="{n(rx)}" ry="{n(ry)}" fill="{fill}"{stroke(line, sw)} {extra}/>'

def rect(x, y, w, h, fill, line=None, sw=0.8, r=0, extra=''):
    return f'<rect x="{n(x)}" y="{n(y)}" width="{n(w)}" height="{n(h)}" rx="{n(r)}" fill="{fill}"{stroke(line, sw)} {extra}/>'

def line(points, colour, width, extra=''):
    d = 'M' + ' L'.join(f'{n(x)} {n(y)}' for x, y in points)
    return f'<path d="{d}" fill="none"{stroke(colour, width)} {extra}/>'

def curve(d, colour, width, extra=''):
    return f'<path d="{d}" fill="none"{stroke(colour, width)} {extra}/>'

def group(body, x=0, y=0, turn=0, scale=None):
    s = f' scale({n(scale[0])} {n(scale[1])})' if scale else ''
    return f'<g transform="translate({n(x)} {n(y)}) rotate({n(turn)}){s}">{body}</g>'

def text(t, x, y, size, fill, centre=False, shadow=None, gap=0):
    d = letters(t, x, y, size, None, gap, centre)
    out = f'<path d="{d}" fill="{shadow}" transform="translate({n(size * 0.6)} {n(size * 0.6)})"/>' if shadow else ''
    return out + f'<path d="{d}" fill="{fill}"/>'

PICTURES = []

def picture(f):
    PICTURES.append(f)
    return f

# ---- Isometric helpers ----

def iso(x, y, z=0):
    return ((x - y) * HW, (x + y) * HH - z)

def shade(hex_colour, k):
    """Lighter (k > 0) or darker (k < 0)."""
    r, g, b = (int(hex_colour[i:i + 2], 16) for i in (1, 3, 5))
    if k > 0:
        r, g, b = (int(c + (255 - c) * k) for c in (r, g, b))
    else:
        r, g, b = (int(c * (1 + k)) for c in (r, g, b))
    return f'#{r:02x}{g:02x}{b:02x}'

def box(x0, y0, w, h, z0, z1, top, side=None, front=None, line=INK, sw=0.8):
    """A solid box: its top and the two faces the viewer sees."""
    side = side or shade(top, -0.25)
    front = front or shade(top, -0.42)
    x1, y1 = x0 + w, y0 + h
    out = poly([iso(x0, y1, z0), iso(x1, y1, z0), iso(x1, y1, z1), iso(x0, y1, z1)], side, line, sw)
    out += poly([iso(x1, y0, z0), iso(x1, y1, z0), iso(x1, y1, z1), iso(x1, y0, z1)], front, line, sw)
    out += poly([iso(x0, y0, z1), iso(x1, y0, z1), iso(x1, y1, z1), iso(x0, y1, z1)], top, line, sw)
    return out

def diamond(x, y, z, w, h, fill, line=None, sw=0.6, extra=''):
    return poly([iso(x, y, z), iso(x + w, y, z), iso(x + w, y + h, z), iso(x, y + h, z)], fill, line, sw, extra)

def sprite(name, w, h, height, body, defs=()):
    """A picture on a footprint w by h cells, `height` units tall: the
    body is drawn with iso() from the footprint's back corner."""
    width = (w + h) * HW
    ox, oy = h * HW, height - (w + h) * HH
    return svg(name, width, height, list(defs), group(body, ox, oy))

def standing(name, height, body, defs=(), width=2 * HW):
    """A character: drawn with (0, 0) at the middle of the cell's floor, so
    y up is negative; the game puts that point at the middle of the
    picture's width, HH up from its bottom."""
    return svg(name, width, height, list(defs), group(body, width / 2, height - HH))

# =====================================================================
# The house: floors and back walls, at three times of day
# =====================================================================

ROOMS = {   # name: (x0, y0, x1, y1)
    'kitchen': (0, 0, 5, 5), 'living': (5, 0, 14, 5), 'study': (0, 5, 5, 10),
    'bath': (5, 5, 8, 10), 'bed': (8, 5, 14, 10)}

def room_at(x, y):
    for name, (x0, y0, x1, y1) in ROOMS.items():
        if x0 <= x < x1 and y0 <= y < y1:
            return name

TIMES = {
    'day':   dict(sky=('#7fb8e8', '#bfe0f4', '#f4f1d8'), sun='#fff4c2', beam='#ffe9a8', beam_op=0.22,
                  wall=1.0, bg='#141524', hills='#6c9a7a', moon=False),
    'eve':   dict(sky=('#5754ad', '#bd9ad7', '#ffabb8'), sun='#ffd2a0', beam='#ffb38a', beam_op=0.2,
                  wall=0.86, bg='#141524', hills='#444a77', moon=False),
    'night': dict(sky=('#06081c', '#141a3c', '#2a2450'), sun='#f8eafa', beam='#a9b8ff', beam_op=0.12,
                  wall=0.55, bg='#0b0b16', hills='#1e2340', moon=True),
}

FLOORS = {
    'kitchen': ('#8b88b8', '#76739f'), 'living': ('#6a5c8c', '#5f5282'), 'study': ('#3f6276', '#3a5a6d'),
    'bath': ('#a7c8d8', '#93b6c8'), 'bed': ('#6e4d72', '#674769')}
WALLS = {'kitchen': '#56649a', 'living': '#5a4f86', 'study': '#44607a'}

def dim(colour, k):
    return shade(colour, k - 1) if k < 1 else colour

def window_shape(wall, a, b, lo, hi):
    if wall == 'x':
        return [(OX - a * HW, OY + a * HH - lo), (OX - b * HW, OY + b * HH - lo),
                (OX - b * HW, OY + b * HH - hi), (OX - a * HW, OY + a * HH - hi)]
    return [(OX + a * HW, OY + a * HH - lo), (OX + b * HW, OY + b * HH - lo),
            (OX + b * HW, OY + b * HH - hi), (OX + a * HW, OY + a * HH - hi)]

def sky_in(shape, t, uid):
    xs = [p[0] for p in shape]
    ys = [p[1] for p in shape]
    x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
    clip = f'<clipPath id="w{uid}">{poly(shape, "#000", None)}</clipPath>'
    out = clip + f'<g clip-path="url(#w{uid})">'
    out += rect(x0, y0, x1 - x0, y1 - y0, 'url(#sky)')
    cx = (x0 + x1) / 2
    if t['moon']:
        out += circle(cx + 6, y0 + 9, 4, t['sun'], None)
        for k in range(6):
            out += circle(x0 + (k * 13) % (x1 - x0), y0 + 3 + (k * 7) % 12, 0.5, '#ffffff', None)
    else:
        out += circle(cx + 8, y0 + 10, 4.5, t['sun'], None, extra='opacity="0.9"')
    out += path(f'M{n(x0)} {n(y1)} L{n(x0)} {n(y1 - 12)} Q{n(cx - 6)} {n(y1 - 22)} {n(cx)} {n(y1 - 14)} '
                f'Q{n(cx + 8)} {n(y1 - 24)} {n(x1)} {n(y1 - 13)} L{n(x1)} {n(y1)} Z', t['hills'], None)
    out += path(f'M{n(x0)} {n(y1)} L{n(x0)} {n(y1 - 5)} L{n(x1)} {n(y1 - 7)} L{n(x1)} {n(y1)} Z',
                shade(t['hills'], -0.3), None)
    out += '</g>'
    return out

def window_frame(wall, a, b, t):
    """The frame, the bars and the sill over a window (drawn over the
    intruder too, so it's a picture of its own: pane-K-TIME)."""
    out = ''
    sh = window_shape(wall, a, b, WIN_LO, WIN_HI)
    out += poly(sh, 'none', '#e9e4ff', 1.6)
    mid = (a + b) / 2
    lo = window_shape(wall, mid, mid, WIN_LO, WIN_HI)
    out += line([lo[0], lo[2]], '#e9e4ff', 1.2)
    m1 = window_shape(wall, a, b, (WIN_LO + WIN_HI) / 2, (WIN_LO + WIN_HI) / 2)
    out += line([m1[0], m1[1]], '#e9e4ff', 1)
    # glints on the glass
    g1 = window_shape(wall, a + 0.3, a + 0.7, WIN_HI - 4, WIN_HI - 12)
    out += line([g1[3], g1[1]], '#ffffff', 0.8, 'opacity="0.45"')
    # the sill
    s = window_shape(wall, a - 0.15, b + 0.15, WIN_LO - 2, WIN_LO)
    out += poly(s, '#d9d2f2', INK, 0.6)
    return out

def back_walls(t):
    k = t['wall']
    out = ''
    segs = [('x', 0, 5, 'kitchen'), ('x', 5, 10, 'study'), ('y', 0, 5, 'kitchen'), ('y', 5, 14, 'living')]
    for wall, a, b, room in segs:
        c = WALLS[room]
        c = shade(c, -0.12) if wall == 'x' else c
        c = dim(c, k)
        sh = window_shape(wall, a, b, 0, WALL)
        out += poly(sh, c, None)
        # wallpaper: soft stripes
        for s in range(int(a * 4), int(b * 4)):
            if s % 3 == 0:
                q = window_shape(wall, s / 4, s / 4 + 0.08, 8, WALL - 3)
                out += poly(q, shade(c, 0.08), None, extra='opacity="0.6"')
        # skirting and the dado rail
        out += poly(window_shape(wall, a, b, 0, 3), shade(c, -0.35), None)
        out += poly(window_shape(wall, a, b, 7, 8), shade(c, 0.2), None)
        out += poly(window_shape(wall, a, b, WALL - 2, WALL), shade(c, 0.3), None)
    # the corner and the top edges
    out += line([(OX, OY), (OX, OY - WALL)], shade(dim('#5a4f86', k), -0.4), 1)
    out += line([iso_abs(0, GH, WALL), iso_abs(0, 0, WALL), iso_abs(GW, 0, WALL)], INK, 1.2)
    out += line([iso_abs(0, GH, 0), iso_abs(0, GH, WALL)], INK, 1.2)
    out += line([iso_abs(GW, 0, 0), iso_abs(GW, 0, WALL)], INK, 1.2)
    return out

def iso_abs(x, y, z=0):
    return (OX + (x - y) * HW, OY + (x + y) * HH - z)

def wall_decor(t):
    k = t['wall']
    out = ''
    # a clock on the kitchen's right wall, at x 2.5
    cx, cy = iso_abs(2.5, 0, 30)
    out += ellipse(cx, cy, 5, 5.6, dim('#efe7d0', k), INK, 0.8)
    out += line([(cx, cy), (cx, cy - 3.5)], INK, 0.7) + line([(cx, cy), (cx + 2.5, cy + 1)], INK, 0.7)
    # LIVE LAUGH LOVE in the living room, a sign at x 6
    p0, p1 = iso_abs(5.6, 0, 36), iso_abs(7.6, 0, 36)
    q1, q0 = iso_abs(7.6, 0, 26), iso_abs(5.6, 0, 26)
    out += poly([p0, p1, q1, q0], dim('#efe1c6', k), INK, 0.6)
    for i, word in enumerate(('LIVE', 'LAUGH', 'LOVE')):
        a = 5.75 + i * 0.6
        x, y = iso_abs(a, 0, 33)
        for j in range(len(word)):
            out += rect(x + j * 1.7, y + j * 0.85 + (i % 2) * 2, 1.2, 1.6, dim('#8a4a6a', k))
    # a framed picture of the human's other cat (a dog) in the study, at y 6
    a, b = 5.6, 7.0
    sh = window_shape('x', a, b, 16, 30)
    out += poly(sh, dim('#c9a46a', k), INK, 0.8)
    sh2 = window_shape('x', a + 0.15, b - 0.15, 18, 28)
    out += poly(sh2, dim('#8fb8a8', k), None)
    dx, dy = iso_abs(0, (a + b) / 2, 22)
    out += circle(dx, dy, 2.6, dim('#b07a4a', k), INK, 0.5) + ellipse(dx - 2.6, dy - 1, 1.2, 2, dim('#7a4a2a', k), None)
    # a towel rail? no: the bathroom has no back wall. A shelf with a mug over the kitchen counter
    s = window_shape('y', 0.4, 1.8, 30, 31.5)
    out += poly(s, dim('#c9b48a', k), INK, 0.5)
    mx, my = iso_abs(1.1, 0, 35)
    out += rect(mx - 2, my - 1, 4, 4, dim('#e88a8a', k), INK, 0.5, 0.6)
    return out

def floors():
    out = ''
    for y in range(GH):
        for x in range(GW):
            room = room_at(x, y)
            a, b = FLOORS[room]
            c = a if (x + y) % 2 == 0 or room in ('study', 'bed') else b
            out += poly([iso_abs(x, y), iso_abs(x + 1, y), iso_abs(x + 1, y + 1), iso_abs(x, y + 1)], c, None)
            if room == 'living':                                 # floorboards
                for k in (0.33, 0.66):
                    out += line([iso_abs(x + k, y), iso_abs(x + k, y + 1)], '#4f446e', 0.5)
            if room == 'bath':                                   # small tiles
                out += line([iso_abs(x + 0.5, y), iso_abs(x + 0.5, y + 1)], '#c9e2ee', 0.4)
                out += line([iso_abs(x, y + 0.5), iso_abs(x + 1, y + 0.5)], '#c9e2ee', 0.4)
    # rugs
    out += poly([iso_abs(9, 5.6), iso_abs(13.4, 5.6), iso_abs(13.4, 9.4), iso_abs(9, 9.4)], '#a85a74', None)
    out += poly([iso_abs(9.3, 5.9), iso_abs(13.1, 5.9), iso_abs(13.1, 9.1), iso_abs(9.3, 9.1)], 'none', '#e8b56d', 0.6)
    out += poly([iso_abs(6.5, 1.3), iso_abs(10.5, 1.3), iso_abs(10.5, 3.0), iso_abs(6.5, 3.0)], '#84759e', None)
    out += poly([iso_abs(6.8, 1.5), iso_abs(10.2, 1.5), iso_abs(10.2, 2.8), iso_abs(6.8, 2.8)], 'none', '#b0a3c7', 0.6)
    out += poly([iso_abs(0.6, 2.4), iso_abs(2.4, 2.4), iso_abs(2.4, 3.6), iso_abs(0.6, 3.6)], '#5d6a9a', None, extra='opacity="0.6"')
    # the floor's outer edge
    out += line([iso_abs(0, GH), iso_abs(GW, GH), iso_abs(GW, 0)], INK, 1.4)
    return out

def floor_edge_face():
    """The house is a cut-away block: its floor has a thickness."""
    a, b, c = iso_abs(0, GH), iso_abs(GW, GH), iso_abs(GW, 0)
    out = poly([a, b, (b[0], b[1] + 8), (a[0], a[1] + 8)], '#2a2440', INK, 1)
    out += poly([b, c, (c[0], c[1] + 8), (b[0], b[1] + 8)], '#211c36', INK, 1)
    return out

def sunbeams(t):
    """Light from the windows lying on the floor (the living room's is the
    nap spot: bastardcat.c's SUN)."""
    out = ''
    for wall, a, b in WINDOWS:
        if wall == 'y':
            pts = [iso_abs(a, 0.05), iso_abs(b, 0.05), iso_abs(b + 1.2, 2.6), iso_abs(a + 1.2, 2.6)]
        else:
            pts = [iso_abs(0.05, a), iso_abs(0.05, b), iso_abs(2.2, b + 0.8), iso_abs(2.2, a + 0.8)]
        out += poly(pts, t['beam'], None, extra=f'opacity="{t["beam_op"]}"')
    return out

def house(when):
    t = TIMES[when]
    d = [lin('sky', [(0, t['sky'][0]), (0.6, t['sky'][1]), (1, t['sky'][2])])]
    b = rect(0, 0, 448, 272, t['bg'])
    # stars behind everything at night; a soft glow otherwise
    if when == 'night':
        for i in range(60):
            b += circle((i * 97) % 448, (i * 53) % 270, 0.5, '#c9c9ff', None, extra='opacity="0.35"')
    b += floor_edge_face()
    b += floors()
    b += sunbeams(t)
    b += back_walls(t)
    for i, (wall, a, bb) in enumerate(WINDOWS):
        b += sky_in(window_shape(wall, a, bb, WIN_LO, WIN_HI), t, i)
    b += wall_decor(t)
    if when == 'night':
        b += rect(0, 0, 448, 272, '#0a0a30', extra='opacity="0.28"')
    return svg(f'house-{when}', 448, 272, d, b)

for _when in TIMES:
    picture(lambda w=_when: house(w))

def pane(k, when):
    """Window k's frame, in a picture the size of its box: bastardcat.c
    places it at the box's top left (pane_box)."""
    wall, a, b = WINDOWS[k]
    t = TIMES[when]
    sh = window_shape(wall, a - PANE_MARGIN, b + PANE_MARGIN, 0, WALL)
    xs, ys = [p[0] for p in sh], [p[1] for p in sh]
    x0, y0 = math.floor(min(xs)), math.floor(min(ys))
    w, h = math.ceil(max(xs)) - x0, math.ceil(max(ys)) - y0
    # The wall round the window, again, with a hole for the glass: so an
    # intruder drawn behind it shows only through the window.
    hole = window_shape(wall, a, b, WIN_LO, WIN_HI)
    d = ('M' + ' L'.join(f'{n(x)} {n(y)}' for x, y in sh) + ' Z M' +
         ' L'.join(f'{n(x)} {n(y)}' for x, y in reversed(hole)) + ' Z')
    clip = f'<clipPath id="m"><path d="{d}"/></clipPath>'
    body = clip + f'<g clip-path="url(#m)">{back_walls(t)}{wall_decor(t)}</g>'
    if when == 'night':
        body += f'<path d="{d}" fill="#0a0a30" opacity="0.28"/>'
    body = group(body + window_frame(wall, a, b, t), -x0, -y0)
    return svg(f'pane-{k}-{when}', w, h, [], body)

for _k in range(3):
    for _when in TIMES:
        picture(lambda k=_k, w=_when: pane(k, w))

# =====================================================================
# Furniture (names match bastardcat.c's FURNITURE)
# =====================================================================

@picture
def counter():
    b = box(0, 0, 4, 1, 0, 22, '#d9d2f2', '#7d86b8', '#6a73a4')
    for i in range(4):                                          # cupboard doors
        x = i + 0.5
        b += poly([iso(i + 0.1, 1, 3), iso(i + 0.9, 1, 3), iso(i + 0.9, 1, 18), iso(i + 0.1, 1, 18)], 'none', '#4f5788', 0.6)
        hx, hy = iso(x + 0.3, 1, 14)
        b += circle(hx, hy, 0.8, '#e8b56d', None)
    # the hob and a toaster
    for gx in (0.4, 0.9):
        cx, cy = iso(gx + 0.1, 0.5, 22)
        b += ellipse(cx, cy, 3.5, 1.8, '#3a3a52', None)
    b += box(3.2, 0.2, 0.6, 0.5, 22, 28, '#c9c9d9')
    return sprite('counter', 4, 1, 50, b)

@picture
def fridge():
    b = box(0.05, 0.05, 0.9, 0.9, 0, 52, '#e8e6f4', '#b9b6d2', '#a19ec0')
    b += line([iso(0.95, 0.06, 30), iso(0.95, 0.94, 30)], '#7d7aa0', 0.6)
    b += line([iso(0.95, 0.75, 34), iso(0.95, 0.75, 44)], '#5a577a', 1.2)
    b += rect(*iso(0.95, 0.3, 40), 3, 4, '#f98ba9', INK, 0.4)          # a magnet with a drawing
    return sprite('fridge', 1, 1, 72, b)

@picture
def tv():
    b = box(0, 0.15, 2, 0.75, 0, 10, '#6a5c8c')
    # the telly, facing the sofa
    b += poly([iso(0.2, 0.45, 10), iso(1.8, 0.45, 10), iso(1.8, 0.45, 34), iso(0.2, 0.45, 34)], '#1a1a2a', INK, 0.8)
    b += poly([iso(0.3, 0.5, 12), iso(1.7, 0.5, 12), iso(1.7, 0.5, 32), iso(0.3, 0.5, 32)], '#3a5a8a', None)
    b += poly([iso(0.3, 0.5, 12), iso(1.0, 0.5, 12), iso(0.7, 0.5, 32), iso(0.3, 0.5, 32)], '#ffffff', None, extra='opacity="0.12"')
    return sprite('tv', 2, 1, 50, b)

@picture
def tv_on():
    name, s = tv()
    s = s.replace('#3a5a8a', '#7ae0d0')
    return 'tv-on', s

@picture
def sofa():
    # three cells along x, its back to the viewer's front (y + 1): facing the telly
    b = box(0, 0.1, 3, 0.85, 0, 9, '#498a9b', '#3a7080', '#2c5a68')
    b += box(0, 0.65, 3, 0.35, 9, 20, '#426d83', '#355a6e', '#284a5a')           # the back
    b += box(-0.05, 0.05, 0.35, 0.95, 9, 15, '#79adb9')                          # arms
    b += box(2.7, 0.05, 0.35, 0.95, 9, 15, '#79adb9')
    b += box(0.4, 0.3, 0.9, 0.4, 9, 11, '#79adb9', line=None)                    # cushions
    b += box(1.5, 0.3, 0.9, 0.4, 9, 11, '#79adb9', line=None)
    return sprite('sofa', 3, 1, 44, b)

@picture
def sofa_shredded():
    name, s = sofa()
    extra = ''.join(line([iso(2.95, 0.3 + k * 0.12, 4), iso(3.0, 0.4 + k * 0.12, 13)], '#e8e0c8', 0.6) for k in range(4))
    return 'sofa-torn', s.replace('</g>\n</svg>', extra + '</g>\n</svg>')

@picture
def coffee():
    b = box(0.1, 0.1, 1.8, 0.8, 9, 12, '#adb0cb', '#5b6283', '#4c5272')
    for lx, ly in ((0.2, 0.8), (1.8, 0.8), (1.8, 0.2)):
        b += box(lx - 0.05, ly - 0.05, 0.1, 0.1, 0, 9, '#60617d')
    return sprite('coffee', 2, 1, 32, b)

@picture
def plinth():
    b = box(0.2, 0.2, 0.6, 0.6, 0, 14, '#c9b4d9')
    return sprite('plinth', 1, 1, 30, b)

def pot_plant(fallen=False):
    if fallen:
        b = ''
        for i in range(7):
            a = i * 0.9
            cx, cy = iso(0.5 + 0.3 * math.cos(a), 0.5 + 0.3 * math.sin(a), 0)
            b += ellipse(cx, cy, 3, 1.4, '#4a3428', None, extra='opacity="0.9"')
        cx, cy = iso(0.5, 0.55, 0)
        b += path(f'M{n(cx - 8)} {n(cy)} l5 -4 l6 1 l5 4 l-5 3 l-7 0 z', '#d17b97', INK, 0.6)
        b += path(f'M{n(cx - 3)} {n(cy - 2)} q-6 -8 -12 -6 q6 2 12 6 m2 0 q2 -9 9 -10 q-2 7 -9 10', '#6cbfaa', INK, 0.5)
        b += path(f'M{n(cx + 4)} {n(cy + 2)} l3 -3 l2 3 z', '#d17b97', INK, 0.5)
        return b
    cx, cy = iso(0.5, 0.5, 14)
    b = path(f'M{n(cx - 5)} {n(cy - 9)} h10 l-1.5 9 h-7 z', '#d17b97', INK, 0.7)
    b += rect(cx - 5.5, cy - 10, 11, 2, '#e89ab0', INK, 0.5)
    for k, (dx, h, c) in enumerate(((-6, 14, '#6cbfaa'), (5, 16, '#5aa894'), (0, 20, '#7fd0b8'), (-3, 12, '#4f9a86'), (3, 11, '#86d8c0'))):
        b += path(f'M{n(cx)} {n(cy - 10)} q{n(dx - 2)} {n(-h / 2)} {n(dx)} {n(-h)} q{n(-dx / 3 + 2)} {n(h / 2)} {n(-dx)} {n(h)} z', c, INK, 0.5)
    return b

@picture
def plant():
    return sprite('plant', 1, 1, 56, pot_plant())

@picture
def plant_mess():
    return sprite('mess-plant', 1, 1, 24, pot_plant(True))

@picture
def desk():
    # along y, against the left wall: footprint 1 by 2
    b = box(0.05, 0.05, 0.85, 1.9, 16, 18, '#c99a6a', '#8a6440', '#7a5634')
    for ly in (0.15, 1.85):
        b += box(0.75, ly - 0.05, 0.1, 0.1, 0, 16, '#7a5634')
    b += box(0.1, 1.2, 0.7, 0.7, 4, 16, '#a07a52')                             # drawers
    b += rect(*iso(0.3, 0.3, 26), 4, 5, '#e8b56d', INK, 0.4, 0.5)             # a lamp
    b += line([iso(0.35, 0.35, 18), iso(0.35, 0.35, 24)], INK, 0.8)
    return sprite('desk', 1, 2, 46, b)

@picture
def chair():
    b = box(0.25, 0.25, 0.5, 0.5, 0, 10, '#e8b56d')
    b += box(0.2, 0.25, 0.1, 0.5, 10, 22, '#c99a4a')
    return sprite('chair', 1, 1, 40, b)

def laptop_body(screen, call=False):
    # the screen faces +x (the human sits at x 1)
    b = diamond(0.25, 0.3, 18, 0.45, 0.4, '#b9b6d2', INK, 0.5)
    b += poly([iso(0.25, 0.3, 18), iso(0.25, 0.7, 18), iso(0.25, 0.7, 28), iso(0.25, 0.3, 28)], '#d9d6ea', INK, 0.5)
    b += poly([iso(0.26, 0.34, 19.5), iso(0.26, 0.66, 19.5), iso(0.26, 0.66, 26.5), iso(0.26, 0.34, 26.5)], screen, None)
    if call:                                                    # four faces on a call
        for i in range(4):
            yy, zz = 0.38 + (i % 2) * 0.15, 21 + (i // 2) * 3
            fx, fy = iso(0.26, yy + 0.06, zz + 1.2)
            b += circle(fx, fy, 0.9, ('#f4c9a0', '#c98a5a', '#e8d0b0', '#8a5a3a')[i], None)
    return b

@picture
def laptop():
    return sprite('laptop', 1, 1, 40, laptop_body('#7ae0d0'))

@picture
def laptop_call():
    return sprite('laptop-call', 1, 1, 40, laptop_body('#3a4a7a', True))

@picture
def shelf():
    b = box(0, 0.1, 2, 0.8, 0, 14, '#a07a52', '#7a5634', '#6a4a2a')
    for i in range(5):                                          # books
        x = 1.2 + i * 0.15
        b += box(x, 0.3, 0.12, 0.4, 14, 14 + 5 + (i * 3) % 4, ('#d77a60', '#8cb978', '#e9b764', '#af82a8', '#6a9ad8')[i], line=INK, sw=0.4)
    return sprite('shelf', 2, 1, 40, b)

@picture
def vase():
    cx, cy = iso(0.5, 0.5, 14)
    b = path(f'M{n(cx - 2)} {n(cy)} q-4 -5 -1 -9 q1 -2 0 -4 h6 q-1 2 0 4 q3 4 -1 9 z', '#7ac0e8', INK, 0.6)
    b += path(f'M{n(cx - 1)} {n(cy - 3)} q-1 -3 0 -5', 'none', '#ffffff', 0.6, 'opacity="0.6"')
    b += path(f'M{n(cx)} {n(cy - 13)} q-2 -5 -5 -6 m5 6 q1 -6 4 -7', 'none', '#6cbfaa', 0.8)
    b += circle(cx - 5, cy - 19, 1.6, '#f98ba9', INK, 0.4) + circle(cx + 4, cy - 20, 1.6, '#e9b764', INK, 0.4)
    return sprite('vase', 1, 1, 50, b)

@picture
def toilet():
    b = box(0.25, 0.1, 0.5, 0.35, 0, 18, '#f4f6ff', '#c9d2e2', '#b0bccf')        # cistern
    b += box(0.3, 0.4, 0.45, 0.45, 0, 7, '#f4f6ff', '#c9d2e2', '#b0bccf')
    cx, cy = iso(0.52, 0.62, 7)
    b += ellipse(cx, cy, 5, 2.6, '#e4ecf8', INK, 0.6)
    return sprite('toilet', 1, 1, 40, b)

@picture
def roll():
    cx, cy = iso(0.5, 0.5, 0)
    b = ellipse(cx, cy - 4, 4, 4.5, '#fbfbff', INK, 0.7) + ellipse(cx + 1.5, cy - 4, 1.4, 2, '#d0c8b8', INK, 0.4)
    return sprite('roll', 1, 1, 24, b)

@picture
def paper():
    """The unrolled roll: a long white trail across the bathroom floor (3 cells along y)."""
    pts = []
    for i in range(25):
        t = i / 24
        pts.append(iso(0.5 + 0.35 * math.sin(t * 9), 0.3 + t * 2.5, 0.5))
    b = line(pts, INK, 4.2) + line(pts, '#fbfbff', 3)
    return sprite('mess-paper', 1, 3, 40, b)

@picture
def bath():
    b = box(0, 0.05, 3, 0.9, 0, 16, '#f4f6ff', '#c9d2e2', '#b0bccf')
    b += diamond(0.2, 0.2, 16, 2.6, 0.6, '#7ac0e8', INK, 0.5)
    b += line([iso(0.3, 0.3, 16.2), iso(1.2, 0.3, 16.2)], '#ffffff', 0.7, 'opacity="0.6"')
    # a rubber duck
    dx, dy = iso(2.3, 0.5, 18)
    b += ellipse(dx, dy, 2.4, 1.6, '#ffd84a', INK, 0.4) + circle(dx + 1.4, dy - 1.8, 1.2, '#ffd84a', INK, 0.4)
    return sprite('bath', 3, 1, 40, b)

def bed_body(sleeper):
    b = box(0, 0.1, 2, 2.9, 0, 9, '#efe7d0', '#c9b48a', '#b09a70')               # frame
    b += box(0.05, 0.15, 1.9, 2.8, 9, 12, '#f4f1ff', '#d9d2f2', '#c9c0e2')       # mattress
    b += box(0, 0, 2, 0.15, 0, 26, '#8a6a9a', '#6a4a7a', '#5a3a6a')              # headboard
    b += box(0.15, 0.25, 0.75, 0.45, 12, 15, '#ffffff', line=INK, sw=0.5)        # pillows
    b += box(1.1, 0.25, 0.75, 0.45, 12, 15, '#ffffff', line=INK, sw=0.5)
    if sleeper:
        hx, hy = iso(0.55, 0.5, 17)
        b += circle(hx, hy, 4.2, '#f2c4a0', INK, 0.6)                           # the human's head
        b += path(f'M{n(hx - 4.5)} {n(hy - 1)} q0 -6 5 -5 q5 0 4 5 q-2 -3 -5 -2 q-3 0 -4 2 z', '#5a3a2a', INK, 0.5)
        b += line([(hx - 1.6, hy + 0.5), (hx - 0.4, hy + 0.5)], INK, 0.5) + line([(hx + 1, hy + 0.5), (hx + 2.2, hy + 0.5)], INK, 0.5)
        b += box(0.05, 0.75, 1.9, 2.2, 12, 17, '#a85a74', '#8a4a60', '#7a3a50', sw=0.6)   # duvet with a lump
    else:
        b += box(0.05, 1.0, 1.9, 1.95, 12, 14, '#a85a74', '#8a4a60', '#7a3a50', sw=0.6)
    return b

@picture
def bed():
    return sprite('bed', 2, 3, 70, bed_body(False))

@picture
def bed_sleep():
    return sprite('bed-sleep', 2, 3, 70, bed_body(True))

@picture
def bedside():
    b = box(0.15, 0.15, 0.7, 0.7, 0, 12, '#c99a6a', '#8a6440', '#7a5634')
    cx, cy = iso(0.3, 0.3, 12)
    b += rect(cx - 2, cy - 6, 4, 6, '#f4e1a0', INK, 0.4, 1)                     # a lamp
    return sprite('bedside', 1, 1, 34, b)

@picture
def bowl():
    cx, cy = iso(0.5, 0.5, 0)
    b = ellipse(cx, cy - 1.5, 6, 3, '#f98ba9', INK, 0.7)
    b += ellipse(cx, cy - 2.6, 4.6, 1.9, '#8a5a3a', None)
    for i in range(5):
        b += circle(cx - 3 + i * 1.5, cy - 3 - (i % 2) * 0.6, 0.8, '#c98a5a', None)
    b += text('CAT', cx - 4.6, cy - 0.7, 0.5, '#ffffff')
    return sprite('bowl', 1, 1, 20, b)

# Inside walls: a cut-away, low; along y (on an x edge) or along x (a y edge).
def wall_piece(along, door=False, closed=False):
    c = '#5a4f86'
    if along == 'y':
        pts = lambda z0, z1: [iso(0, 0, z0), iso(0, 1, z0), iso(0, 1, z1), iso(0, 0, z1)]
        top = [iso(-0.08, 0, LOW), iso(0.08, 0, LOW), iso(0.08, 1, LOW), iso(-0.08, 1, LOW)]
        w, h = 0, 1
    else:
        pts = lambda z0, z1: [iso(0, 0, z0), iso(1, 0, z0), iso(1, 0, z1), iso(0, 0, z1)]
        top = [iso(0, -0.08, LOW), iso(1, -0.08, LOW), iso(1, 0.08, LOW), iso(0, 0.08, LOW)]
        w, h = 1, 0
    if door:
        if not closed:
            return None
        b = poly(pts(0, LOW + 10), '#b07a4a', INK, 0.8)
        b += poly(pts(3, LOW + 7), 'none', '#8a5a34', 0.6)
        kx, ky = iso(0.75 if along == 'x' else 0, 0.75 if along == 'y' else 0, 10)
        b += circle(kx, ky, 0.9, '#e8b56d', None)
        return w, h, b
    b = poly(pts(0, LOW), shade(c, -0.15) if along == 'y' else c, INK, 0.7)
    b += poly(top, '#d9d2f2', INK, 0.6)
    return w, h, b

@picture
def wall_x():
    w, h, b = wall_piece('y')
    return svg('wall-y', 32, 40, [], group(b, 16, 40 - 8))

@picture
def wall_y():
    w, h, b = wall_piece('x')
    return svg('wall-x', 32, 40, [], group(b, 16, 40 - 8))

@picture
def door_y():
    w, h, b = wall_piece('y', True, True)
    return svg('door-y', 32, 40, [], group(b, 16, 40 - 8))

@picture
def door_x():
    w, h, b = wall_piece('x', True, True)
    return svg('door-x', 32, 40, [], group(b, 16, 40 - 8))

# =====================================================================
# Small things: glasses, mess, marks
# =====================================================================

def glass_body(cx, cy, tilt=0):
    b = path(f'M{n(cx - 3)} {n(cy - 9)} l0.8 8.4 q2.2 1.3 4.4 0 l0.8 -8.4 z', '#a1d9e4', '#d8f8ff', 0.7, 'fill-opacity="0.6"')
    b += ellipse(cx, cy - 9, 3, 0.8, '#b5cddd', '#e7fbff', 0.5)
    b += rect(cx - 2.2, cy - 5, 4.4, 4, '#a5ecec', None, extra='opacity="0.7"')
    b += line([(cx - 1.6, cy - 7.5), (cx - 1.2, cy - 3)], '#ffffff', 0.6)
    return group(b, 0, 0, tilt) if tilt else b

@picture
def glass():
    """A glass, standing on the floor of its cell: the game lifts it to its table."""
    return standing('glass', 16, glass_body(0, 0))

@picture
def glass_fall():
    return standing('glass-fall', 16, group(glass_body(0, -5), 0, 0, 60))

@picture
def shards():
    b = ''
    for i, (dx, dy, r) in enumerate(((-6, -1, 20), (4, 1, -30), (0, 2, 70), (7, -2, 10), (-3, 3, -50))):
        b += group(path('M0 -2 L1.5 1 L-1.5 1 Z', '#c9f4ff', '#ffffff', 0.4, 'fill-opacity="0.8"'), dx, dy, r)
    b += ellipse(0, 1, 9, 3, '#a5ecec', None, extra='opacity="0.35"')
    return standing('mess-glass', 16, b)

@picture
def burst():
    b = ''
    for i in range(10):
        a = i * math.pi / 5
        r0, r1 = 3, 10 if i % 2 else 7
        b += line([(r0 * math.cos(a), -6 + r0 * math.sin(a) * 0.7), (r1 * math.cos(a), -6 + r1 * math.sin(a) * 0.7)], '#fff4c2', 1.2)
    b += circle(0, -6, 2.5, '#ffffff', None)
    return standing('burst', 24, b)

@picture
def seen():
    """A floor cell the human can see: drawn under everything."""
    b = poly([(0, -HH), (HW, 0), (0, HH), (-HW, 0)], '#ffe9a8', None, extra='opacity="0.22"')
    return svg('seen', 32, 16, [], group(b, 16, 8))

@picture
def mark_alert():
    b = path('M-3 -22 h6 l-1.4 12 h-3.2 z', '#ff5a5a', INK, 0.8) + circle(0, -6, 2, '#ff5a5a', INK, 0.8)
    return standing('alert', 30, b)

@picture
def mark_query():
    b = path('M-4 -19 q0 -5 4 -5 q4 0 4 4 q0 3 -3 4 v3 h-2 v-4 q3 -1 3 -3 q0 -2 -2 -2 q-2 0 -2 3 z', '#ffd84a', INK, 0.6)
    b += circle(0, -8, 1.4, '#ffd84a', INK, 0.6)
    return standing('query', 30, b)

@picture
def halo():
    b = ellipse(0, -2, 7, 2, 'none', '#fff4a0', 1.4) + ellipse(0, -2, 7, 2, 'none', '#ffffff', 0.5, 'opacity="0.7"')
    for x, y in ((-10, -6), (9, -9), (11, 2)):
        b += path(f'M{x} {y - 2.5} L{x + 0.6} {y - 0.6} L{x + 2.5} {y} L{x + 0.6} {y + 0.6} L{x} {y + 2.5} L{x - 0.6} {y + 0.6} L{x - 2.5} {y} L{x - 0.6} {y - 0.6} Z', '#ffffff', None)
    return standing('halo', 16, b)

@picture
def zzz():
    b = text('Z', -4, -14, 1.2, '#c9c9ff') + text('Z', 2, -22, 1.6, '#e9e4ff')
    return standing('zzz', 30, b)

@picture
def heart():
    b = path('M0 -4 C-6 -10 -10 -3 0 3 C10 -3 6 -10 0 -4 Z', '#f98ba9', INK, 0.6)
    return standing('heart', 16, group(b, 0, -6))

@picture
def note_mark():
    b = path('M0 -14 v10 a2 1.6 0 1 1 -1.4 -1.4 M0 -14 l5 2 v3 l-5 -2', '#e9e4ff', '#e9e4ff', 1)
    return standing('angry', 20, b)

# =====================================================================
# The cat
# =====================================================================

CAT = dict(fur='#222238', dark='#171729', rim=RIM, eye='#c3f2cb', pupil='#171729', nose='#f98ba9', inner='#484361')

def cat_drawing(pose, c=CAT, back=False):
    """The cat side on, facing right, feet at y 0. Pose names: stand,
    walk1, walk2, run, sit, push, innocent, hiss, scream, scratch, sleep,
    stare."""
    fur, rim, dark = c['fur'], c['rim'], c['dark']
    b = ''
    lift = 0
    body = dict(cx=0, cy=-8, rx=8, ry=4.6)
    head = (7.5, -14)
    tail = 'M-7 -9 q-6 -2 -6 -10 q0 -4 3 -5'
    legs = [(-5, -5, -5.5, 0), (-2.5, -5, -2.5, 0), (3, -5, 3, 0), (5.5, -5, 6, 0)]
    eyes, mouth, ears_back = 'open', None, False
    if pose in ('walk1', 'walk2'):
        k = 1 if pose == 'walk1' else -1
        legs = [(-5, -5, -5 - 2.5 * k, 0), (-2.5, -5, -2.5 + 2 * k, 0), (3, -5, 3 + 2.5 * k, 0), (5.5, -5, 5.5 - 2 * k, 0)]
        tail = 'M-7 -9 q-7 0 -8 -8 q0 -4 3 -6' if k > 0 else 'M-7 -9 q-5 -3 -4 -11 q1 -4 4 -4'
    elif pose == 'run':
        body = dict(cx=0, cy=-8, rx=10, ry=3.8)
        head = (9.5, -12)
        legs = [(-7, -6, -12, -2), (-5, -6, -9, -1), (5, -6, 10, -3), (7, -6, 12, -2)]
        tail = 'M-9 -9 q-6 -1 -10 -3'
        ears_back = True
    elif pose in ('sit', 'innocent', 'stare', 'scream'):
        body = dict(cx=-1, cy=-8, rx=5.6, ry=7.2)
        head = (2.5, -17.5)
        legs = [(1, -4, 2, 0), (3.5, -4, 4.4, 0)]
        tail = 'M-5 -2 q4 3 10 1'
        if pose == 'innocent':
            eyes = 'huge'
        if pose == 'stare':
            eyes = 'stare'
        if pose == 'scream':
            mouth = 'open'
            head = (3.5, -18.5)
    elif pose == 'push':
        body = dict(cx=-1, cy=-8, rx=5.6, ry=7.2)
        head = (2.5, -17.5)
        legs = [(1, -4, 2, 0), (4, -11, 11, -14)]
        tail = 'M-5 -2 q-6 -2 -6 -9 q0 -3 2 -4'
        eyes = 'sly'
    elif pose == 'hiss':
        body = dict(cx=0, cy=-11, rx=8, ry=6)
        head = (8, -13)
        legs = [(-5, -7, -6, 0), (-2.5, -7, -2.5, 0), (3, -7, 3, 0), (5.5, -7, 6.5, 0)]
        tail = 'M-7 -13 q-4 -6 -2 -14'
        mouth, eyes, ears_back = 'hiss', 'angry', True
    elif pose == 'scratch':
        body = dict(cx=1, cy=-13, rx=4.5, ry=8)
        head = (4, -23)
        legs = [(-1, -6, -1.5, 0), (1, -6, 1.5, 0), (3, -18, 9, -25), (4, -16, 9, -20)]
        tail = 'M-2 -6 q-7 1 -9 -4'
        eyes = 'shut'
    elif pose == 'sleep':
        body = dict(cx=0, cy=-4.5, rx=8.5, ry=4.5)
        head = (5, -6)
        legs = []
        tail = 'M-7 -3 q2 5 10 3'
        eyes = 'shut'
    if back:
        eyes = None
    # tail (behind)
    b += curve(tail, dark, 3.4) + curve(tail, fur, 2.2)
    for x0, y0, x1, y1 in legs[:len(legs) // 2]:              # far legs
        b += line([(x0, y0), (x1, y1)], dark, 3) + line([(x0, y0), (x1, y1)], shade(fur, -0.2), 2)
    b += ellipse(body['cx'], body['cy'], body['rx'], body['ry'], fur, dark, 0.9)
    # the rim light along the top
    b += curve(f'M{n(body["cx"] - body["rx"] * 0.7)} {n(body["cy"] - body["ry"] * 0.6)} '
               f'q{n(body["rx"] * 0.7)} {n(-body["ry"] * 0.6)} {n(body["rx"] * 1.3)} 0', rim, 0.9, 'opacity="0.8"')
    if pose == 'hiss':                                         # fur on end
        for i in range(7):
            x = body['cx'] - 6 + i * 2
            b += line([(x, body['cy'] - body['ry'] + 0.5), (x + 0.5, body['cy'] - body['ry'] - 2.5)], dark, 1.2)
    for x0, y0, x1, y1 in legs[len(legs) // 2:]:              # near legs
        b += line([(x0, y0), (x1, y1)], dark, 3) + line([(x0, y0), (x1, y1)], fur, 2)
    if pose == 'sleep':
        b += curve('M-7 -3 q2 5 10 3', fur, 2.2)
    # the head
    hx, hy = head
    er = -1 if ears_back else 0
    for ex in (-3.2, 1.6):
        tipx = hx + ex + (1 if not ears_back else -2.5)
        b += poly([(hx + ex - 1.6, hy - 2.5), (tipx, hy - 7.5 - er), (hx + ex + 2.6, hy - 2.8)], fur, dark, 0.8)
        b += poly([(hx + ex - 0.4, hy - 3), (tipx, hy - 6 - er), (hx + ex + 1.6, hy - 3.2)], c['inner'], None)
    b += ellipse(hx, hy, 5.2, 4.6, fur, dark, 0.9)
    b += curve(f'M{n(hx - 4)} {n(hy - 2.5)} q3 -3 7 -1', rim, 0.8, 'opacity="0.8"')
    if eyes:
        ex1, ex2, ey = hx - 0.2, hx + 3, hy - 0.6
        if eyes == 'open' or eyes == 'stare':
            r = 1.5 if eyes == 'open' else 1.8
            for ex in (ex1, ex2):
                b += ellipse(ex, ey, r * 0.9, r, c['eye'], None)
                b += ellipse(ex + 0.2, ey, 0.45 if eyes == 'open' else 0.3, r * 0.85, c['pupil'], None)
        elif eyes == 'huge':
            for ex in (ex1 - 0.3, ex2 + 0.3):
                b += circle(ex, ey, 2.2, c['eye'], dark, 0.4)
                b += circle(ex + 0.2, ey + 0.2, 1.7, c['pupil'], None)
                b += circle(ex - 0.5, ey - 0.6, 0.7, '#ffffff', None) + circle(ex + 0.6, ey + 0.6, 0.35, '#ffffff', None)
        elif eyes == 'sly':
            for ex in (ex1, ex2):
                b += path(f'M{n(ex - 1.4)} {n(ey)} q1.4 -1.2 2.8 0 q-1.4 1 -2.8 0 z', c['eye'], None)
                b += line([(ex - 1.6, ey - 0.6), (ex + 1.5, ey - 0.2)], dark, 0.7)
        elif eyes == 'angry':
            for ex in (ex1, ex2):
                b += ellipse(ex, ey, 1.4, 1.2, '#ffe14a', None) + ellipse(ex + 0.2, ey, 0.35, 1.0, c['pupil'], None)
                b += line([(ex - 1.5, ey - 1.8), (ex + 1.5, ey - 0.8)], dark, 0.8)
        elif eyes == 'shut':
            for ex in (ex1, ex2):
                b += curve(f'M{n(ex - 1.2)} {n(ey)} q1.2 1 2.4 0', rim, 0.6)
        b += path(f'M{n(hx + 4.2)} {n(hy + 0.8)} l1 0.4 l-0.8 0.8 z', c['nose'], None)
        if mouth == 'open':
            b += ellipse(hx + 3.4, hy + 2.6, 1.6, 1.4, '#6a1a2a', dark, 0.4)
        elif mouth == 'hiss':
            b += path(f'M{n(hx + 1.8)} {n(hy + 1.6)} q1.8 2.4 3.6 0 z', '#6a1a2a', dark, 0.4)
            b += line([(hx + 2.4, hy + 1.7), (hx + 2.6, hy + 2.6)], '#ffffff', 0.4)
        # whiskers
        b += line([(hx + 4, hy + 1.2), (hx + 8, hy + 0.4)], rim, 0.3, 'opacity="0.7"')
        b += line([(hx + 4, hy + 1.6), (hx + 8, hy + 2.2)], rim, 0.3, 'opacity="0.7"')
    return b

CAT_POSES = ['stand', 'walk1', 'walk2', 'run', 'sit', 'push', 'innocent', 'hiss', 'scream', 'scratch', 'sleep', 'stare']

for _pose in CAT_POSES:
    picture(lambda p=_pose: standing('cat-' + p, 36, cat_drawing(p), width=40))
for _pose in ('stand', 'walk1', 'walk2', 'run'):
    picture(lambda p=_pose: standing('catb-' + p, 36, cat_drawing(p, back=True), width=40))

# =====================================================================
# The human: dressing gown, slippers, a mug that never leaves their hand
# =====================================================================

SKIN, HAIR, GOWN, GOWN_D, PJ, SLIP = '#f2c4a0', '#5a3a2a', '#e98559', '#b8603e', '#6a9ad8', '#f4e1a0'

def human_drawing(pose, back=False):
    b = ''
    legs = [(-2.5, -24, -3, -2), (2.5, -24, 3, -2)]
    torso_y = -24
    arm_r = (5, -42, 8, -30)
    arm_l = (-5, -42, -7, -30)
    head = (0, -51)
    mug = True
    if pose in ('walk1', 'walk2'):
        k = 1 if pose == 'walk1' else -1
        legs = [(-2.5, -24, -2.5 - 4 * k, -2), (2.5, -24, 2.5 + 4 * k, -2)]
        arm_l = (-5, -42, -7 + 3 * k, -30)
    elif pose == 'sit':
        legs = [(-2.5, -16, 6, -16), (6, -16, 6, -2), (2.5, -16, 9, -16), (9, -16, 9, -2)]
        torso_y = -16
        arm_r = (5, -34, 10, -24)
        head = (0, -43)
    elif pose == 'crouch':
        legs = [(-2.5, -12, 4, -14), (4, -14, 3, -2), (2.5, -12, 8, -12), (8, -12, 8, -2)]
        torso_y = -12
        arm_r = (6, -28, 12, -6)
        head = (3, -38)
        mug = False
    elif pose == 'carry':
        arm_r = (5, -42, 9, -32)
        arm_l = (-5, -42, 7, -34)
        mug = False
    b2 = ''
    for i in range(0, len(legs), 1):
        x0, y0, x1, y1 = legs[i]
        b2 += line([(x0, y0), (x1, y1)], INK, 4.6) + line([(x0, y0), (x1, y1)], PJ, 3.4)
    b += b2
    for x0, y0, x1, y1 in legs:                                 # slippers at the ends of the lower legs
        if y1 == -2:
            b += ellipse(x1 + 1, -1.5, 3.2, 1.8, SLIP, INK, 0.6)
    ty = torso_y
    # the gown: a soft trapezoid
    hb = head[1] + 7
    b += path(f'M{n(-6)} {n(hb)} q-2 {n((ty - hb) / 2)} -2 {n(ty - hb + 2)} h16 q0 {n((hb - ty) / 2)} -2 {n(hb - ty - 2)} z'
              .replace('h16', 'h16'), GOWN, INK, 0.9)
    b += line([(0, hb + 1), (0, ty)], GOWN_D, 0.8)
    b += line([(-6, (hb + ty) / 2 + 2), (6, (hb + ty) / 2 + 2)], GOWN_D, 1.4)          # the belt
    for x0, y0, x1, y1 in (arm_l, arm_r):
        b += line([(x0, y0 + (ty + 24)), (x1, y1 + (ty + 24))], INK, 4) + line([(x0, y0 + (ty + 24)), (x1, y1 + (ty + 24))], GOWN, 2.8)
        b += circle(x1, y1 + (ty + 24), 1.7, SKIN, INK, 0.5)
    if mug and not back:
        x1, y1 = arm_r[2], arm_r[3] + (ty + 24)
        b += rect(x1 - 0.5, y1 - 4, 4.4, 5, '#ffffff', INK, 0.5, 0.6) + curve(f'M{n(x1 + 3.9)} {n(y1 - 3)} q2 1 0 2.4', INK, 0.6)
        b += curve(f'M{n(x1 + 1)} {n(y1 - 6)} q1 -2 0 -4 m1.5 4 q1 -2 0 -4', '#ffffff', 0.4, 'opacity="0.6"')
    hx, hy = head
    b += circle(hx, hy, 6, SKIN, INK, 0.9)
    if back:
        b += path(f'M{n(hx - 6.4)} {n(hy + 2)} q-1 -9 6 -9 q8 0 7 9 q-6 3 -13 0 z', HAIR, INK, 0.7)
    else:
        b += path(f'M{n(hx - 6.4)} {n(hy - 1)} q0 -7 6 -7 q7 0 7 7 l-2 -3 l-2 2 l-2 -3 l-2 2 l-2 -3 z', HAIR, INK, 0.7)
        b += circle(hx + 1, hy + 0.2, 0.7, INK, None) + circle(hx + 4, hy + 0.2, 0.7, INK, None)
        b += curve(f'M{n(hx + 1.5)} {n(hy + 3)} q1.5 1 3 0', INK, 0.6)
        b += line([(hx + 0.4, hy - 1.6), (hx + 1.8, hy - 1.9)], INK, 0.5)
    if pose == 'carry':                                         # the cat, dangling: limp, offended
        cat = cat_drawing('stand', CAT)
        b += group(cat, 5, -30, 70)
    return b

for _pose in ('stand', 'walk1', 'walk2', 'sit', 'crouch', 'carry'):
    picture(lambda p=_pose: standing('human-' + p, 72, human_drawing(p), width=48))
for _pose in ('stand', 'walk1', 'walk2', 'sit', 'carry'):
    picture(lambda p=_pose: standing('humanb-' + p, 72, human_drawing(p, back=True), width=48))

# =====================================================================
# The intruders, as seen through the glass: head and shoulders
# =====================================================================

def intruder(kind):
    if kind == 'dave':
        c = dict(CAT, fur='#f59665', dark='#392b40', rim='#ffcfaa', eye='#c3f2cb', inner='#b95e69')
    elif kind == 'stare':
        c = dict(CAT, fur='#8a8aa0', dark='#2a2a3a', rim='#d0d0e0', eye='#ffe14a', inner='#6a6a80')
    elif kind == 'king':
        c = dict(CAT, fur='#f4f1ff', dark='#4a4a6a', rim='#ffffff', eye='#7ac0e8', inner='#f4a0b0')
    elif kind == 'flirt':
        c = dict(CAT, fur='#e8c79a', dark='#4a3428', rim='#fff0d8', eye='#8ad86a', inner='#f4a0b0')
    else:                                                       # the reflection: us, faint
        c = dict(CAT)
    pose = 'stare' if kind == 'stare' else 'sit'
    b = group(cat_drawing(pose, c), 0, 0, 0, (1.4, 1.4))
    if kind == 'dave':                                         # tabby stripes, a vacant look
        for i in range(3):
            b += line([(-2 + i * 2.4, -30), (-1 + i * 2.4, -27)], '#ad5551', 1)
    if kind == 'king':                                          # a crown
        b += path('M-1 -35 l1 -5 l2.5 3 l2 -4 l2 4 l2.5 -3 l1 5 z', '#ffd84a', INK, 0.6)
    if kind == 'flirt':                                         # patches and a bow
        b += ellipse(-3, -12, 4, 3, '#4a3428', None, extra='opacity="0.7"') + ellipse(4, -26, 2.4, 2, '#d77a60', None)
        b += path('M-2 -32 l-3 -2 v4 z M-2 -32 l3 -2 v4 z', '#f98ba9', INK, 0.4)
    if kind == 'mirror':
        return standing('intruder-' + kind, 60, f'<g opacity="0.55">{b}</g>', width=48)
    return standing('intruder-' + kind, 60, b, width=48)

for _k in ('dave', 'stare', 'king', 'flirt', 'mirror'):
    picture(lambda k=_k: intruder(k))

# =====================================================================
# The title screen
# =====================================================================

@picture
def title():
    d = [lin('sky', [(0, '#3a2f7a'), (0.55, '#bd9ad7'), (1, '#ffabb8')]),
         lin('wall', [(0, '#232946'), (1, '#676399')], 0, 0, 0.8, 1),
         lin('wood', [(0, '#615581'), (1, '#292940')]),
         lin('logo', [(0, '#fff4c2'), (0.45, '#e8b56d'), (1, '#d77a60')], extra='gradientUnits="userSpaceOnUse" y1="18" y2="66"'),
         lin('logo2', [(0, '#ffd2e0'), (0.4, '#f98ba9'), (1, '#c9405a')], extra='gradientUnits="userSpaceOnUse" y1="76" y2="153"'),
         rad('moon', [(0, '#ffffff'), (1, '#f8eafa')])]
    b = rect(0, 0, 448, 272, 'url(#wall)')
    for i in range(14):                                         # wallpaper diamonds
        for j in range(9):
            x, y = 16 + i * 32 + (j % 2) * 16, 10 + j * 22
            b += path(f'M{x} {y - 4} l3 4 l-3 4 l-3 -4 z', 'none', '#bac2fa', 0.5, 'opacity="0.12"')
    # the big window, and the town at dusk
    WX, WY, WW, WH = 300, 66, 132, 124
    b += rect(WX, WY, WW, WH, 'url(#sky)')
    b += circle(WX + 100, WY + 26, 11, 'url(#moon)', None)
    b += path(f'M{WX} {WY + 82} l20 -12 l17 10 l23 -14 l21 15 l33 -16 l18 10 v{WH - 75} h-{WW} z', '#7976ab', None)
    b += path(f'M{WX} {WY + 98} l20 -15 l18 10 v17 h10 v-20 l24 -17 l24 17 v15 h14 v-14 l22 -12 v{WH - 81} h-{WW} z', '#444a77', None)
    for i in range(12):
        b += rect(WX + 8 + (i * 37) % (WW - 16), WY + 96 + (i * 13) % 20, 2, 3, '#ffe9a8', None, extra='opacity="0.8"')
    b += rect(WX, WY, WW, WH, 'none', '#a7adc8', 4)
    b += line([(WX + WW / 2, WY), (WX + WW / 2, WY + WH)], '#a7adc8', 3)
    b += path(f'M{WX - 8} {WY - 8} h22 q-3 50 -14 62 l7 72 l-17 2 z M{WX + WW + 8} {WY - 8} h-22 q3 48 14 61 l-7 73 l17 2 z', '#565682', None)
    # the floor
    b += rect(0, 222, 448, 50, 'url(#wood)')
    for x in range(-40, 460, 70):
        b += line([(x + 60, 222), (x, 272)], '#29293e', 1)
    # the shelf the cat sits on: the glass goes on the right-hand end (bastardcat.c, TITLE_EDGE)
    b += rect(196, 176, 104, 7, '#a07a52', INK, 1)
    b += path('M206 183 l5 12 h-7 z M290 183 l-5 12 h7 z', '#7a5634', INK, 0.8)
    for i, (h, c) in enumerate(((24, '#d77a60'), (20, '#8cb978'), (26, '#e9b764'), (18, '#af82a8'))):
        b += rect(200 + i * 8, 176 - h, 7, h, c, INK, 0.6)
    # the name
    b += text('BASTARD', 22, 18, 7, 'url(#logo)', False, '#171729', 0.8)
    b += text('CAT', 22, 76, 11, 'url(#logo2)', False, '#171729', 0.9)
    b += text('A GS/OS 64 ORIGINAL', 22, 160, 1, '#b9f4ed', False, '#171729')
    sub = 'THE HOUSE IS YOURS. THE HUMAN JUST LIVES HERE.'
    b += text(sub, 224, 206, 1, '#e9e4ff', True, '#171729')
    return svg('title', 448, 272, d, b)

@picture
def title_cat():
    """The title's cat on the shelf, big: tail and all (title-cat), and
    reaching for the glass (title-push)."""
    return standing('title-cat', 70, group(cat_drawing('sit'), 0, 0, 0, (2.6, 2.6)), width=80)

@picture
def title_push():
    return standing('title-push', 70, group(cat_drawing('push'), 0, 0, 0, (2.6, 2.6)), width=80)

@picture
def title_glass():
    return standing('title-glass', 40, group(glass_body(0, 0), 0, 0, 0, (2.2, 2.2)))

@picture
def icon():
    """The app's icon: the cat's face, a glass going over."""
    d = [rad('bg', [(0, '#676399'), (1, '#232946')])]
    b = rect(0, 0, 64, 64, 'url(#bg)', None, 0, 12)
    b += group(cat_drawing('push'), 26, 58, 0, (2.4, 2.4))
    b += group(glass_body(0, 0), 52, 30, 35, (1.8, 1.8))
    return svg('icon', 64, 64, d, b)

if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    names = []
    for make in PICTURES:
        name, body = make()
        open(os.path.join(out, name + '.svg'), 'w').write(body)
        names.append(name)
    print(len(names), 'pictures:', ' '.join(names))
