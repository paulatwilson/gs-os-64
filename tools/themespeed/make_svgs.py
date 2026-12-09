#!/usr/bin/env python3
"""Write the Retro title bar as SVG pieces, matching draw_frame's numbers
(windowserver.c), for the theme speed test.

    tools/themespeed/make_svgs.py FOLDER
"""
import os, sys

BAR = 0x383848
DIM = 0x6a6a80
RED, GREEN, BLUE = 0xe03a3e, 0x61bb46, 0x009ddc
RAINBOW = [0x61bb46, 0xfdb827, 0xf5821f, 0xe03a3e, 0x963d97, 0x009ddc]

def tint(a, b):                       # as windowserver.c's tint()
    ch = lambda v, s: (v >> s) & 0xff
    return ((ch(a,16) + 3*ch(b,16))//4 << 16) | ((ch(a,8) + 3*ch(b,8))//4 << 8) | (ch(a,0) + 3*ch(b,0))//4

def hx(v): return '#%06x' % v

def svg(view, body):
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{view}">{body}</svg>\n'

BOXV = '-1 -1 16 16'                  # the 14-point box, with room for its ring

def ring(col, size=14):
    return (f'<rect x="0" y="0" width="{size}" height="{size}" rx="0.75" fill="none" '
            f'stroke="{hx(col)}" stroke-width="1.5"/>')

def fill(col):
    return f'<rect x="0" y="0" width="14" height="14" rx="1" fill="{hx(col)}"/>'

def pressed(col):
    f = tint(col, BAR)
    return tint(col, tint(col, f))

pieces = {}
for name, col in (('close', RED), ('full', BLUE), ('zoom', GREEN)):
    for state in ('normal', 'pressed', 'back'):
        c = DIM if state == 'back' else col
        body = ''
        if state != 'back':
            body += fill(pressed(col) if state == 'pressed' else tint(col, BAR))
        body += ring(c)
        if name == 'full':
            body += f'<rect x="3" y="3" width="8" height="8" rx="0.5" fill="{hx(c)}"/>'
        if name == 'zoom':
            body += ring(c, 8)
        pieces[f'{name}-{state}'] = svg(BOXV, body)

pieces['bar-left'] = svg('0 0 8 28', f'<path d="M0 8A8 8 0 0 1 8 0V28H0Z" fill="{hx(BAR)}"/>')
pieces['bar-right'] = svg('0 0 8 28', f'<path d="M0 0A8 8 0 0 1 8 8V28H0Z" fill="{hx(BAR)}"/>')
pieces['bar-plain'] = svg('0 0 32 28', f'<rect width="32" height="28" fill="{hx(BAR)}"/>')
stripes = ''.join(f'<rect x="0" y="{6 + i*3.5}" width="32" height="1.5" fill="{hx(c)}"/>'
                  for i, c in enumerate(RAINBOW))
pieces['bar-stripes'] = svg('0 0 32 28', f'<rect width="32" height="28" fill="{hx(BAR)}"/>{stripes}')

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
for k, v in pieces.items():
    open(os.path.join(out, k + '.svg'), 'w').write(v)
print(len(pieces), 'pieces')
