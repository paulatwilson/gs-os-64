#!/usr/bin/env python3
"""Tests for Ink's SVG gradients, and for stretched pictures: each SVG is drawn by svgpng (GS/OS's own
Ink, built for this machine), then colours are measured at points where
the SVG standard says what they must be.

    tools/svgtest/run.py SVGPNG-PROGRAM [PICTURES-FOLDER]
"""
import os, subprocess, sys, tempfile, zlib, struct

def read_png(path):
    d = open(path, 'rb').read()
    pos, idat, w = 8, b'', 0
    while pos < len(d):
        n = struct.unpack('>I', d[pos:pos + 4])[0]
        t = d[pos + 4:pos + 8]
        if t == b'IHDR':
            w, h = struct.unpack('>II', d[pos + 8:pos + 16])
        if t == b'IDAT':
            idat += d[pos + 8:pos + 8 + n]
        pos += 12 + n
    raw = zlib.decompress(idat)
    row = w * 3 + 1
    return lambda x, y: tuple(raw[y * row + 1 + x * 3:y * row + 4 + x * 3])

def svg(body, defs=''):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" '
            f'viewBox="0 0 200 200"><defs>{defs}</defs>{body}</svg>')

def grey(t):
    v = round(255 * t)
    return (v, v, v)

BW = '<stop offset="0" stop-color="#000"/><stop offset="1" stop-color="#fff"/>'
FULL = '<rect width="200" height="200" fill="url(#g)"/>'

# name: (svg, [(x, y, expected rgb)]) ; a string instead of a list: the reason it must be refused
TESTS = {
    'linear across a box': (svg(FULL, f'<linearGradient id="g">{BW}</linearGradient>'),
        [(0, 50, grey(0.5 / 200)), (100, 50, grey(100.5 / 200)), (199, 150, grey(199.5 / 200))]),
    'linear in picture units, %, padded ends': (svg(FULL,
        f'<linearGradient id="g" gradientUnits="userSpaceOnUse" x1="25%" x2="75%">{BW}</linearGradient>'),
        [(10, 10, grey(0)), (100, 10, grey(50.5 / 100)), (190, 10, grey(1))]),
    'down, repeating': (svg(FULL,
        f'<linearGradient id="g" x2="0" y2="0.25" spreadMethod="repeat">{BW}</linearGradient>'),
        [(5, 0, grey(0.5 / 50)), (5, 75, grey(25.5 / 50)), (5, 149, grey(49.5 / 50))]),
    'down, reflecting': (svg(FULL,
        f'<linearGradient id="g" x2="0" y2="0.25" spreadMethod="reflect">{BW}</linearGradient>'),
        [(5, 25, grey(25.5 / 50)), (5, 50, grey(49.5 / 50)), (5, 99, grey(0.5 / 50))]),
    'three stops': (svg(FULL, '<linearGradient id="g"><stop offset="0" stop-color="red"/>'
        '<stop offset="50%" stop-color="#00ff00"/><stop offset="1" stop-color="blue"/></linearGradient>'),
        [(0, 9, (254, 1, 0)), (100, 9, (1, 254, 0)), (199, 9, (0, 1, 254))]),
    'fading to clear over white': (svg(FULL, '<linearGradient id="g"><stop offset="0" stop-color="#f00"/>'
        '<stop offset="1" stop-color="#f00" stop-opacity="0"/></linearGradient>'),
        [(0, 9, (255, 1, 1)), (100, 9, (255, 127, 127)), (199, 9, (255, 254, 254))]),
    'stops in style=': (svg(FULL, '<linearGradient id="g"><stop offset="0" style="stop-color:#000"/>'
        '<stop offset="1" style="stop-color: #ffffff ; stop-opacity:1"/></linearGradient>'),
        [(100, 50, grey(100.5 / 200))]),
    'radial: middle and edge': (svg(FULL, f'<radialGradient id="g">{BW}</radialGradient>'),
        [(100, 100, grey(0.7 / 100)), (150, 100, grey(50.5 / 100)), (5, 5, grey(1))]),
    'radial with a focal point': (svg(FULL, f'<radialGradient id="g" fx="0.25" fy="0.5">{BW}</radialGradient>'),
        [(50, 100, grey(0.5 / 100)), (199, 100, grey(1)), (1, 100, grey(48.5 / 50))]),
    'gradientTransform': (svg(FULL,
        f'<linearGradient id="g" gradientTransform="rotate(90 0.5 0.5)">{BW}</linearGradient>'),
        [(10, 0, grey(0.5 / 200)), (10, 100, grey(100.5 / 200)), (190, 199, grey(199.5 / 200))]),
    'href borrows the stops': (svg(FULL, f'<linearGradient id="s">{BW}</linearGradient>'
        '<linearGradient id="g" xlink:href="#s" x2="0" y2="1"/>'),
        [(10, 100, grey(100.5 / 200)), (190, 199, grey(199.5 / 200))]),
    'its own stops win over borrowed ones': (svg(FULL, f'<linearGradient id="s">{BW}</linearGradient>'
        '<linearGradient id="g" href="#s"><stop offset="0" stop-color="red"/><stop offset="1" stop-color="red"/>'
        '</linearGradient>'), [(100, 100, (255, 0, 0))]),
    'the box of a moved shape': (svg('<rect x="0" y="0" width="50" height="100" fill="url(#g)" transform="scale(4 2)"/>',
        f'<linearGradient id="g">{BW}</linearGradient>'), [(100, 100, grey(100.5 / 200))]),
    'only a box part of the picture': (svg('<rect x="100" y="0" width="100" height="200" fill="url(#g)"/>',
        f'<linearGradient id="g">{BW}</linearGradient>'), [(50, 50, (255, 255, 255)), (150, 50, grey(50.5 / 100))]),
    'a line drawn with a gradient': (svg('<path d="M0 100 H200" stroke="url(#g)" stroke-width="40" fill="none"/>',
        f'<linearGradient id="g" gradientUnits="userSpaceOnUse" x2="200">{BW}</linearGradient>'),
        [(100, 100, grey(100.5 / 200)), (100, 10, (255, 255, 255))]),
    'half see-through': (svg('<rect width="200" height="200" fill="url(#g)" fill-opacity="0.5"/>',
        '<linearGradient id="g"><stop offset="0" stop-color="#000"/><stop offset="1" stop-color="#000"/></linearGradient>'),
        [(100, 100, (127, 127, 127))]),
    'no length: the last colour': (svg(FULL, '<linearGradient id="g" x2="0"><stop offset="0" stop-color="red"/>'
        '<stop offset="1" stop-color="blue"/></linearGradient>'), [(100, 100, (0, 0, 255))]),
    'no stops: nothing': (svg(FULL, '<linearGradient id="g"/>'), [(100, 100, (255, 255, 255))]),
    'a missing gradient': (svg('<rect width="9" height="9" fill="url(#nope)"/>'),
        'uses a gradient before it\'s defined'),
    'a gradient used before it\'s defined': ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 9 9">'
        '<rect width="9" height="9" fill="url(#g)"/><linearGradient id="g">' + BW + '</linearGradient></svg>',
        'uses a gradient before it\'s defined'),
    'a pattern': (svg('<rect width="9" height="9" fill="url(#p)"/>', '<pattern id="p"/>'),
        'patterns, filters, masks'),
    'a gradient as a stop colour': (svg(FULL, '<linearGradient id="g"><stop offset="0" stop-color="url(#x)"/>'
        '</linearGradient>'), 'only a colour will do'),
    'too many stops': (svg(FULL, '<linearGradient id="g">' + '<stop offset="0"/>' * 17 + '</linearGradient>'),
        'too many stops'),
}

