#!/usr/bin/env python3
"""Rex Rocket's six weapons, as SVG for Ink, in the game's units: each one
to pick up (16 by 16), in Rex's hand (drawn with the hand at 0 0, Rex
facing right), and what it fires.

    tools/rexrocket/weapons.py SHEET.svg

writes a sheet of all six, big, for Paul's notes. The game takes the same
drawings at build step 2."""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from closeups import letters, lin, rad, INK
from sprites import path, rrect, circle, svg, rex, REX_DEFS, W

DEFS = [
    lin('w-red', [(0, '#ff6a78'), (0.5, '#e0303a'), (1, '#8a1424')]),
    lin('w-ivory', [(0, '#fffaf0'), (1, '#d8ccb4')]),
    lin('w-beige', [(0, '#efe4c8'), (0.6, '#cdbd96'), (1, '#8e7f5c')]),
    lin('w-steel', [(0, '#f0f4fa'), (0.45, '#b8c2d0'), (1, '#5c6676')]),
    lin('w-dark', [(0, '#5a5f70'), (1, '#1e2028')]),
    lin('w-leather', [(0, '#a8714a'), (1, '#4e2c16')]),
    lin('w-copper', [(0, '#ffd0a0'), (0.4, '#d8813f'), (1, '#7a3a14')], 0, 0, 1, 0, 'spreadMethod="reflect"'),
    lin('w-gel', [(0, '#a8f0ff', 0.9), (0.5, '#30b8f0', 0.85), (1, '#0a5aa8', 0.95)]),
    lin('w-lid', [(0, '#ffffff'), (1, '#c0c8d8')]),
    lin('w-lcd', [(0, '#c8f8a0'), (1, '#5ab040')]),
    lin('w-neon', [(0, '#ff3fa0'), (0.5, '#ffd447'), (1, '#40e0ff')], 0, 0, 1, 0),
    rad('w-cone', [(0, '#8a8f9e'), (0.35, '#3a3e4a'), (0.8, '#14161c'), (1, '#5a5f70')]),
    rad('w-lens', [(0, '#6a90c0'), (0.3, '#1a2440'), (1, '#05070c')], 0.4, 0.35, 0.6),
    rad('w-ball', [(0, '#fff6c0'), (0.5, '#ffb030'), (1, '#8a4a10')], 0.35, 0.35, 0.7),
    rad('w-spark', [(0, '#ffffff'), (0.3, '#b0f0ff'), (1, '#40a0ff', 0)]),
    rad('w-flash', [(0, '#ffffff'), (0.35, '#fffbe0', 0.9), (1, '#fff0a0', 0)]),
    rad('w-boom', [(0, '#ffffff'), (0.3, '#ffe060'), (0.65, '#ff7a20', 0.9), (1, '#ff3a10', 0)]),
    rad('w-ring', [(0, '#ff3fa0', 0), (0.75, '#ff3fa0', 0), (0.88, '#ffb0e0', 0.9), (1, '#40e0ff', 0)]),
    rad('w-glow-g', [(0, '#e0ffd0'), (0.4, '#7aff50', 0.8), (1, '#2ac020', 0)]),
]

def g(body, x=0, y=0, s=1, r=0):
    return f'<g transform="translate({x} {y}) rotate({r}) scale({s})">{body}</g>'

def line(d, colour, width, extra=''):
    return f'<path d="{d}" stroke="{colour}" stroke-width="{width}" fill="none" stroke-linecap="round" stroke-linejoin="round" {extra}/>'

# ---- The Keytar: a strap-on synth, a note with every shot ----

def keytar():
    k = path('M1 6.2 Q1 5 2.2 5 L10.5 5 Q11.8 5 12 6.4 L12.2 9.6 Q12.2 11 10.8 11 L2.2 11 Q1 11 1 9.8 Z', 'url(#w-red)')
    k += rrect(2.4, 6.2, 8.4, 2.6, 0.3, 'url(#w-ivory)', sw=0.45)
    k += ''.join(f'<rect x="{2.4 + 1.05 * i - 0.25:.2f}" y="6.2" width="0.5" height="1.5" fill="{INK}"/>' for i in (1, 2, 4, 5, 6))
    k += ''.join(line(f'M{2.4 + 1.05 * i:.2f} 7.7 L{2.4 + 1.05 * i:.2f} 8.8', '#8a8070', 0.15) for i in range(1, 8))
    k += rrect(11.8, 7.2, 3.4, 1.4, 0.3, 'url(#w-dark)', sw=0.45)                 # the neck
    k += path('M15 6.4 L16.4 6.8 L16.4 9 L15 9.4 Z', 'url(#w-red)', sw=0.45)       # the head
    k += circle(2.5, 9.9, 0.45, '#ffd447', sw=0.3) + circle(3.9, 9.9, 0.45, '#40e0ff', sw=0.3)
    k += line('M1.8 5.6 L10.6 5.6', '#ffb0b8', 0.35, 'opacity="0.8"')
    return k

