"""Maddox Grim's record shop: the room, its counter, Maddox and the shop's
door, as SVG in the game's units, like sprites.py (which writes these too).

The room is one screen, 320 by 176 (20 by 11 tiles), drawn to fit the
shop's map in rexrocket.c: the floor is the bottom row; the two record
racks are ledges on row 8 (tiles 4 to 8, and 11 to 13), their tops at 128;
the counter is tiles 15 to 19, drawn on its own (counter.svg) so Maddox
stands behind it. The Reapers' poster and the band posters are the big
pictures (disk/rexrocket/pictures), drawn on the wall by the game."""
import math
from closeups import letters, lin, rad, INK
from sprites import path, rrect, circle, svg

PICTURES = []

def picture(f):
    PICTURES.append(f)
    return f

SLEEVES = ['#ff4fb0', '#50e0ff', '#ffd447', '#7dff6a', '#ff7a3c', '#b07dff', '#f8f4e8', '#e0303a', '#40a0ff']

def rack(x0, x1):
    """A wooden bin of records, its top at 128, down to the floor at 160."""
    b = rrect(x0, 128, x1 - x0, 32, 1, 'url(#wood)', INK, 0.75)
    # sleeves standing in the bin, leaning a little, their tops showing
    n, k = int((x1 - x0 - 4) / 5), 0
    for i in range(n):
        x = x0 + 3 + i * 5
        col = SLEEVES[(i * 4 + int(x0)) % len(SLEEVES)]
        b += f'<path d="M{x} 129 L{x + 4.4} 127.4 L{x + 4.4} 137 L{x} 137 Z" fill="{col}" stroke="{INK}" stroke-width="0.35"/>'
    b += rrect(x0 + 1, 136, x1 - x0 - 2, 23, 0.6, 'url(#woodfront)', INK, 0.5)
    b += f'<rect x="{x0 + (x1 - x0) / 2 - 9}" y="143" width="18" height="6" rx="0.6" fill="#f8f4e8" stroke="{INK}" stroke-width="0.35"/>'
    b += letters('A-Z' if x0 < 100 else 'NEW', x0 + (x1 - x0) / 2, 144.2, 0.55, None, 0.1, True).join(['<path d="', '" fill="#16121c"/>'])
    return b