# Stretched pictures (ink_draw_picture_stretched): name: (svg, svgpng's
# size and edges, [(x, y, expected rgb)]).
BLACK, WHITE = (0, 0, 0), (255, 255, 255)
BAR = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 28">'
       '<path d="M0 8A8 8 0 0 1 8 0H16A8 8 0 0 1 24 8V28H0Z"/></svg>')
CROSS = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 20 20">'
         '<path d="M0 10H20M10 0V20" stroke="#000" stroke-width="2" fill="none"/></svg>')
STRETCH = {
    'a bar: round corners keep their size': (BAR, ['-w', '200', '-h', '28', '-e', '8,0,8,0'],
        [(100, 1, BLACK), (2, 3, BLACK), (0, 0, WHITE), (197, 3, BLACK), (199, 0, WHITE), (5, 27, BLACK)]),
    'lines keep their width': (CROSS, ['-w', '200', '-h', '100', '-e', '0,0,0,0'],
        [(150, 47, WHITE), (150, 49, BLACK), (150, 50, BLACK), (150, 52, WHITE),
         (99, 20, BLACK), (100, 20, BLACK), (97, 20, WHITE), (102, 20, WHITE)]),
    'a box too small for the edges': (BAR, ['-w', '8', '-h', '28', '-e', '8,0,8,0'],
        [(4, 27, BLACK), (0, 0, WHITE)]),
    'a gradient in the middle': ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 30 10">'
        f'<defs><linearGradient id="g">{BW}</linearGradient></defs>'
        '<rect x="10" width="10" height="10" fill="url(#g)"/></svg>', ['-w', '200', '-h', '10', '-e', '10,0,10,0'],
        [(10, 5, grey(0.5 / 180)), (100, 5, grey(90.5 / 180)), (189, 5, grey(179.5 / 180)), (5, 5, WHITE)]),
}

def main():
    prog = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp()
    os.makedirs(out, exist_ok=True)
    failed = 0
    for i, (name, (text, want)) in enumerate(TESTS.items()):
        src, png = f'{out}/t{i:02d}.svg', f'{out}/t{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200', src, png], capture_output=True, text=True)
        if isinstance(want, str):
            if r.returncode != 1 or want not in r.stdout:
                print(f'FAIL {name}: should be refused ({want}); got {r.returncode} {r.stdout.strip()}{r.stderr.strip()}')
                failed += 1
            continue
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            failed += 1
            continue
        px = read_png(png)
        for x, y, rgb in want:
            got = px(x, y)
            if max(abs(a - b) for a, b in zip(got, rgb)) > 2:
                print(f'FAIL {name}: at {x},{y} {got}, not {rgb}')
                failed += 1
    print(f'{len(TESTS)} gradient tests: ' + ('ok' if not failed else f'{failed} FAILED'))
    stretch_failed = 0
    for i, (name, (text, args, want)) in enumerate(STRETCH.items()):
        src, png = f'{out}/s{i:02d}.svg', f'{out}/s{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog] + args + [src, png], capture_output=True, text=True)
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            stretch_failed += 1
            continue
        px = read_png(png)
        for x, y, rgb in want:
            got = px(x, y)
            if max(abs(a - b) for a, b in zip(got, rgb)) > 2:
                print(f'FAIL {name}: at {x},{y} {got}, not {rgb}')
                stretch_failed += 1
    print(f'{len(STRETCH)} stretch tests: ' + ('ok' if not stretch_failed else f'{stretch_failed} FAILED'))
    return 1 if failed or stretch_failed else 0

sys.exit(main())