def keytar_icon():
    return g(keytar(), 0.4, 3.2, 0.92, -18)

def keytar_held():                      # slung across him, fingers on the keys
    return g(keytar(), -8.6, -0.6, 0.62, -14)

def keytar_shot():                      # sound waves, growing as they go
    return ''.join(line(f'M{x} {-r} Q{x + r * 0.7} 0 {x} {r}', c, 0.9) for x, r, c in
                   ((0, 1.2, '#ff3fa0'), (1.6, 2.0, '#ffd447'), (3.2, 2.8, '#40e0ff'))) + \
           '<path d="M-1 -1.2 L-1 0.6 M-1 -1.2 L0 -1.4" stroke="#ffffff" stroke-width="0.4" fill="none" opacity="0"/>'

# ---- The Arc Glove: a home-made Tesla coil on his wrist ----

def glove():
    k = path('M3 7 Q3 4.6 5.4 4.6 L10.2 4.6 Q12.6 4.6 12.6 7 L12.6 10.4 Q12.6 12.6 10.2 12.6 L5.4 12.6 Q3 12.6 3 10.4 Z', 'url(#w-leather)')
    k += ''.join(line(f'M{x} 5 L{x} 7.6', '#3a200e', 0.35) for x in (6.2, 8.0, 9.8))                 # knuckles
    k += rrect(0.4, 6.2, 3.4, 5.2, 0.6, 'url(#w-copper)', sw=0.5)                                       # the coil
    k += ''.join(line(f'M0.6 {y:.1f} L3.6 {y:.1f}', '#7a3a14', 0.3) for y in (7.0, 7.8, 8.6, 9.4, 10.2, 11.0))
    k += line('M7.6 4.6 L7.6 2.6', INK, 0.9) + line('M7.6 4.6 L7.6 2.6', '#b8c2d0', 0.5)
    k += circle(7.6, 2.0, 1.3, 'url(#w-ball)', sw=0.45)
    k += circle(7.2, 1.6, 0.35, '#ffffff', None)
    return k

def glove_icon():
    return glove() + line('M9 1.2 L10.6 0.4 L10.2 1.8 L12 1.2', '#b0f0ff', 0.45)

def glove_held():                       # the glove is his hand
    return g(glove(), -3.4, -4.2, 0.6)

def glove_shot():                       # a bolt with a white-hot core
    d = 'M0 0 L2.2 -1.2 L3 0.6 L5.2 -0.8 L6 1 L8 0'
    return (f'<ellipse cx="4" cy="0" rx="5" ry="2.4" fill="url(#w-spark)"/>' + line(d, '#40a0ff', 1.2) + line(d, '#ffffff', 0.45))

# ---- The Debugger: a chunky handheld that fires a beam of code ----

def debugger():
    k = rrect(2, 3.6, 10.4, 9.6, 1.6, 'url(#w-beige)')
    k += rrect(3.4, 4.8, 7.6, 4.4, 0.5, '#2a3a20', sw=0.45)
    k += rrect(3.9, 5.3, 6.6, 3.4, 0.3, 'url(#w-lcd)', None)
    # the bug on its screen, crossed out
    k += '<ellipse cx="7.2" cy="7" rx="1.3" ry="1.1" fill="#1e3a14"/>'
    k += ''.join(line(f'M{5.6 + dx} {6.2 + dy} L{8.8 - dx} {7.8 - dy}', '#1e3a14', 0.25) for dx, dy in ((0, 0.8), (0, 0), (0, -0.8)))
    k += line('M5.2 5.6 L9.4 8.4', '#e02a3a', 0.45)
    k += circle(4.6, 10.8, 0.8, '#e0303a', sw=0.4) + circle(6.8, 10.8, 0.8, '#40a0ff', sw=0.4)
    k += rrect(8.6, 10.2, 2.6, 0.6, 0.3, '#5c6676', None) + rrect(8.6, 11.2, 2.6, 0.6, 0.3, '#5c6676', None)
    k += line('M11.2 3.8 L13.6 0.8', INK, 0.8) + line('M11.2 3.8 L13.6 0.8', '#b8c2d0', 0.4)   # the aerial
    k += circle(13.7, 0.7, 0.6, '#ff3a4a', sw=0.35)
    k += line('M2.8 4.8 L2.8 11.6', '#fffaf0', 0.4, 'opacity="0.7"')
    return k