@picture
def shop_room():
    d = [lin('wall', [(0, '#3a1a44'), (0.7, '#24102c'), (1, '#160a1c')]),
         lin('wood', [(0, '#a86a3a'), (1, '#5a3418')]),
         lin('woodfront', [(0, '#8a5228'), (1, '#4a2a12')]),
         lin('floor', [(0, '#6a4428'), (1, '#3a2414')]),
         lin('glass', [(0, '#1a2a5a'), (1, '#0a0e24')]),
         rad('lamp', [(0, '#ffe8b0', 0.55), (1, '#ffb060', 0)])]
    b = '<rect width="320" height="176" fill="url(#wall)"/>'
    for x in range(8, 320, 16):                      # wallpaper stripes
        b += f'<rect x="{x}" y="12" width="3" height="148" fill="#ffffff" opacity="0.035"/>'
    b += '<rect width="320" height="12" fill="#120814"/><rect y="11" width="320" height="1.2" fill="#5a3418"/>'
    # lamps, hanging, and their light
    for x in (96, 216):
        b += f'<ellipse cx="{x}" cy="46" rx="46" ry="40" fill="url(#lamp)"/>'
        b += f'<path d="M{x} 12 L{x} 22" stroke="{INK}" stroke-width="0.6"/>'
        b += path(f'M{x - 7} 28 Q{x} 18 {x + 7} 28 Z', '#e0303a', INK, 0.6)
        b += circle(x, 29, 2.2, '#fff4c8', None)
    # the window, with the city at night and a flyer taped in it
    b += rrect(36, 44, 34, 60, 1, '#4a2a12', INK, 0.8) + rrect(39, 47, 28, 54, 0.5, 'url(#glass)', None)
    for i in range(9):
        wx, wy = 41 + (i * 7) % 24, 70 + (i * 5) % 28
        b += f'<rect x="{wx}" y="{wy}" width="1.6" height="2" fill="{["#ff4fb0", "#ffd860", "#50e0ff"][i % 3]}"/>'
    b += '<path d="M39 82 L44 76 L49 80 L55 72 L61 78 L67 74 L67 101 L39 101 Z" fill="#100820"/>'
    b += rrect(44, 52, 15, 18, 0.3, '#f0ead8', INK, 0.4, 'transform="rotate(-4 51 61)"')
    for k in range(5):
        b += f'<rect x="{46}" y="{55 + k * 3}" width="{10 - (k % 2) * 3}" height="1" fill="#16121c" opacity="0.6" transform="rotate(-4 51 61)"/>'
    b += '<path d="M43 52 L47 53" stroke="#d8d0b0" stroke-width="1.4" opacity="0.8"/>'
    # the neon sign on the back wall
    sign1 = letters('MADDOX GRIM', 170, 18, 1.2, None, 0.2, True)
    sign2 = letters('RECORDS', 170, 30, 1.2, None, 0.2, True)
    b += f'<path d="{sign1}" fill="#ff4fb0" opacity="0.35" transform="translate(0.6 0.6)"/><path d="{sign1}" fill="#ffb0e0"/>'
    b += f'<path d="{sign2}" fill="#50e0ff" opacity="0.35" transform="translate(0.6 0.6)"/><path d="{sign2}" fill="#c8f8ff"/>'
    # a shelf of records behind the counter
    b += rrect(236, 96, 80, 3, 0.5, 'url(#wood)', INK, 0.6)
    for i in range(14):
        x = 238 + i * 5.4
        b += f'<rect x="{x}" y="{88 - (i % 3)}" width="4.4" height="{8 + (i % 3)}" fill="{SLEEVES[(i * 2) % len(SLEEVES)]}" stroke="{INK}" stroke-width="0.35"/>'
    # the floor
    b += '<rect y="160" width="320" height="16" fill="url(#floor)"/>'
    for x in range(0, 320, 24):
        b += f'<path d="M{x} 160 L{x} 176" stroke="#2a180c" stroke-width="0.6"/>'
    b += '<path d="M0 160.4 L320 160.4" stroke="#1a0e06" stroke-width="1"/><path d="M0 168 L320 168" stroke="#2a180c" stroke-width="0.4"/>'
    b += rack(64, 144) + rack(176, 224)
    return svg('shop-room', 0, 0, 320, 176, d, b)

@picture
def counter():
    """Tiles 15 to 19, from 116 down to the floor (160)."""
    d = [lin('top', [(0, '#c88a4a'), (1, '#6a3a18')]), lin('front', [(0, '#7a4a22'), (1, '#3a2010')]),
         lin('till', [(0, '#d8dee8'), (1, '#6a7484')])]
    b = rrect(240, 120, 80, 40, 0.8, 'url(#front)', INK, 0.75)
    for x in (252, 272, 292, 312):                    # panels
        b += rrect(x - 9, 126, 16, 28, 0.8, 'none', '#2a1608', 0.6)
    b += rrect(237, 116, 83, 5, 1, 'url(#top)', INK, 0.75)
    # the till, and the tricorn hat on the counter
    b += rrect(296, 104, 16, 12, 1, 'url(#till)', INK, 0.6) + rrect(298, 106, 12, 4, 0.4, '#1e4a2a', None)
    b += '<rect x="299" y="107" width="5" height="1.2" fill="#61ff7a"/>'
    b += path('M244 116 L246 110 Q251 106 256 110 L258 116 Z', '#1a1420', INK, 0.6)
    b += path('M243 116 Q251 112 259 116', 'none', '#e0b030', 0.6)
    return svg('counter', 236, 103, 84, 57, d, b)

