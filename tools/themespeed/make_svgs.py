#!/usr/bin/env python3
"""Write the four title bars (Retro, Soft, Keys, Bare) as SVG pieces for
the theme speed test. Retro matches draw_frame's numbers (windowserver.c);
the others follow docs/appearance/appearance-designs.html, board G.

    tools/themespeed/make_svgs.py FOLDER [HEADER.h]

Each style goes in FOLDER/<style>/. With HEADER.h, the pieces are also
written as C strings for the GS/OS test (themetest.c).
"""
import os, sys

DIM, GREY = 0x6a6a80, 0x8a8a96
RAINBOW = [0x61bb46, 0xfdb827, 0xf5821f, 0xe03a3e, 0x963d97, 0x009ddc]

def tint(a, b):                       # as windowserver.c's tint(): a a quarter over b
    ch = lambda v, s: (v >> s) & 0xff
    return ((ch(a,16) + 3*ch(b,16))//4 << 16) | ((ch(a,8) + 3*ch(b,8))//4 << 8) | (ch(a,0) + 3*ch(b,0))//4

def hx(v): return '#%06x' % v
def svg(view, body): return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{view}">{body}</svg>\n'
def stroke_rect(x, y, w, h, rx, col, width=1.5):
    return (f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="none" '
            f'stroke="{hx(col)}" stroke-width="{width}"/>')
def fill_rect(x, y, w, h, rx, col):
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{hx(col)}"/>'

def bar(colour, stripes):
    p = {
        'bar-left': svg('0 0 8 28', f'<path d="M0 8A8 8 0 0 1 8 0V28H0Z" fill="{hx(colour)}"/>'),
        'bar-right': svg('0 0 8 28', f'<path d="M0 0A8 8 0 0 1 8 8V28H0Z" fill="{hx(colour)}"/>'),
        'bar-plain': svg('0 0 32 28', fill_rect(0, 0, 32, 28, 0, colour)),
    }
    s = ''.join(fill_rect(0, 6 + i * 3.5, 32, 1.5, 0, c) for i, c in enumerate(RAINBOW)) if stripes else ''
    p['bar-stripes'] = svg('0 0 32 28', fill_rect(0, 0, 32, 28, 0, colour) + s)
    return p

RED, GREEN, BLUE = 0xe03a3e, 0x61bb46, 0x009ddc

def ringed(name, state, bar_colour, radius, tints):
    """Retro and Soft: a coloured ring, a pale tint inside, the symbol."""
    col = {'close': RED, 'full': BLUE, 'zoom': GREEN}[name]
    c = DIM if state == 'back' else col
    body = ''
    if state != 'back':
        t = tints[name] if tints else tint(col, bar_colour)
        body += fill_rect(0, 0, 14, 14, max(radius - 0.5, 1), tint(col, tint(col, t)) if state == 'pressed' else t)
    body += stroke_rect(0, 0, 14, 14, radius - 0.75 if radius > 1.5 else 0.75, c)
    if name == 'full':
        body += fill_rect(3, 3, 8, 8, 0.5, c) if radius <= 1.5 else fill_rect(4, 4, 6, 6, 1.5, c)
    if name == 'zoom':
        body += stroke_rect(0, 0, 8, 8, 0.75, c) if radius <= 1.5 else \
            f'<path d="M0.75 7.75H5.75Q7.75 7.75 7.75 5.75V0.75" fill="none" stroke="{hx(c)}" stroke-width="1.5"/>'
    return svg('-1 -1 16 16', body)

def keycap(name, state):
    """Keys: a grey keycap with a hard edge underneath; the symbol carries the colour."""
    col = {'close': 0xff6b6e, 'full': 0x35b8f0, 'zoom': 0x7fd466}[name]
    c = GREY if state == 'back' else col
    down = 2 if state == 'pressed' else 0          # pressed: pushed down onto its edge
    body = '' if down else fill_rect(0, 2, 20, 14, 4, 0x14141a)
    body += fill_rect(0, down, 20, 14, 4, 0x4a4a5e)
    if name == 'close':
        body += stroke_rect(6.75, 3.75 + down, 6.5, 6.5, 0.75, c)
    elif name == 'full':
        body += fill_rect(6, 3 + down, 8, 8, 1.5, c)
    else:
        body += stroke_rect(6.25, 3.25 + down, 7.5, 7.5, 0.75, c)
        body += f'<path d="M7 {7.75 + down}H10.75V{4 + down}" fill="none" stroke="{hx(c)}" stroke-width="1.5"/>'
    return svg('0 0 20 16', body)

def bare(name, state):
    """Bare: no box; the symbol is the button."""
    col = {'close': 0xf0595d, 'full': BLUE, 'zoom': GREEN}[name]
    c = DIM if state == 'back' else col
    body = fill_rect(0, 0, 14, 14, 3, 0x3a3a48) if state == 'pressed' else ''
    if name == 'close':
        body += stroke_rect(3, 3, 8, 8, 2, c, 2)
    elif name == 'full':
        body += fill_rect(2, 2, 10, 10, 3, c)
    else:
        body += stroke_rect(3, 3, 8, 8, 2, c, 2) + fill_rect(4, 4, 4, 4, 0, c)
    return svg('0 0 14 14', body)

STATES = ('normal', 'pressed', 'back')
BOXES = ('close', 'full', 'zoom')
ORDER = ['bar-left', 'bar-right', 'bar-plain', 'bar-stripes'] + [f'{b}-{s}' for b in BOXES for s in STATES]

def style(kind):
    if kind == 'retro':
        p = bar(0x383848, True)
        for b in BOXES:
            for s in STATES:
                p[f'{b}-{s}'] = ringed(b, s, 0x383848, 1.5, None)
    elif kind == 'soft':
        p = bar(0x2c2c38, False)
        tints = {'close': 0x5a2f3a, 'full': 0x214a63, 'zoom': 0x3b5244}
        for b in BOXES:
            for s in STATES:
                p[f'{b}-{s}'] = ringed(b, s, 0x2c2c38, 4, tints)
    elif kind == 'keys':
        p = bar(0x2c2c38, False)
        for b in BOXES:
            for s in STATES:
                p[f'{b}-{s}'] = keycap(b, s)
    else:
        p = bar(0x2c2c38, False)
        for b in BOXES:
            for s in STATES:
                p[f'{b}-{s}'] = bare(b, s)
    return p

STYLES = ('retro', 'soft', 'keys', 'bare')
out = sys.argv[1]
header = []
for k in STYLES:
    p = style(k)
    os.makedirs(os.path.join(out, k), exist_ok=True)
    for name in ORDER:
        open(os.path.join(out, k, name + '.svg'), 'w').write(p[name])
    header.append(f'static const char *const {k}_svg[] = {{\n' +
                  ''.join('    "' + p[n].strip().replace('"', '\\"') + '",\n' for n in ORDER) + '};\n')
if len(sys.argv) > 2:
    open(sys.argv[2], 'w').write('/* Made by tools/themespeed/make_svgs.py: the pieces, in harness order. */\n'
                                 + '\n'.join(header))
print(len(STYLES), 'styles,', len(ORDER), 'pieces each')