def debugger_icon():
    return debugger()

def debugger_held():                    # held out in front, screen up
    return g(debugger(), -1.4, -5.4, 0.55)

def debugger_shot():                    # a slow green beam, bits riding on it
    bits = ''.join(f'<rect x="{x}" y="{-0.9 if i % 2 else 0.2}" width="{0.5 if i % 2 else 1.1}" height="0.7" fill="#eaffdc"/>'
                   for i, x in enumerate((0.4, 1.8, 2.8, 4.2, 5.4, 6.6)))
    return '<ellipse cx="4" cy="0" rx="5" ry="2.2" fill="url(#w-glow-g)"/>' + rrect(0, -0.6, 8, 1.2, 0.6, '#7aff50', None, extra='opacity="0.7"') + bits

# ---- Hair Gel: Rex's secret, in an exploding pot ----

def gel_pot():
    k = path('M2.4 6.8 L3.2 13.2 Q3.4 14.6 8 14.6 Q12.6 14.6 12.8 13.2 L13.6 6.8 Z', 'url(#w-gel)')
    k += '<path d="M4 8.4 Q5 7.6 6 8.4 Q7 9.2 8 8.4 Q9 7.6 10 8.4 Q11 9.2 12 8.4" stroke="#e0fbff" stroke-width="0.4" fill="none" opacity="0.8"/>'
    k += circle(5, 11.4, 0.5, '#e0fbff', None, extra='opacity="0.7"') + circle(10.6, 12.2, 0.35, '#e0fbff', None, extra='opacity="0.7"')
    k += rrect(3.8, 9.6, 8.4, 3.0, 0.4, '#16121c', None, extra='opacity="0.85"')                          # the label
    # a flat-top on the label, and a lightning bolt
    k += path('M5.2 12 L5.2 11 Q5.2 10.2 6 10.2 L6.6 10.2 L6.6 9.9 L8.6 9.9 L8.6 10.2 Q9.2 10.4 9.2 11 L9.2 12 Z', '#ffd447', None)
    k += path('M10.4 9.9 L9.7 11.3 L10.4 11.3 L9.9 12.5 L11.2 10.8 L10.5 10.8 L11 9.9 Z', '#ff3fa0', None)
    k += path('M1.8 5.2 Q1.8 4 3.2 4 L12.8 4 Q14.2 4 14.2 5.2 L14.2 6.4 Q14.2 7.2 13.2 7.2 L2.8 7.2 Q1.8 7.2 1.8 6.4 Z', 'url(#w-lid)')
    k += ''.join(line(f'M{x} 4.4 L{x} 6.8', '#a0a8b8', 0.25) for x in (4, 6, 8, 10, 12))
    return k

def gel_icon():
    return gel_pot()

def gel_held():                         # up by his shoulder, ready to lob
    return g(gel_pot(), -2.2, -6.4, 0.42, -12)

def gel_shot():                         # the pot, tumbling
    return g(gel_pot(), -2.4, -2.6, 0.32, 40)

def gel_splat():                        # stuck where it landed, fizzing
    blob = 'M-3 1 Q-3.4 -0.6 -1.8 -1 Q-1.4 -2.6 0.2 -2 Q1.6 -3 2.4 -1.4 Q3.8 -1.2 3.2 0.4 Q3.6 1.2 2.6 1.2 L-2.4 1.2 Q-3.2 1.4 -3 1 Z'
    return (path(blob, 'url(#w-gel)', sw=0.5) + circle(-0.8, -0.8, 0.5, '#e0fbff', None)
            + ''.join(circle(x, y, 0.35, '#b0f8ff', None) for x, y in ((-2.4, -2.8), (1, -4), (3, -2.8))))

def gel_boom():                         # and goes off
    star = 'M0 -6 L1.4 -2.2 L5.2 -3.4 L2.6 -0.4 L6 1.6 L2 1.8 L2.4 5.8 L0 2.8 L-2.4 5.8 L-2 1.8 L-6 1.6 L-2.6 -0.4 L-5.2 -3.4 L-1.4 -2.2 Z'
    return ('<circle cx="0" cy="0" r="7" fill="url(#w-boom)"/>' + path(star, '#ffe060', '#ff7a20', 0.5)
            + ''.join(circle(x, y, r, '#30b8f0', INK, 0.3) for x, y, r in ((-5, -4, 0.8), (5.6, -2, 0.6), (-4, 4.6, 0.6), (4.4, 4.4, 0.9))))

# ---- The Instant Camera: a flash that stops every robot on screen ----