def maddox(n):
    """From the waist up, 26 by 36 (he stands behind the counter): grand,
    faded, in an old hussar jacket. n: 0 still, 1 polishing a 7-inch, 2
    his stiff little dance (arms up)."""
    d = [rad('skin', [(0, '#f6e6da'), (0.7, '#e0c4b0'), (1, '#b8907a')], 0.4, 0.35, 0.7),
         lin('hair', [(0, '#f0f2f6'), (1, '#9aa0aa')]),
         lin('coat', [(0, '#3a52b0'), (1, '#1a2460')], 0, 0, 1, 1),
         lin('gold', [(0, '#fff2a8'), (1, '#b07a10')])]
    b = ''
    # the ponytail, behind
    b += path('M15 8 Q22 12 21 24 Q20 28 18 30 Q18 20 14 12 Z', '#b8bcc4', INK, 0.6)
    # arms: down at his sides, holding a record up, or raised
    if n == 2:
        b += path('M5 23 L1 12 L3.6 11 L8 21 Z', 'url(#coat)', INK, 0.6) + path('M21 23 L25 12 L22.4 11 L18 21 Z', 'url(#coat)', INK, 0.6)
        b += circle(2.2, 10.8, 1.6, 'url(#skin)', INK, 0.5) + circle(23.8, 10.8, 1.6, 'url(#skin)', INK, 0.5)
    # the body: jacket, braid, the frilly shirt at the neck, epaulettes
    b += path('M4 36 L5 22 Q6 18.5 13 18 Q20 18.5 21 22 L22 36 Z', 'url(#coat)', INK, 0.7)
    for k in range(4):
        y = 24 + k * 3
        b += f'<path d="M8 {y} L18 {y}" stroke="#e0b030" stroke-width="0.8" stroke-linecap="round"/>'
        b += circle(8, y, 0.7, 'url(#gold)', None) + circle(18, y, 0.7, 'url(#gold)', None)
    b += path('M10.4 18.4 Q13 23 15.6 18.4 Q14.8 21 13 21.6 Q11.2 21 10.4 18.4 Z', '#e4e0d8', INK, 0.5)
    b += rrect(3.2, 18.6, 5, 2.2, 0.8, 'url(#gold)', INK, 0.5) + rrect(17.8, 18.6, 5, 2.2, 0.8, 'url(#gold)', INK, 0.5)
    if n == 1:                                           # a 7-inch single, held up to polish
        b += circle(9, 26, 5, '#121018', INK, 0.5) + circle(9, 26, 1.4, '#e0303a', None)
        b += '<path d="M6.4 23.6 A4 4 0 0 1 11 22.6" stroke="#ffffff" stroke-width="0.4" fill="none" opacity="0.6"/>'
        b += circle(13.4, 27.5, 1.6, 'url(#skin)', INK, 0.5) + circle(5, 28, 1.6, 'url(#skin)', INK, 0.5)
    # the head: long face, grey hair swept back, the monocle on its chain
    b += path('M13 17.6 Q8.6 17.4 8.2 11 Q8 5 13 4.6 Q18 5 17.8 11 Q17.4 17.4 13 17.6 Z', 'url(#skin)', INK, 0.7)
    b += path('M8 10 Q7.6 3.4 13 2.6 Q18.6 3 18.4 9.6 Q16 5.6 12 6.4 Q9.4 7 8 10 Z', 'url(#hair)', INK, 0.6)
    b += '<path d="M10 10 L12 9.6 M14.6 9.6 L16.4 10" stroke="#8a8a90" stroke-width="0.6" stroke-linecap="round"/>'
    b += circle(11.2, 11.4, 0.55, INK, None) + circle(15.2, 11.4, 0.55, INK, None)
    b += circle(15.2, 11.4, 1.7, 'none', '#e0b030', 0.5)
    b += path('M16.8 12 Q18 16 16 21', 'none', '#e0b030', 0.3)
    b += '<path d="M13 12 L12.6 14.2 L13.4 14.4" stroke="#b8907a" stroke-width="0.4" fill="none"/>'
    b += path('M11.4 15.6 Q13 16.4 14.8 15.4', 'none', INK, 0.45)
    return svg(f'maddox-{n}', 0, 0, 26, 36, d, b)

for _n in range(3):
    picture(lambda n=_n: maddox(n))