def camera():
    k = path('M1.2 6 Q1.2 4.4 2.8 4.4 L13.2 4.4 Q14.8 4.4 14.8 6 L14.8 12.4 Q14.8 13.6 13.6 13.6 L2.4 13.6 Q1.2 13.6 1.2 12.4 Z', 'url(#w-ivory)')
    k += path('M3.6 4.4 L4.6 2.6 L11.4 2.6 L12.4 4.4 Z', 'url(#w-dark)', sw=0.5)            # the top
    k += rrect(2.2, 5.2, 3.4, 1.8, 0.3, '#fffbe0', sw=0.45)                                   # the flash
    k += ''.join(line(f'M{x} 5.4 L{x} 6.8', '#e0d8a0', 0.25) for x in (3, 3.8, 4.6))
    k += rrect(11, 5.2, 2.6, 1.6, 0.3, '#1a2440', sw=0.4)                                     # the viewfinder
    k += '<rect x="1.3" y="8.2" width="13.4" height="0.9" fill="url(#w-neon)"/>'               # our own stripe
    k += circle(8, 9.4, 3.2, 'url(#w-dark)', sw=0.5) + circle(8, 9.4, 2.2, 'url(#w-lens)', sw=0.4)
    k += circle(7.2, 8.6, 0.6, '#ffffff', None, extra='opacity="0.8"')
    k += rrect(3.4, 12.4, 9.2, 0.6, 0.3, INK, None)                                           # the slot
    k += circle(13.4, 11.8, 0.55, '#e0303a', sw=0.3)                                          # the button
    return k

def camera_icon():
    return camera()

def camera_held():                      # held up, lens to the robots
    return g(camera(), -2.6, -5.8, 0.5)

def camera_flash():                     # the flash itself
    rays = ''.join(line(f'M{2.4 * c:.2f} {2.4 * s:.2f} L{6.4 * c:.2f} {6.4 * s:.2f}', '#ffffff', 0.5, 'opacity="0.8"')
                   for c, s in ((1, 0), (0.707, 0.707), (0, 1), (-0.707, 0.707), (-1, 0), (-0.707, -0.707), (0, -1), (0.707, -0.707)))
    return '<circle cx="0" cy="0" r="7" fill="url(#w-flash)"/>' + rays

def camera_photo():                     # and the photo it spits out: a startled walker
    k = rrect(-3, -3.6, 6, 7.2, 0.3, '#fbf8f0', sw=0.45)
    k += '<rect x="-2.4" y="-3" width="4.8" height="4.6" fill="#2a2040"/>'
    k += rrect(-1.4, -1.6, 2.8, 2.2, 0.5, '#b8c2d0', None) + circle(0.4, -0.6, 0.5, '#ff2f45', None)
    k += line('M-1 0.6 L-1.4 1.6 M1 0.6 L1.4 1.6', '#b8c2d0', 0.35)
    return k

# ---- The Boombox: one big bass drop ----

def boombox():
    k = path('M4.6 4.6 Q4.6 2.2 8 2.2 Q11.4 2.2 11.4 4.6', 'none', INK, 1.3) + path('M4.6 4.6 Q4.6 2.2 8 2.2 Q11.4 2.2 11.4 4.6', 'none', '#b8c2d0', 0.6)
    k += rrect(0.6, 4.4, 14.8, 9.6, 1.2, 'url(#w-steel)')
    for cx in (4, 12):
        k += circle(cx, 9.6, 2.9, 'url(#w-cone)', sw=0.5) + circle(cx, 9.6, 0.9, '#5a5f70', sw=0.3)
        k += circle(cx - 0.8, 8.8, 0.4, '#ffffff', None, extra='opacity="0.6"')
    k += rrect(6.4, 7.6, 3.2, 2.6, 0.3, '#1e2028', sw=0.4)                                    # the tape
    k += circle(7.3, 8.9, 0.5, '#d8ccb4', None) + circle(8.7, 8.9, 0.5, '#d8ccb4', None)
    k += ''.join(rrect(6.4 + 0.9 * i, 11.2, 0.6, 0.6 + 0.4 * (i % 3), 0.1, c, None)
                 for i, c in enumerate(('#7aff50', '#7aff50', '#ffd447', '#ff3a4a')))
    k += rrect(1.6, 5.2, 12.8, 1.2, 0.3, '#1e2028', None) + '<rect x="2" y="5.5" width="5" height="0.6" fill="url(#w-neon)"/>'
    return k

def boombox_icon():
    return boombox()

def boombox_held():                     # carried by the handle
    return g(boombox(), -3, -1.2, 0.5)

def boombox_blast():                    # the drop, rolling out in a ring
    notes = ''.join(g(path('M0 0 L0 -2.2 L1.4 -2.6 L1.4 -0.6', 'none', '#ffd447', 0.4) + circle(-0.3, 0, 0.45, '#ffd447', None) + circle(1.1, -0.3, 0.45, '#ffd447', None), x, y)
                    for x, y in ((-6, -5), (5, -6.4), (6.4, 4)))
    return '<circle cx="0" cy="0" r="8" fill="url(#w-ring)"/>' + notes

WEAPONS = [   # name, icon, held, what it fires (each at 0 0)
    ('KEYTAR', keytar_icon, keytar_held, [keytar_shot]),
    ('ARC GLOVE', glove_icon, glove_held, [glove_shot]),
    ('DEBUGGER', debugger_icon, debugger_held, [debugger_shot]),
    ('HAIR GEL', gel_icon, gel_held, [gel_shot, gel_splat, gel_boom]),
    ('FLASH CAM', camera_icon, camera_held, [camera_flash, camera_photo]),
    ('BOOMBOX', boombox_icon, boombox_held, [boombox_blast]),
]

# ---- A battery: charge for every weapon but the Keytar ----

def battery():
    k = rrect(3, 4.4, 10, 9.8, 1.6, 'url(#w-dark)')
    k += rrect(6, 2.6, 4, 2.2, 0.6, 'url(#w-steel)', sw=0.5)
    k += '<rect x="3.6" y="6" width="8.8" height="1.2" fill="url(#w-neon)"/>'
    k += path('M8.8 7.8 L6.2 11.4 L8 11.4 L7.2 13.6 L10.2 9.8 L8.4 9.8 L9.2 7.8 Z', '#ffd447', INK, 0.35)
    k += '<path d="M4 5.4 L4 13.4" stroke="#ffffff" stroke-width="0.4" opacity="0.35"/>'
    return k

# ---- The pictures the game loads ----

POSES = ['stand', 'run1', 'run2', 'run3', 'run4', 'run5', 'run6', 'jump', 'duck']   # as the game numbers them
EMPTY = ''                                     # just his fist

def centred(name, r, body, dx=0, dy=0):
    """A picture centred on 0 0, so the game puts it where the shot is."""
    return svg(name, -r, -r, 2 * r, 2 * r, DEFS, g(body, dx, dy))

def pictures():
    out = []
    for k, held in enumerate([lambda: EMPTY] + [w[2] for w in WEAPONS]):
        for pose in POSES:
            out.append(lambda k=k, held=held, pose=pose: svg(f'rex-{pose}-{k}', 0, 0, 16, 24, REX_DEFS + DEFS, rex(pose, held())))
    for k, w in enumerate(WEAPONS):
        out.append(lambda k=k, w=w: svg(f'weapon-{k + 1}', 0, 0, 16, 16, DEFS, w[1]()))
    out.append(lambda: svg('battery', 0, 0, 16, 16, DEFS, battery()))
    out += [lambda: centred('wave', 4, keytar_shot(), -2.2),
            lambda: centred('beam', 5, debugger_shot(), -4),
            lambda: centred('gel-pot', 3, gel_shot(), 0.4, 0.6),
            lambda: centred('gel-splat', 5, gel_splat(), 0, 1),
            lambda: centred('gel-boom', 7, gel_boom()),
            lambda: centred('cam-flash', 7, camera_flash()),
            lambda: centred('photo', 4, camera_photo())]
    return out

PICTURES = pictures()

def sheet():
    """All six: the name, the pick-up, Rex holding it, and what it fires."""
    col, out = 60, []
    for i, (name, icon, held, fired) in enumerate(WEAPONS):
        x = 4 + i * col
        out.append(f'<rect x="{x - 2}" y="2" width="{col - 4}" height="144" rx="4" fill="#241c38"/>')
        out.append(f'<path d="{letters(name, x + col / 2 - 2, 7, 0.7, None, 0.12, True)}" fill="#ffd447"/>')
        out.append(g(icon(), x + 4, 18, 2.6))
        out.append(g(rex('stand', held()), x + 6, 66, 2.0))
        for j, f in enumerate(fired):
            out.append(g(f(), x + 10 + j * 17, 132, 1.3))
    body = '<rect x="0" y="0" width="360" height="150" fill="#120c22"/>' + ''.join(out)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 360 150">\n<defs>{"".join(REX_DEFS + DEFS)}</defs>\n{body}\n</svg>\n')

if __name__ == '__main__':
    open(sys.argv[1], 'w').write(sheet())