def shop_door(n):
    """In the level, the shop's door: two tiles tall, as the exit is, with
    RECORDS in neon over it (flickering: n is lit or dim)."""
    d = [lin('frame', [(0, '#c88a4a'), (1, '#5a3418')], 0, 0, 1, 0), lin('glass', [(0, '#2a1a4a'), (1, '#0a0614')])]
    b = rrect(-1, -12, 18, 28, 1, 'url(#frame)', INK, 0.8) + rrect(1.4, -10, 13.2, 26, 0.5, 'url(#glass)', None)
    b += circle(8, 0, 4.2, '#121018', None) + circle(8, 0, 1.2, '#ff4fb0', None)
    b += '<path d="M5 -2.6 A3.6 3.6 0 0 1 9.6 -3.6" stroke="#ffffff" stroke-width="0.35" fill="none" opacity="0.5"/>'
    b += circle(12.6, 6, 0.7, '#e0b030', None)
    sign = letters('RECORDS', 8, -15.6, 0.33, None, 0.06, True)
    b += rrect(-0.8, -16.4, 17.6, 3.6, 0.6, '#100814', INK, 0.5)
    b += f'<path d="{sign}" fill="{"#ff8ad0" if n else "#7a2a5a"}"/>'
    return svg(f'shop-door-{n}', -1, -16.6, 18, 32.6, d, b)

for _n in range(2):
    picture(lambda n=_n: shop_door(n))

# ---- Maddox's gifts, and the trophy shelf they go on ----
# Each gift is 32 by 32, standing on its bottom edge, so the game can put
# them on the shelf in a row (gift-1 to gift-4, one a level).

@picture
def gift_1():
    """An Ensoniq synth chip: a long black chip, its legs, a label."""
    d = [lin('chip', [(0, '#3a3a46'), (1, '#121218')]), lin('leg', [(0, '#f0f2f6'), (1, '#8a909c')])]
    b = ''
    for i in range(9):                                  # the legs, both sides, seen a little from above
        x = 5 + i * 2.6
        b += rrect(x, 17, 1.2, 4, 0.2, 'url(#leg)', INK, 0.3) + rrect(x, 26, 1.2, 5, 0.2, 'url(#leg)', INK, 0.3)
    b += path('M3 18 L29 18 L29 27 L3 27 Z', 'url(#chip)', INK, 0.6)
    b += path('M3 18 L5 15 L31 15 L29 18 Z', '#4a4a58', INK, 0.5) + path('M29 18 L31 15 L31 24 L29 27 Z', '#202028', INK, 0.5)
    b += path('M3 21 A1.6 1.6 0 0 0 3 24', 'none', '#8a8a98', 0.4)
    b += rrect(8, 20, 17, 5, 0.4, '#e0b030', None)
    b += f'<path d="{letters("DOC", 16.5, 21, 0.5, None, 0.08, True)}" fill="#16121c"/>'
    b += '<path d="M5 16.4 L28 16.4" stroke="#ffffff" stroke-width="0.4" opacity="0.4"/>'
    return svg('gift-1', 0, 0, 32, 32, d, b)

@picture
def gift_2():
    """A rare 7-inch single in its picture sleeve, the record peeking out."""
    d = [lin('sl', [(0, '#ff4fb0'), (1, '#7a1a6a')], 0, 0, 1, 1), rad('vinyl', [(0, '#2a2830'), (1, '#060608')])]
    b = circle(21, 14, 11, 'url(#vinyl)', INK, 0.5) + circle(21, 14, 3.4, '#e0303a', None) + circle(21, 14, 0.6, '#ffffff', None)
    b += '<path d="M14 8 A9 9 0 0 1 22 4.8" stroke="#ffffff" stroke-width="0.5" fill="none" opacity="0.5"/>'
    b += rrect(3, 9, 22, 22, 0.6, 'url(#sl)', INK, 0.6)
    b += circle(14, 18, 6, '#ffd447', None) + circle(14, 18, 3.2, '#ff7a3c', None)
    b += f'<path d="{letters("RARE", 14, 26.4, 0.55, None, 0.08, True)}" fill="#ffffff"/>'
    b += '<path d="M4 10 L24 10" stroke="#ffffff" stroke-width="0.4" opacity="0.5"/>'
    return svg('gift-2', 0, 0, 32, 32, d, b)

@picture
def gift_3():
    """A long-forgotten bubblegum, twisted in a striped wrapper."""
    d = [lin('wrap', [(0, '#ffb0d8'), (1, '#e0508e')])]
    b = path('M3 20 L8 23 L3 28 L4 21 Z', '#ff8ac4', INK, 0.5) + path('M29 20 L24 23 L29 28 L28 21 Z', '#ff8ac4', INK, 0.5)
    b += rrect(7, 17, 18, 12, 4, 'url(#wrap)', INK, 0.6)
    for x in (11, 15, 19, 23):
        b += f'<path d="M{x} 17.6 L{x - 2} 28.4" stroke="#ffffff" stroke-width="1" opacity="0.6"/>'
    b += rrect(10.5, 20.6, 11, 5, 0.6, '#ffffff', None)
    b += f'<path d="{letters("1981", 16, 21.6, 0.5, None, 0.08, True)}" fill="#c01e6a"/>'
    b += circle(26, 11, 4, '#ff8ac4', INK, 0.4) + circle(25, 10, 1.2, '#ffffff', None, extra='opacity="0.6"')   # a bubble
    return svg('gift-3', 0, 0, 32, 32, d, b)

@picture
def gift_4():
    """His old tour jacket on a hanger: the hussar jacket, gold braid."""
    d = [lin('coat', [(0, '#3a52b0'), (1, '#1a2460')], 0, 0, 1, 1), lin('gold', [(0, '#fff2a8'), (1, '#b07a10')])]
    b = path('M16 2 Q18 2 18 4 Q18 5.4 16 6', 'none', '#a0a4ac', 0.7)
    b += path('M16 6 L4 11 L28 11 Z', 'none', '#a0a4ac', 0.8)
    b += path('M5 31 L4 13 Q4 10.6 9 10 L13 9.6 L16 14 L19 9.6 L23 10 Q28 10.6 28 13 L27 31 Z', 'url(#coat)', INK, 0.6)
    b += path('M1.6 25 L4 13 L6.4 14 L5.4 26 Z', 'url(#coat)', INK, 0.5) + path('M30.4 25 L28 13 L25.6 14 L26.6 26 Z', 'url(#coat)', INK, 0.5)
    for k in range(5):
        y = 15 + k * 3
        b += f'<path d="M10 {y} L22 {y}" stroke="#e0b030" stroke-width="0.8" stroke-linecap="round"/>'
        b += circle(10, y, 0.7, 'url(#gold)', None) + circle(22, y, 0.7, 'url(#gold)', None)
    b += rrect(3.4, 10.6, 5, 2, 0.8, 'url(#gold)', INK, 0.4) + rrect(23.6, 10.6, 5, 2, 0.8, 'url(#gold)', INK, 0.4)
    b += f'<path d="{letters("TOUR", 16, 27.4, 0.45, None, 0.07, True)}" fill="#e0b030"/>'
    return svg('gift-4', 0, 0, 32, 32, d, b)

@picture
def trophy_shelf():
    """One shelf of the trophy cabinet, 250 by 12: a wooden board on brass
    brackets, room for five gifts (centred at 25, 75, 125, 175 and 225),
    which stand on its top edge. The game puts up as many as it needs."""
    d = [lin('wood', [(0, '#c88a4a'), (1, '#6a3a18')]), lin('woodfront', [(0, '#8a5228'), (1, '#4a2a12')]),
         lin('brass', [(0, '#fff2a8'), (1, '#9a6a10')])]
    b = ''
    for x in (22, 228):
        b += path(f'M{x - 2.5} 6 L{x + 2.5} 6 L{x + 2.5} 12 Q{x} 10 {x - 2.5} 12 Z', 'url(#brass)', INK, 0.5)
    b += rrect(1, 0, 248, 3.6, 0.8, 'url(#wood)', INK, 0.6) + rrect(3, 3.6, 244, 2.8, 0.4, 'url(#woodfront)', INK, 0.5)
    b += '<path d="M3 0.8 L247 0.8" stroke="#ffffff" stroke-width="0.4" opacity="0.3"/>'
    return svg('trophy-shelf', 0, 0, 250, 12, d, b)
