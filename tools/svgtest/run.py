#!/usr/bin/env python3
"""Tests for Ink's SVG reader: gradients, colours, <use> and <symbol>,
<style> sheets, dashed lines, text, fill rules, filters (blur), and
stretched pictures. Each SVG is
drawn by svgpng (GS/OS's own Ink, built for this machine), then colours
are measured at points where the SVG standard says what they must be.

    tools/svgtest/run.py SVGPNG-PROGRAM [PICTURES-FOLDER]

From the top of the source tree, after make (text needs build/fonts):

    I="-Iuserland/include -Icommon/include"
    cc -O1 $I tools/svgpng.c userland/ink/{ink,svg,font,fontcheck,look}.c -lz -lm -o /tmp/svgpng
    tools/svgtest/run.py /tmp/svgpng
"""
import os, subprocess, sys, tempfile, zlib, struct

def read_size(path):
    d = open(path, 'rb').read()
    return struct.unpack('>II', d[16:24])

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

# Colours, each filling the picture over white: name: (fill, attributes,
# expected rgb), or a string: the reason it must be refused.
def filled(fill, attrs='', group=''):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 200 200"><g {group}>'
            f'<rect width="200" height="200" fill="{fill}" {attrs}/></g></svg>')
COLOURS = {
    'rgba()': (filled('rgba(255,0,0,0.5)'), (255, 127, 127)),
    'rgb() with spaces and a / alpha': (filled('rgb(255 0 0 / 50%)'), (255, 127, 127)),
    'rgb() in percentages': (filled('rgb(0%, 100%, 0%)'), (0, 255, 0)),
    '#rgba': (filled('#f008'), (255, 119, 119)),
    '#rrggbbaa': (filled('#ff000080'), (255, 127, 127)),
    'hsl()': (filled('hsl(120, 100%, 50%)'), (0, 255, 0)),
    'hsl() with deg and spaces': (filled('hsl(240deg 100% 25%)'), (0, 0, 128)),
    'hsla()': (filled('hsla(0, 100%, 50%, 0.5)'), (255, 127, 127)),
    'hsl() a turn round': (filled('hsl(480, 100%, 50%)'), (0, 255, 0)),
    'currentColor': (filled('currentColor', 'color="blue"'), (0, 0, 255)),
    'currentColor from a group': (filled('currentColor', '', 'color="#0f0"'), (0, 255, 0)),
    'a CSS name': (filled('lightgoldenrodyellow'), (0xfa, 0xfa, 0xd2)),
    'a CSS name, any case': (filled('RebeccaPurple'), (0x66, 0x33, 0x99)),
    'transparent': (filled('transparent'), (255, 255, 255)),
    'rgb() too short': (filled('rgb(1, 2)'), "has a colour that isn't one"),
    'an unknown name': (filled('glitter'), "has a colour GS/OS doesn't know"),
    'a bad #': (filled('#12345'), "has a colour that isn't one"),
}

# <use> and <symbol>: name: (svg body, [(x, y, rgb)]), or a string: the
# reason it must be refused.
def pic(body): return f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="0 0 200 200">{body}</svg>'
RED, BLACK, WHITE = (255, 0, 0), (0, 0, 0), (255, 255, 255)
BOMB = '<rect id="b0" width="1" height="1"/>' + ''.join(
    f'<g id="b{i}">' + f'<use href="#b{i - 1}"/>' * 10 + '</g>' for i in range(1, 7))
USES = {
    'a use moved by x and y': (pic('<defs><rect id="r" width="50" height="50"/></defs><use href="#r" x="100" y="100"/>'),
        [(125, 125, BLACK), (25, 25, WHITE)]),
    'xlink:href': (pic('<defs><rect id="r" width="50" height="50"/></defs><use xlink:href="#r" x="100"/>'),
        [(125, 25, BLACK)]),
    'the use\'s fill passed down': (pic('<defs><rect id="r" width="50" height="50"/></defs><use href="#r" fill="red"/>'),
        [(25, 25, RED)]),
    'the shape\'s own fill wins': (pic('<defs><rect id="r" width="50" height="50" fill="#000"/></defs>'
        '<use href="#r" fill="red"/>'), [(25, 25, BLACK)]),
    'a shape drawn, then used again': (pic('<rect id="r" width="50" height="50"/><use href="#r" transform="translate(100 0)"/>'),
        [(25, 25, BLACK), (125, 25, BLACK), (75, 25, WHITE)]),
    'a group used': (pic('<g id="g"><rect width="20" height="20"/><rect x="30" width="20" height="20"/></g>'
        '<use href="#g" y="100"/>'), [(10, 110, BLACK), (40, 110, BLACK), (25, 110, WHITE)]),
    'a symbol fitted into the use': (pic('<symbol id="s" viewBox="0 0 10 10"><rect width="10" height="10"/></symbol>'
        '<use href="#s" x="50" y="50" width="100" height="100"/>'),
        [(100, 100, BLACK), (55, 55, BLACK), (40, 40, WHITE), (160, 160, WHITE), (5, 5, WHITE)]),
    'a symbol kept in shape': (pic('<symbol id="s" viewBox="0 0 10 20"><rect width="10" height="20"/></symbol>'
        '<use href="#s" width="200" height="100"/>'), [(100, 50, BLACK), (60, 50, WHITE), (140, 50, WHITE)]),
    'a symbol, not used': (pic('<symbol id="s"><rect width="200" height="200"/></symbol>'), [(100, 100, WHITE)]),
    'a use before its shape': (pic('<use href="#r"/><rect id="r" width="9" height="9"/>'), 'before it\'s defined'),
    'a use inside what it uses': (pic('<g id="a"><rect width="9" height="9"/><use href="#a"/></g>'), 'inside itself'),
    'a use that names nothing': (pic('<use href="r"/>'), "doesn't name a shape"),
    'too many uses inside uses': (pic(BOMB), 'is too detailed'),
    'a picture inside a picture, moved to its box': (pic('<svg x="100" y="100" width="50" height="50" overflow="visible">'
        '<rect width="50" height="50"/></svg>'), [(125, 125, BLACK), (25, 25, WHITE), (160, 125, WHITE)]),
    'a picture inside spilling past its box': (pic('<svg x="100" y="100" width="50" height="50" overflow="visible">'
        '<rect width="80" height="50"/></svg>'), [(170, 125, BLACK)]),
    'a picture inside with its own viewBox': (pic('<svg x="50" y="50" width="100" height="100" viewBox="0 0 10 10" '
        'overflow="visible"><rect width="10" height="10"/></svg>'), [(100, 100, BLACK), (55, 55, BLACK), (40, 40, WHITE), (160, 160, WHITE)]),
    'overflow set in style=""': (pic('<svg x="100" width="50" height="50" style="overflow: visible">'
        '<rect width="50" height="50"/></svg>'), [(125, 25, BLACK), (25, 25, WHITE)]),
    'pictures inside pictures add up': (pic('<svg x="50" y="50" width="100" height="100" overflow="visible">'
        '<svg x="50" y="50" width="50" height="50" overflow="visible"><rect width="50" height="50"/></svg></svg>'),
        [(125, 125, BLACK), (75, 75, WHITE)]),
    'a picture inside, its fill passed down': (pic('<g fill="red"><svg x="100" width="50" height="50" overflow="visible">'
        '<rect width="50" height="50"/></svg></g>'), [(125, 25, RED)]),
    'a picture inside, cut off at its box': (pic('<svg x="100" width="50" height="50"><rect width="80" height="50"/></svg>'),
        'cut off at its box'),
}

# <style> sheets: name: (svg body, [(x, y, rgb)]), or the reason refused.
BLUE, GREEN = (0, 0, 255), (0, 128, 0)
def sheet(css, body): return pic(f'<style>{css}</style>{body}')
BOX = '<rect class="a" id="x" width="200" height="200"/>'
SHEETS = {
    'a class': (sheet('.a{fill:red}', BOX), [(100, 100, RED)]),
    'a tag': (sheet('rect { fill: red; }', BOX), [(100, 100, RED)]),
    'tag and class together': (sheet('rect.a{fill:red} circle.a{fill:blue}', BOX), [(100, 100, RED)]),
    'an id beats a class': (sheet('#x{fill:blue} .a{fill:red}', BOX), [(100, 100, BLUE)]),
    'the later of two equal rules': (sheet('.a{fill:blue} .a{fill:red}', BOX), [(100, 100, RED)]),
    'a sheet beats an attribute': (sheet('.a{fill:red}', '<rect class="a" fill="green" width="200" height="200"/>'),
        [(100, 100, RED)]),
    'style="" beats a sheet': (sheet('.a{fill:red}', '<rect class="a" style="fill:green" width="200" height="200"/>'),
        [(100, 100, GREEN)]),
    'style="" beats an attribute, whatever the order': (pic('<rect style="fill:green" fill="red" width="200" height="200"/>'),
        [(100, 100, GREEN)]),
    'one of several classes': (sheet('.b{fill:red}', '<rect class="a  b" width="200" height="200"/>'), [(100, 100, RED)]),
    'commas': (sheet('.q, .a , .z{fill:red}', BOX), [(100, 100, RED)]),
    'inside': (sheet('g.box rect{fill:red}', '<g class="box"><g><rect width="100" height="200"/></g></g>'
        '<rect x="100" width="100" height="200"/>'), [(50, 100, RED), (150, 100, BLACK)]),
    'directly inside': (sheet('g.box > rect{fill:red}', '<g class="box"><rect width="100" height="200"/>'
        '<g><rect x="100" width="100" height="200"/></g></g>'), [(50, 100, RED), (150, 100, BLACK)]),
    'a sheet at the end of the file': (pic(BOX + '<style>.a{fill:red}</style>'), [(100, 100, RED)]),
    'CDATA and comments': (sheet('<![CDATA[ /* hello */ .a { fill: red } ]]>', BOX), [(100, 100, RED)]),
    '!important': (sheet('.a{fill:red !important}', BOX), [(100, 100, RED)]),
    'currentColor from a sheet': (sheet('.a{color:red; fill:currentColor}', BOX), [(100, 100, RED)]),
    'a gradient stop styled': (sheet('.s1{stop-color:red} .s2{stop-color:red}',
        '<linearGradient id="g"><stop class="s1" offset="0"/><stop class="s2" offset="1"/></linearGradient>'
        '<rect width="200" height="200" fill="url(#g)"/>'), [(100, 100, RED)]),
    ':hover never shows': (sheet('.a:hover{fill:red}', BOX), [(100, 100, BLACK)]),
    'animation skipped': (sheet('@keyframes spin{to{transform:rotate(1turn)}} '
        '@media (prefers-reduced-motion:no-preference){.a{animation:spin 1s}} .a{fill:red}', BOX), [(100, 100, RED)]),
    'other @-rules': (sheet('@import url(x.css); .a{fill:red}', BOX), '@-rules'),
    'a + b': (sheet('.a + .b{fill:red}', BOX), "can't read"),
    '[attributes]': (sheet('rect[x]{fill:red}', BOX), "can't read"),
    ':first-child': (sheet('rect:first-child{fill:red}', BOX), "can't read"),
    'a sheet that\'s cut short': (sheet('.a{fill:red', BOX), "can't read"),
}

# Dashed lines: name: (svg body, svgpng's extra arguments, [(x, y, rgb)]),
# or the reason refused.
def dash(attrs, d='M0 100H200', width=10):
    return pic(f'<path d="{d}" stroke="#000" stroke-width="{width}" fill="none" {attrs}/>')
DASHES = {
    'dash and gap': (dash('stroke-dasharray="20 20"'), [], [(10, 100, BLACK), (30, 100, WHITE), (50, 100, BLACK)]),
    'commas': (dash('stroke-dasharray="20,20"'), [], [(10, 100, BLACK), (30, 100, WHITE)]),
    'an odd list said twice': (dash('stroke-dasharray="20"'), [], [(10, 100, BLACK), (30, 100, WHITE), (50, 100, BLACK)]),
    'an offset': (dash('stroke-dasharray="20 20" stroke-dashoffset="20"'), [], [(10, 100, WHITE), (30, 100, BLACK)]),
    'a negative offset': (dash('stroke-dasharray="20 20" stroke-dashoffset="-10"'), [], [(5, 100, WHITE), (15, 100, BLACK)]),
    'round dots from 0-long dashes': (dash('stroke-dasharray="0 20" stroke-linecap="round"'), [],
        [(40, 100, BLACK), (50, 100, WHITE), (60, 100, BLACK)]),
    'in a sheet': (pic('<style>.d{stroke-dasharray:20 20}</style><path class="d" d="M0 100H200" stroke="#000" '
        'stroke-width="10"/>'), [], [(10, 100, BLACK), (30, 100, WHITE)]),
    'round a corner': (dash('stroke-dasharray="150 1000"', 'M0 100H100V200'), [],
        [(50, 100, BLACK), (100, 140, BLACK), (100, 160, WHITE)]),
    'each outline starts again': (dash('stroke-dasharray="20 20"', 'M0 50H200M10 150H200'), [],
        [(15, 50, BLACK), (25, 50, WHITE), (25, 150, BLACK), (35, 150, WHITE)]),
    'scaled with the picture': (dash('stroke-dasharray="20 20" transform="scale(0.5)"', 'M0 100H400', 10), [],
        [(5, 50, BLACK), (15, 50, WHITE), (25, 50, BLACK)]),
    'stretched: dashes keep their size': ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 20 20">'
        '<path d="M0 10H20" stroke="#000" stroke-width="2" stroke-dasharray="2 2"/></svg>',
        ['-h', '100', '-e', '0,0,0,0'], [(1, 50, BLACK), (3, 50, WHITE), (5, 50, BLACK)]),
    'none': (dash('stroke-dasharray="none"'), [], [(30, 100, BLACK)]),
    'all 0: solid': (dash('stroke-dasharray="0 0"'), [], [(30, 100, BLACK)]),
    'so many dashes it\'s drawn solid': (dash('stroke-dasharray="0.00001"'), [], [(30, 100, BLACK)]),
    'percentages': (dash('stroke-dasharray="10%"'), [], 'percentages'),
    'a negative length': (dash('stroke-dasharray="10 -5"'), [], "can't read"),
}

# Text: name: (svg body, a check given the picture, its width and height,
# which returns what's wrong or None), or the reason it must be refused.
def ink_box(px, w, h, colour=None):
    """Where the dots that aren't white are (or are near `colour`)."""
    xs, ys = [], []
    for y in range(h):
        for x in range(w):
            c = px(x, y)
            near = max(abs(a - b) for a, b in zip(c, colour)) < 60 if colour else min(c) < 128
            if near:
                xs.append(x); ys.append(y)
    return (min(xs), min(ys), max(xs), max(ys)) if xs else None

def box_check(left=None, right=None, middle=None, top=None, bottom=None, colour=None, slack=3):
    def check(px, w, h):
        b = ink_box(px, w, h, colour)
        if not b:
            return 'nothing drawn'
        x0, y0, x1, y1 = b
        for name, want, got in (('left', left, x0), ('right', right, x1), ('middle', middle, (x0 + x1) / 2),
                                ('top', top, y0), ('bottom', bottom, y1)):
            if want is not None and abs(got - want) > slack:
                return f'{name} at {got}, not {want} (box {b})'
        return None
    return check

def same_as(other):
    def check(px, w, h, other=other):
        return ('same', other)
    return check

T = lambda body: pic(f'<g font-size="40">{body}</g>')
TEXTS = {
    'text starts at x': (T('<text x="20" y="100">Ink</text>'), box_check(left=20, bottom=100, slack=4)),
    'middle': (T('<text x="100" y="100" text-anchor="middle">Middle</text>'), box_check(middle=100)),
    'end': (T('<text x="180" y="100" text-anchor="end">End</text>'), box_check(right=177, slack=4)),
    'a whole line, tspans and all, anchored': (T('<text x="100" y="100" text-anchor="middle">a<tspan>bc</tspan>'
        '<tspan font-size="20">def</tspan></text>'), box_check(middle=100)),
    'a tspan in its own colour': (T('<text x="10" y="100">ab<tspan fill="red">cd</tspan></text>'),
        box_check(colour=(255, 0, 0), left=60, slack=25)),
    'dominant-baseline middle': (T('<text x="10" y="100" dominant-baseline="middle">x</text>'),
        box_check(middle=None, top=92, bottom=108, slack=8)),
    'a clip made of text': (pic('<clipPath id="c"><text x="10" y="150" font-size="150">I</text></clipPath>'
        '<rect width="200" height="200" fill="red" clip-path="url(#c)"/>'), box_check(colour=(255, 0, 0), left=10, slack=40)),
    'text through a <use>': (T('<defs><text id="t" x="0" y="0">Hi</text></defs><use href="#t" x="50" y="100"/>'),
        box_check(left=50, bottom=100, slack=6)),
    'moved by a transform': (T('<text transform="translate(60 120)">Hi</text>'), box_check(left=60, bottom=120, slack=6)),
    '&amp; and &#38; the same': (T('<text x="10" y="100">a&amp;b</text>'), ('same', T('<text x="10" y="100">a&#38;b</text>'))),
    'runs of spaces become one': (T('<text x="10" y="100">a  \n\t b</text>'), ('same', T('<text x="10" y="100">a b</text>'))),
    'no space at the start': (T('<text x="10" y="100">   a</text>'), ('same', T('<text x="10" y="100">a</text>'))),
    'a font GS/OS lacks: Ada.64': (T('<text x="10" y="100" font-family="Helvetica, sans-serif">Aa</text>'),
        ('same', T('<text x="10" y="100">Aa</text>'))),
    'named fonts, any case': (T('<text x="10" y="100" font-family="\'woz.40\'">Aa</text>'),
        ('same', T('<text x="10" y="100" font-family="Woz.40">Aa</text>'))),
    'the font shorthand in a sheet': (sheet('.t{font:700 40px Woz.40, monospace}', '<text class="t" x="10" y="100">Aa</text>'),
        ('same', T('<text x="10" y="100" font-family="Woz.40">Aa</text>'))),
    'em sizes': (pic('<g font-size="20"><text x="10" y="100" font-size="2em">Aa</text></g>'),
        ('same', T('<text x="10" y="100">Aa</text>'))),
    'letters placed one by one': (T('<text x="10 20 30" y="100">abc</text>'), 'one by one'),
    'a textPath': (T('<text x="10" y="100"><textPath href="#p">abc</textPath></text>'), 'textPath'),
    'text inside text': (T('<text x="10" y="100"><text>abc</text></text>'), 'text inside text'),
    'a tspan on its own': (T('<tspan>abc</tspan>'), 'outside text'),
    'an unknown &-code': (T('<text x="10" y="100">&nbsp;</text>'), "doesn't know"),
}

# Fill rules: name: (svg body, [(x, y, rgb)]), or the reason refused.
STAR = 'M100 10 L153 180 L10 75 L190 75 L47 180 Z'          # a five-pointed star, drawn in one line
RINGS = 'M20 20H180V180H20Z M60 60H140V140H60Z'             # two squares, both the same way round
RULES = {
    'a star, non-zero: filled': (pic(f'<path d="{STAR}"/>'), [(100, 100, BLACK), (100, 40, BLACK)]),
    'a star, even-odd: a hole in the middle': (pic(f'<path d="{STAR}" fill-rule="evenodd"/>'),
        [(100, 100, WHITE), (100, 40, BLACK), (30, 79, BLACK)]),
    'squares the same way, non-zero: filled': (pic(f'<path d="{RINGS}"/>'), [(100, 100, BLACK), (40, 100, BLACK)]),
    'squares the same way, even-odd: a ring': (pic(f'<path d="{RINGS}" fill-rule="evenodd"/>'),
        [(100, 100, WHITE), (40, 100, BLACK), (5, 5, WHITE)]),
    'even-odd from a sheet': (sheet('.e{fill-rule:evenodd}', f'<path class="e" d="{RINGS}"/>'), [(100, 100, WHITE)]),
    'even-odd passed down from a group': (pic(f'<g fill-rule="evenodd"><path d="{RINGS}"/></g>'), [(100, 100, WHITE)]),
    'nonzero again inside': (pic(f'<g fill-rule="evenodd"><path d="{RINGS}" fill-rule="nonzero"/></g>'),
        [(100, 100, BLACK)]),
    'with a gradient': (pic(f'<linearGradient id="g"><stop offset="0" stop-color="red"/><stop offset="1" stop-color="red"/>'
        f'</linearGradient><path d="{RINGS}" fill="url(#g)" fill-rule="evenodd"/>'), [(100, 100, WHITE), (40, 100, RED)]),
    'the line of an even-odd shape is whole': (pic(f'<path d="{RINGS}" fill="none" stroke="#000" stroke-width="4" '
        'fill-rule="evenodd"/>'), [(60, 100, BLACK), (100, 100, WHITE)]),
    'clip-rule even-odd': (pic(f'<clipPath id="c"><path d="{RINGS}" clip-rule="evenodd"/></clipPath>'
        '<rect width="200" height="200" fill="red" clip-path="url(#c)"/>'), [(100, 100, WHITE), (40, 100, RED)]),
    'clip-rule non-zero': (pic(f'<clipPath id="c"><path d="{RINGS}"/></clipPath>'
        '<rect width="200" height="200" fill="red" clip-path="url(#c)"/>'), [(100, 100, RED)]),
    'fill-rule doesn\'t change a clip': (pic(f'<clipPath id="c"><path d="{RINGS}" fill-rule="evenodd"/></clipPath>'
        '<rect width="200" height="200" fill="red" clip-path="url(#c)"/>'), [(100, 100, RED)]),
    'a clip with mixed rules': (pic(f'<clipPath id="c"><path d="{RINGS}" clip-rule="evenodd"/><rect width="9" height="9"/>'
        '</clipPath><rect width="200" height="200" clip-path="url(#c)"/>'), 'different clip rules'),
    'a rule GS/OS doesn\'t know': (pic(f'<path d="{RINGS}" fill-rule="inside"/>'), "doesn't know"),
}

# Filters: name: (svg body, [(x, y, rgb, slack)]), or the reason refused.
def filt(f, body, region='x="-100%" y="-100%" width="300%" height="300%"'):
    return pic(f'<filter id="f" {region} color-interpolation-filters="sRGB">{f}</filter>{body}')
SQ = '<rect x="50" y="50" width="100" height="100" filter="url(#f)"/>'
FILTERS = {
    'a blur: solid in the middle, half at the edge': (filt('<feGaussianBlur stdDeviation="10"/>', SQ),
        [(100, 100, BLACK, 2), (50, 100, (128, 128, 128), 12), (25, 100, (250, 250, 250), 8), (5, 100, WHITE, 2)]),
    'a blur only one way': (filt('<feGaussianBlur stdDeviation="10 0"/>', SQ),
        [(50, 100, (128, 128, 128), 12), (100, 48, WHITE, 2), (100, 52, BLACK, 2)]),
    'the default region cuts it off': (filt('<feGaussianBlur stdDeviation="20"/>', SQ, ''),
        [(35, 100, WHITE, 2), (45, 100, (200, 200, 200), 40)]),
    'a drop shadow': (filt('<feDropShadow dx="40" dy="0" stdDeviation="0" flood-color="red"/>',
        '<rect x="50" y="50" width="100" height="100" fill="#00f" filter="url(#f)"/>'),
        [(100, 100, (0, 0, 255), 2), (170, 100, RED, 2), (30, 100, WHITE, 2)]),
    'offset, flood, composite and merge': (filt('<feOffset in="SourceAlpha" dx="40" dy="0" result="o"/>'
        '<feFlood flood-color="#0f0"/><feComposite in2="o" operator="in"/>'
        '<feMerge><feMergeNode/><feMergeNode in="SourceGraphic"/></feMerge>', SQ),
        [(100, 100, BLACK, 2), (170, 100, (0, 255, 0), 2), (30, 100, WHITE, 2)]),
    'grey by a colour matrix': (filt('<feColorMatrix type="saturate" values="0"/>',
        '<rect x="50" y="50" width="100" height="100" fill="red" filter="url(#f)"/>'), [(100, 100, (54, 54, 54), 3)]),
    'a colour matrix of numbers': (filt('<feColorMatrix values="0 0 1 0 0  0 1 0 0 0  1 0 0 0 0  0 0 0 1 0"/>',
        '<rect x="50" y="50" width="100" height="100" fill="red" filter="url(#f)"/>'), [(100, 100, (0, 0, 255), 2)]),
    'a blend': (filt('<feFlood flood-color="#808080" result="g"/><feBlend in="SourceGraphic" in2="g" mode="multiply"/>',
        '<rect x="50" y="50" width="100" height="100" fill="#fff" filter="url(#f)"/>'), [(100, 100, (128, 128, 128), 3)]),
    'a whole group, once': (filt('<feOffset dx="50" dy="0"/>', '<g filter="url(#f)"><rect x="0" y="50" width="50" height="50"/>'
        '<rect x="0" y="100" width="50" height="50" fill="red"/></g>'), [(75, 75, BLACK, 2), (75, 125, RED, 2), (25, 75, WHITE, 2)]),
    'a filter from a sheet': (filt('<feOffset dx="50" dy="0"/>', '<style>.s{filter:url(#f)}</style>'
        '<rect class="s" x="0" y="50" width="50" height="50"/>'), [(75, 75, BLACK, 2), (25, 75, WHITE, 2)]),
    'text, blurred': (filt('<feGaussianBlur stdDeviation="3"/>', '<text x="20" y="120" font-size="80" filter="url(#f)">I</text>'),
        [(5, 5, WHITE, 2)]),
    'a step GS/OS can\'t draw': (filt('<feTurbulence baseFrequency="0.1"/>', SQ), "can't draw yet"),
    'the background': (filt('<feGaussianBlur in="BackgroundImage" stdDeviation="2"/>', SQ), 'background'),
    'a filter before it\'s defined': (pic(SQ + '<filter id="f"><feGaussianBlur stdDeviation="2"/></filter>'), 'before it\'s defined'),
    'a CSS blur()': (pic('<rect width="10" height="10" style="filter: blur(2px)"/>'), "url(#name)"),
}

# Stretched pictures (ink_draw_picture_stretched): name: (svg, svgpng's
# size and edges, [(x, y, expected rgb)]).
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
    colour_failed = 0
    for i, (name, (text, want)) in enumerate(COLOURS.items()):
        src, png = f'{out}/c{i:02d}.svg', f'{out}/c{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200', src, png], capture_output=True, text=True)
        if isinstance(want, str):
            if r.returncode != 1 or want not in r.stdout:
                print(f'FAIL {name}: should be refused ({want}); got {r.returncode} {r.stdout.strip()}')
                colour_failed += 1
            continue
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            colour_failed += 1
            continue
        got = read_png(png)(100, 100)
        if max(abs(a - b) for a, b in zip(got, want)) > 2:
            print(f'FAIL {name}: {got}, not {want}')
            colour_failed += 1
    print(f'{len(COLOURS)} colour tests: ' + ('ok' if not colour_failed else f'{colour_failed} FAILED'))
    failed += colour_failed
    use_failed = 0
    for i, (name, (text, want)) in enumerate(USES.items()):
        src, png = f'{out}/u{i:02d}.svg', f'{out}/u{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200', src, png], capture_output=True, text=True, timeout=20)
        if isinstance(want, str):
            if r.returncode != 1 or want not in r.stdout:
                print(f'FAIL {name}: should be refused ({want}); got {r.returncode} {r.stdout.strip()}')
                use_failed += 1
            continue
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            use_failed += 1
            continue
        px = read_png(png)
        for x, y, rgb in want:
            got = px(x, y)
            if max(abs(a - b) for a, b in zip(got, rgb)) > 2:
                print(f'FAIL {name}: at {x},{y} {got}, not {rgb}')
                use_failed += 1
    print(f'{len(USES)} use tests: ' + ('ok' if not use_failed else f'{use_failed} FAILED'))
    failed += use_failed
    sheet_failed = 0
    for i, (name, (text, want)) in enumerate(SHEETS.items()):
        src, png = f'{out}/y{i:02d}.svg', f'{out}/y{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200', src, png], capture_output=True, text=True, timeout=20)
        if isinstance(want, str):
            if r.returncode != 1 or want not in r.stdout:
                print(f'FAIL {name}: should be refused ({want}); got {r.returncode} {r.stdout.strip()}')
                sheet_failed += 1
            continue
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            sheet_failed += 1
            continue
        px = read_png(png)
        for x, y, rgb in want:
            got = px(x, y)
            if max(abs(a - b) for a, b in zip(got, rgb)) > 2:
                print(f'FAIL {name}: at {x},{y} {got}, not {rgb}')
                sheet_failed += 1
    print(f'{len(SHEETS)} style sheet tests: ' + ('ok' if not sheet_failed else f'{sheet_failed} FAILED'))
    failed += sheet_failed
    dash_failed = 0
    for i, (name, (text, args, want)) in enumerate(DASHES.items()):
        src, png = f'{out}/d{i:02d}.svg', f'{out}/d{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200'] + args + [src, png], capture_output=True, text=True, timeout=20)
        if isinstance(want, str):
            if r.returncode != 1 or want not in r.stdout:
                print(f'FAIL {name}: should be refused ({want}); got {r.returncode} {r.stdout.strip()}')
                dash_failed += 1
            continue
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            dash_failed += 1
            continue
        px = read_png(png)
        for x, y, rgb in want:
            got = px(x, y)
            if max(abs(a - b) for a, b in zip(got, rgb)) > 2:
                print(f'FAIL {name}: at {x},{y} {got}, not {rgb}')
                dash_failed += 1
    print(f'{len(DASHES)} dash tests: ' + ('ok' if not dash_failed else f'{dash_failed} FAILED'))
    failed += dash_failed
    text_failed = 0
    for i, (name, (text, want)) in enumerate(TEXTS.items()):
        src, png = f'{out}/x{i:02d}.svg', f'{out}/x{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200', src, png], capture_output=True, text=True, timeout=30)
        if isinstance(want, str):
            if r.returncode != 1 or want not in r.stdout:
                print(f'FAIL {name}: should be refused ({want}); got {r.returncode} {r.stdout.strip()}')
                text_failed += 1
            continue
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            text_failed += 1
            continue
        if isinstance(want, tuple):            # ('same', other svg)
            src2, png2 = f'{out}/x{i:02d}b.svg', f'{out}/x{i:02d}b.png'
            open(src2, 'w').write(want[1])
            subprocess.run([prog, '-w', '200', src2, png2], capture_output=True, timeout=30)
            a, b = open(png, 'rb').read(), open(png2, 'rb').read()
            if a != b:
                print(f'FAIL {name}: not the same picture')
                text_failed += 1
            continue
        w, h = read_size(png)
        wrong = want(read_png(png), w, h)
        if wrong:
            print(f'FAIL {name}: {wrong}')
            text_failed += 1
    print(f'{len(TEXTS)} text tests: ' + ('ok' if not text_failed else f'{text_failed} FAILED'))
    failed += text_failed
    rule_failed = 0
    for i, (name, (text, want)) in enumerate(RULES.items()):
        src, png = f'{out}/r{i:02d}.svg', f'{out}/r{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200', src, png], capture_output=True, text=True, timeout=20)
        if isinstance(want, str):
            if r.returncode != 1 or want not in r.stdout:
                print(f'FAIL {name}: should be refused ({want}); got {r.returncode} {r.stdout.strip()}')
                rule_failed += 1
            continue
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            rule_failed += 1
            continue
        px = read_png(png)
        for x, y, rgb in want:
            got = px(x, y)
            if max(abs(a - b) for a, b in zip(got, rgb)) > 2:
                print(f'FAIL {name}: at {x},{y} {got}, not {rgb}')
                rule_failed += 1
    print(f'{len(RULES)} fill rule tests: ' + ('ok' if not rule_failed else f'{rule_failed} FAILED'))
    failed += rule_failed
    filter_failed = 0
    for i, (name, (text, want)) in enumerate(FILTERS.items()):
        src, png = f'{out}/f{i:02d}.svg', f'{out}/f{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200', src, png], capture_output=True, text=True, timeout=30)
        if isinstance(want, str):
            if r.returncode != 1 or want not in r.stdout:
                print(f'FAIL {name}: should be refused ({want}); got {r.returncode} {r.stdout.strip()}')
                filter_failed += 1
            continue
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            filter_failed += 1
            continue
        px = read_png(png)
        for x, y, rgb, slack in want:
            got = px(x, y)
            if max(abs(a - b) for a, b in zip(got, rgb)) > slack:
                print(f'FAIL {name}: at {x},{y} {got}, not {rgb}')
                filter_failed += 1
    print(f'{len(FILTERS)} filter tests: ' + ('ok' if not filter_failed else f'{filter_failed} FAILED'))
    failed += filter_failed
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
    names_failed = 0
    for i, (name, (text, args, want)) in enumerate(NAMES.items()):
        src, png = f'{out}/n{i:02d}.svg', f'{out}/n{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200'] + args + [src, png], capture_output=True, text=True, timeout=20)
        if isinstance(want, str):
            if r.returncode != 1 or want not in r.stdout:
                print(f'FAIL {name}: should be refused ({want}); got {r.returncode} {r.stdout.strip()}')
                names_failed += 1
            continue
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            names_failed += 1
            continue
        got = read_png(png)(100, 100)
        if max(abs(a - b) for a, b in zip(got, want)) > 2:
            print(f'FAIL {name}: {got}, not {want}')
            names_failed += 1
    print(f'{len(NAMES)} colour name tests: ' + ('ok' if not names_failed else f'{names_failed} FAILED'))
    piece_failed = 0
    for i, (name, (text, args, want)) in enumerate(PIECES.items()):
        src, png = f'{out}/p{i:02d}.svg', f'{out}/p{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200'] + args + [src, png], capture_output=True, text=True, timeout=20)
        if isinstance(want, str):
            if r.returncode != 1 or want not in r.stdout:
                print(f'FAIL {name}: should be refused ({want}); got {r.returncode} {r.stdout.strip()}')
                piece_failed += 1
            continue
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            piece_failed += 1
            continue
        px = read_png(png)
        for x, y, rgb in want:
            got = px(x, y)
            if max(abs(a - b) for a, b in zip(got, rgb)) > 2:
                print(f'FAIL {name}: at {x},{y} {got}, not {rgb}')
                piece_failed += 1
    print(f'{len(PIECES)} piece tests: ' + ('ok' if not piece_failed else f'{piece_failed} FAILED'))
    kept_failed = 0
    for i, (name, (text, args)) in enumerate(KEPT.items()):
        src = f'{out}/k{i:02d}.svg'
        open(src, 'w').write(text)
        pngs = []
        for how in ([], ['-k']):
            png = f'{out}/k{i:02d}{"k" if how else ""}.png'
            r = subprocess.run([prog] + args + how + [src, png], capture_output=True, text=True, timeout=20)
            if r.returncode:
                print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            pngs.append(png)
        if not all(os.path.exists(p) for p in pngs):
            kept_failed += 1
            continue
        live, kept = read_png(pngs[0]), read_png(pngs[1])
        w, h = read_size(pngs[0])
        off = [(x, y) for y in range(0, h, 2) for x in range(0, w, 2)
               if max(abs(a - b) for a, b in zip(live(x, y), kept(x, y))) > 8]
        if off:
            print(f'FAIL {name}: kept differs from drawn at {len(off)} dots, first {off[0]}')
            kept_failed += 1
    print(f'{len(KEPT)} kept piece tests: ' + ('ok' if not kept_failed else f'{kept_failed} FAILED'))
    turn_failed = 0
    for i, (name, (text, args, want)) in enumerate(TURNS.items()):
        src, png = f'{out}/r{i:02d}.svg', f'{out}/r{i:02d}.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200', '-h', '200'] + args + [src, png], capture_output=True, text=True, timeout=20)
        if isinstance(want, str):
            if want.startswith(('hot ', 'pivot ', 'turn ')):
                ok = r.returncode == 0 and r.stdout.strip() == want
            else:
                ok = r.returncode == 1 and want in r.stdout
            if not ok:
                print(f'FAIL {name}: wanted {want!r}; got {r.returncode} {r.stdout.strip()!r}')
                turn_failed += 1
            continue
        if r.returncode:
            print(f'FAIL {name}: {r.stdout.strip()} {r.stderr.strip()}')
            turn_failed += 1
            continue
        px = read_png(png)
        for x, y, rgb in want:
            got = px(x, y)
            if max(abs(a - b) for a, b in zip(got, rgb)) > 2:
                print(f'FAIL {name}: at {x},{y} {got}, not {rgb}')
                turn_failed += 1
    print(f'{len(TURNS)} hot spot and turning tests: ' + ('ok' if not turn_failed else f'{turn_failed} FAILED'))
    caps_failed = 0
    for i, (name, (a, b)) in enumerate(CAPITALS.items()):
        pngs = []
        for j, text in enumerate((a, b)):
            src, png = f'{out}/x{i:02d}{j}.svg', f'{out}/x{i:02d}{j}.png'
            open(src, 'w').write(text)
            r = subprocess.run([prog, '-w', '400', src, png], capture_output=True, text=True, timeout=20)
            pngs.append((r, png))
        bad = [r for r, _ in pngs if r.returncode]
        if bad:
            print(f'FAIL {name}: {bad[0].stdout.strip()} {bad[0].stderr.strip()}')
            caps_failed += 1
            continue
        if open(pngs[0][1], 'rb').read() != open(pngs[1][1], 'rb').read():
            print(f'FAIL {name}: not the same as typed in capitals')
            caps_failed += 1
    for name, (text, want) in CAPITALS_REFUSED.items():
        src, png = f'{out}/xr.svg', f'{out}/xr.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '400', src, png], capture_output=True, text=True, timeout=20)
        if r.returncode != 1 or want not in r.stdout:
            print(f'FAIL {name}: should be refused ({want}); got {r.returncode} {r.stdout.strip()}')
            caps_failed += 1
    print(f'{len(CAPITALS) + len(CAPITALS_REFUSED)} capitals tests: ' + ('ok' if not caps_failed else f'{caps_failed} FAILED'))
    sample_failed = 0
    for name, (text, args, want) in SAMPLES.items():
        src, png = f'{out}/ts.svg', f'{out}/ts.png'
        open(src, 'w').write(text)
        r = subprocess.run([prog, '-w', '200'] + args + [src, png], capture_output=True, text=True, timeout=20)
        if want.startswith('refused: '):
            ok = r.returncode == 1 and want[9:] in r.stdout
        else:
            ok = r.returncode == 0 and r.stdout.strip() == want
        if not ok:
            print(f'FAIL {name}: wanted {want!r}; got {r.returncode} {r.stdout.strip()!r}')
            sample_failed += 1
    print(f'{len(SAMPLES)} text sample tests: ' + ('ok' if not sample_failed else f'{sample_failed} FAILED'))
    return 1 if failed or stretch_failed or names_failed or piece_failed or kept_failed or turn_failed or caps_failed \
        or sample_failed else 0


# A theme's pieces (data-piece), drawn on their own: name: (svg, svgpng's
# settings, [(x, y, rgb)]), or the reason refused. The canvas is 200 wide.
def piece(attrs, body, x=100, y=100, w=30, h=30, more=''):
    return pic(f'{more}<svg data-piece="p" x="{x}" y="{y}" width="{w}" height="{h}" overflow="visible" {attrs}>{body}</svg>')
THREE = '<rect width="10" height="30" fill="red"/><rect x="10" width="10" height="30"/><rect x="20" width="10" height="30" fill="blue"/>'
STRIPE = '<rect width="10" height="30" fill="red"/><rect x="10" width="10" height="30"/>'
PIECES = {
    'a piece drawn on its own': (piece('', THREE, more='<rect width="200" height="200" fill="#0f0"/>'),
        ['-h', '200', '-p', 'p'], [(30, 100, RED), (100, 100, BLACK), (170, 100, BLUE)]),
    'a piece stretched, its edges kept': (piece('data-edges="10 0 10 0"', THREE), ['-h', '50', '-p', 'p'],
        [(5, 25, RED), (15, 25, BLACK), (100, 25, BLACK), (185, 25, BLACK), (195, 25, BLUE)]),
    'a piece stretched down': (pic('<svg data-piece="p" y="50" width="30" height="30" overflow="visible" data-edges="0 10 0 10">'
        '<rect width="30" height="10" fill="red"/><rect y="10" width="30" height="10"/><rect y="20" width="30" height="10" fill="blue"/></svg>'),
        ['-h', '200', '-p', 'p'], [(100, 5, RED), (100, 100, BLACK), (100, 195, BLUE)]),
    'a piece\'s state': (piece('', '<rect width="30" height="30"/>', more='<svg data-piece="p" data-state="pressed" '
        'width="30" height="30" overflow="visible"><rect width="30" height="30" fill="red"/></svg>'),
        ['-h', '200', '-p', 'p', '-t', 'pressed'], [(100, 100, RED)]),
    'the normal piece, not a state': (piece('', '<rect width="30" height="30"/>', more='<svg data-piece="p" data-state="pressed" '
        'width="30" height="30" overflow="visible"><rect width="30" height="30" fill="red"/></svg>'),
        ['-h', '200', '-p', 'p'], [(100, 100, BLACK)]),
    'a 1x piece at 1x': (piece('', '<rect width="30" height="30"/>', more='<svg data-piece="p" data-scale="1" '
        'width="30" height="30" overflow="visible"><rect width="30" height="30" fill="red"/></svg>'),
        ['-h', '200', '-p', 'p'], [(100, 100, RED)]),
    'not the 1x piece at 2x': (piece('', '<rect width="30" height="30"/>', more='<svg data-piece="p" data-scale="1" '
        'width="30" height="30" overflow="visible"><rect width="30" height="30" fill="red"/></svg>'),
        ['-h', '200', '-s', '2', '-p', 'p'], [(100, 100, BLACK)]),
    'tiles across': (piece('data-edges="0 0 0 0" data-repeat="across"', STRIPE, w=20), ['-h', '30', '-p', 'p'],
        [(5, 15, RED), (15, 15, BLACK), (25, 15, RED), (185, 15, RED), (195, 15, BLACK)]),
    'tiles between edges': (piece('data-edges="5 0 5 0" data-repeat="across"', '<rect width="5" height="30" fill="red"/>'
        '<rect x="5" width="10" height="30"/><rect x="25" width="5" height="30" fill="blue"/>', w=30),
        ['-h', '30', '-p', 'p'], [(2, 15, RED), (10, 15, BLACK), (20, 15, WHITE), (30, 15, BLACK), (40, 15, WHITE), (197, 15, BLUE)]),
    'the last tile cut off': (piece('data-edges="0 0 0 0" data-repeat="across"', '<rect width="30" height="30"/>'
        '<rect x="20" width="10" height="30" fill="red"/>', w=30), ['-h', '30', '-p', 'p'],
        [(175, 15, RED), (185, 15, BLACK), (199, 15, BLACK)]),
    'whole tiles only': (piece('data-edges="0 0 0 0" data-repeat="across"', STRIPE, w=20), ['-w', '195', '-h', '30', '-g', '-p', 'p'],
        [(165, 15, RED), (175, 15, BLACK), (185, 15, WHITE)]),
    'tiles both ways': (piece('data-edges="0 0 0 0" data-repeat="both"', '<rect width="10" height="10" fill="red"/>', w=20, h=20),
        ['-h', '200', '-p', 'p'], [(5, 5, RED), (25, 25, RED), (15, 5, WHITE), (5, 15, WHITE), (185, 185, RED)]),
    'a piece spilling past its box': (piece('data-edges="0 0 0 0"', '<rect x="-10" width="40" height="30" fill="red"/>'
        '<rect width="20" height="30"/>', x=50, w=20), ['-h', '30', '-p', 'p'], [(100, 15, BLACK)]),
    'a piece in a sheet that\'s scaled': (pic('<g transform="scale(2)"><svg data-piece="p" width="15" height="15" '
        'overflow="visible" data-edges="5 0 5 0"><rect width="5" height="15" fill="red"/><rect x="5" width="5" height="15"/>'
        '<rect x="10" width="5" height="15" fill="blue"/></svg></g>'), ['-h', '30', '-p', 'p'],
        [(5, 15, RED), (100, 15, BLACK), (195, 15, BLUE)]),
    'no such piece': (piece('', THREE), ['-h', '30', '-p', 'q'], 'has no piece'),
    'a piece with no size': (pic('<svg data-piece="p" overflow="visible"/>'), [], 'no width or height'),
    'edges that aren\'t four numbers': (piece('data-edges="1 2 3"', THREE), [], 'aren\'t four numbers'),
    'a repeat that isn\'t one': (piece('data-edges="0 0 0 0" data-repeat="sideways"', THREE), [], 'across, down or both'),
    'a repeat with no edges': (piece('data-repeat="across"', THREE), [], 'no data-edges'),
    'a 1x piece that says 2': (piece('data-scale="2"', THREE), [], 'other than 1'),
}

# Colour names (var): name: (svg, svgpng's settings, rgb at the middle), or the reason refused.
LIGHT = '@media (prefers-color-scheme: light) { :root { --k: #0000ff; } }'
def named(css, fill, body=None):
    return pic(f'<style>{css}</style>' + (body or f'<rect width="200" height="200" fill="{fill}"/>'))
NAMES = {
    'a name from :root': (named(':root { --k: #ff0000; }', 'var(--k)'), [], RED),
    'a name with spaces': (named(':root{--k :  #ff0000 ;}', 'var( --k )'), [], RED),
    'the last setting wins': (named(':root { --k: #000; } :root { --k: #ff0000; }', 'var(--k)'), [], RED),
    'a name naming a name': (named(':root { --a: #ff0000; --k: var(--a); }', 'var(--k)'), [], RED),
    'a name in a style rule': (named(':root { --k: #ff0000; } rect { fill: var(--k); }', None,
        '<rect width="200" height="200"/>'), [], RED),
    'a name in style=""': (named(':root { --k: #ff0000; }', None,
        '<rect width="200" height="200" style="fill: var(--k)"/>'), [], RED),
    'a name for a line': (named(':root { --k: #ff0000; }', None,
        '<line x1="0" y1="100" x2="200" y2="100" stroke="var(--k)" stroke-width="40"/>'), [], RED),
    'a name for a gradient stop': (named(':root { --k: #ff0000; }', None,
        '<linearGradient id="g"><stop offset="0" stop-color="var(--k)"/><stop offset="1" stop-color="var(--k)"/></linearGradient>'
        '<rect width="200" height="200" fill="url(#g)"/>'), [], RED),
    'the otherwise, when not set': (named('', 'var(--k, #ff0000)'), [], RED),
    'not the otherwise, when set': (named(':root { --k: #ff0000; }', 'var(--k, #000)'), [], RED),
    'the dark set, in dark mode': (named(':root { --k: #ff0000; } ' + LIGHT, 'var(--k)'), [], RED),
    'the light set, in light mode': (named(':root { --k: #ff0000; } ' + LIGHT, 'var(--k)'), ['-l'], BLUE),
    'the dark set, in light mode without a light one': (named(':root { --k: #ff0000; --j: #000; } ' + LIGHT,
        'var(--j)'), ['-l'], BLACK),
    'the system\'s accent': (named('', 'var(--accent)'), ['-v', '--accent=0000ff'], BLUE),
    'the system\'s light accent': (named('', 'var(--accent-light)'),
        ['-v', '--accent=000000', '-v', '--accent-light=0000ff'], BLUE),
    'the system\'s accent, not given': (named('', 'var(--accent)'), [], 'weren\'t given'),
    'the system\'s accent, not given, with an otherwise': (named('', 'var(--accent, #ff0000)'), [], RED),
    'a theme setting the accent': (named(':root { --accent: #ff0000; }', 'red'), [], 'system\'s own colours'),
    'a name not set': (named(':root { --j: #000; }', 'var(--k)'), [], 'doesn\'t set'),
    'names in a loop': (named(':root { --a: var(--k); --k: var(--a); }', 'var(--k)'), [], 'in a loop'),
    'something else in :root': (named(':root { color: red; }', 'red'), [], 'other than colour names'),
    'other rules for light mode': (named('@media (prefers-color-scheme: light) { rect { fill: red; } }', 'red'),
        [], 'other than its colour names'),
    'other @media': (named('@media print { :root { --k: #000; } }', 'red'), [], '@-rules'),
}

# Kept pieces (ink_keep_piece): drawn kept as dots, then stretched, must
# look as drawn from their shapes. name: (svg, svgpng's settings).
FRAME = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 300 200"><filter id="sh" x="-50%" y="-50%" '
    'width="200%" height="200%"><feDropShadow dy="4" stdDeviation="6" flood-opacity="0.6"/></filter>'
    '<svg data-piece="frame" x="40" y="30" width="120" height="90" overflow="visible" data-edges="12 26 10 10" '
    'filter="url(#sh)"><rect width="120" height="90" rx="8" fill="#2B2F39"/><rect width="120" height="22" rx="8" '
    'fill="#378ADD"/><rect x="2" y="6" width="9" height="9" rx="2" fill="#E24B4A"/><rect x="4" y="26" width="112" '
    'height="60" fill="#1C1E25"/></svg></svg>')
KEPT = {
    'a frame and its shadow, kept': (FRAME, ['-b', 'D0D0D0', '-w', '260', '-h', '170', '-p', 'frame']),
    'a frame kept, at 2x': (FRAME, ['-b', 'D0D0D0', '-s', '2', '-w', '520', '-h', '340', '-p', 'frame']),
    'a frame kept, drawn small': (FRAME, ['-b', 'D0D0D0', '-w', '60', '-h', '50', '-p', 'frame']),
    'a piece that doesn\'t stretch, kept': (piece('', THREE), ['-w', '200', '-h', '100', '-p', 'p']),
    'a piece that doesn\'t stretch, kept, at its own size': (piece('', THREE), ['-w', '30', '-h', '30', '-p', 'p']),
    'a frame kept, drawn smaller than its edges': (FRAME, ['-b', 'D0D0D0', '-w', '18', '-h', '30', '-p', 'frame']),
    'tiles, drawn from their shapes': (piece('data-edges="0 0 0 0" data-repeat="across"', STRIPE, w=20),
        ['-w', '200', '-h', '30', '-p', 'p']),
}

# Hidden circles and turning (data-hot, data-pivot, data-turn): name: (svg,
# svgpng's settings, [(x, y, rgb)]), what -i prints ("hot ..."), or the
# reason refused. The canvas is 200 by 200.
HALF = '<rect width="20" height="10"/>'          # the top half of a 20 by 20 piece
def marked(inner, attrs='', x=50, y=40):
    return pic(f'<svg data-piece="p" x="{x}" y="{y}" width="20" height="20" overflow="visible" {attrs}>{inner}</svg>')
TURNS = {
    'a hot spot found': (marked('<circle data-hot="" cx="3" cy="5" r="1"/>'), ['-p', 'p', '-i'], 'hot 3 5'),
    'a pivot and turn found': (marked('<circle data-pivot="" cx="10" cy="12" r="1"/>', 'data-turn="-50 50"'),
        ['-p', 'p', '-i'], 'pivot 10 12\nturn -50 50'),
    'a hot spot moved and scaled': (pic('<g transform="translate(5 5) scale(2)"><svg data-piece="p" width="20" height="20" '
        'overflow="visible"><g transform="translate(1 1)"><circle data-hot="" cx="3" cy="5" r="1"/></g></svg></g>'),
        ['-p', 'p', '-i'], 'hot 8 12'),
    'a hot circle never drawn': (marked('<circle data-hot="" cx="10" cy="10" r="10" fill="red"/>'), ['-p', 'p'],
        [(100, 100, WHITE)]),
    'nor in the whole picture': (marked('<circle data-hot="" cx="10" cy="10" r="10" fill="red"/>', x=90, y=90), [],
        [(100, 100, WHITE)]),
    'moved so its pivot is at a point': (marked(HALF + '<circle data-pivot="" cx="10" cy="10" r="1"/>'),
        ['-p', 'p', '-a', '50,60'], [(50, 55, BLACK), (50, 65, WHITE), (35, 55, WHITE)]),
    'turned a quarter about its pivot': (marked(HALF + '<circle data-pivot="" cx="10" cy="10" r="1"/>'),
        ['-p', 'p', '-a', '100,100', '-r', '90'], [(105, 100, BLACK), (95, 100, WHITE), (100, 95, BLACK), (100, 85, WHITE)]),
    'turned a half': (marked(HALF + '<circle data-pivot="" cx="10" cy="10" r="1"/>'),
        ['-p', 'p', '-a', '100,100', '-r', '180'], [(100, 105, BLACK), (100, 95, WHITE)]),
    'turned back a quarter': (marked(HALF + '<circle data-pivot="" cx="10" cy="10" r="1"/>'),
        ['-p', 'p', '-a', '100,100', '-r', '-90'], [(95, 100, BLACK), (105, 100, WHITE)]),
    'turned about a pivot off its middle': (marked('<rect x="8" width="4" height="20"/><circle data-pivot="" cx="10" cy="20" r="1"/>'),
        ['-p', 'p', '-a', '100,100', '-r', '90'], [(110, 100, BLACK), (90, 100, WHITE), (100, 90, WHITE)]),
    'turned at 2x': (marked(HALF + '<circle data-pivot="" cx="10" cy="10" r="1"/>'),
        ['-s', '2', '-p', 'p', '-a', '50,50', '-r', '90'], [(110, 100, BLACK), (90, 100, WHITE)]),
    'turned about its middle without a pivot': (marked(HALF), ['-p', 'p', '-a', '100,100', '-r', '90'],
        [(105, 100, BLACK), (95, 100, WHITE)]),
    'a hot spot on a rectangle': (marked('<rect data-hot="" width="2" height="2"/>'), [], 'other than a circle'),
    'a hot spot outside a piece': (pic('<circle data-hot="" cx="3" cy="3" r="1"/>'), [], 'outside a piece'),
    'two hot spots': (marked('<circle data-hot="" cx="3" cy="3" r="1"/><circle data-hot="" cx="4" cy="4" r="1"/>'), [],
        'two data-hot'),
    'a turn that isn\'t two angles': (marked(HALF, 'data-turn="-50"'), [], 'isn\'t two angles'),
}

# text-transform: uppercase: each pair must draw the same.
def words(body, css=''):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 400 60"><style>{css}</style>'
            f'<text x="10" y="40" font-family="Ada.64" font-size="24">{body}</text></svg>')
CAPITALS = {
    'capitals': (words('<tspan text-transform="uppercase">Save as…</tspan>'), words('SAVE AS…')),
    'passed down from a group': (words('<tspan text-transform="uppercase">ok <tspan>go</tspan></tspan>'), words('OK GO')),
    'set in a style sheet': (words('cancel', 'text { text-transform: uppercase; }'), words('CANCEL')),
    'turned off again': (words('<tspan text-transform="uppercase">a<tspan text-transform="none">b</tspan></tspan>'), words('Ab')),
    'accents': (words('<tspan text-transform="uppercase">éàçøÿ</tspan>'), words('ÉÀÇØŸ')),
    'ß becomes SS': (words('<tspan text-transform="uppercase">straße</tspan>'), words('STRASSE')),
    'Latin Extended-A': (words('<tspan text-transform="uppercase">łőžč</tspan>'), words('ŁŐŽČ')),
    'with letter-spacing': (words('<tspan text-transform="uppercase" letter-spacing="3">play</tspan>'),
        words('<tspan letter-spacing="3">PLAY</tspan>')),
}
CAPITALS_REFUSED = {
    'lowercase': (words('<tspan text-transform="lowercase">A</tspan>'), 'other than uppercase'),
}

# Text samples (<text data-piece>): name: (svg, svgpng's settings, what's
# printed: font, size, colour (AARRGGBB), spacing, and "upper"), or
# "refused: " and the reason.
def sample(attrs, more=''):
    return pic(f'<style>:root {{ --text: #e6e8ec; }}</style>{more}<text data-piece="label" x="10" y="40" {attrs}>Chime</text>')
SAMPLES = {
    'a sample\'s style': (sample('font-family="Ada.64 Mono" font-size="12" fill="#ff0000"'), ['-T', 'label'],
        'Ada.64 Mono 12 ffff0000 0'),
    'its colour named': (sample('font-size="12" fill="var(--text)"'), ['-T', 'label'], 'Ada.64 12 ffe6e8ec 0'),
    'capitals and spacing': (sample('font-size="12" letter-spacing="1.4" text-transform="uppercase"'),
        ['-T', 'label'], 'Ada.64 12 ff000000 1.4 upper'),
    'spacing in ems': (sample('font-size="10" letter-spacing="0.2em"'), ['-T', 'label'], 'Ada.64 10 ff000000 2'),
    'an unknown font: Ada.64': (sample('font-family="Comic Sans" font-size="12"'), ['-T', 'label'], 'Ada.64 12 ff000000 0'),
    'a list of fonts': (sample('font-family="\'Chicago\', Woz.40, Ada.64" font-size="12"'), ['-T', 'label'], 'Woz.40 12 ff000000 0'),
    'faded': (sample('font-size="12" fill="#ffffff" fill-opacity="0.5"'), ['-T', 'label'], 'Ada.64 12 80ffffff 0'),
    'style from a group, scaled': (pic('<g transform="scale(2)" font-size="6" fill="#00ff00"><text data-piece="label">a</text></g>'),
        ['-T', 'label'], 'Ada.64 12 ff00ff00 0'),
    'style from a style sheet': (pic('<style>.l { font-size: 14px; fill: #0000ff; }</style><text class="l" data-piece="label">a</text>'),
        ['-T', 'label'], 'Ada.64 14 ff0000ff 0'),
    'a sample\'s state': (sample('font-size="12"', more='<text data-piece="label" data-state="on" font-size="13">a</text>'),
        ['-T', 'label', '-t', 'on'], 'Ada.64 13 ff000000 0'),
    'no such sample': (sample('font-size="12"'), ['-T', 'title'], 'refused: has no text sample'),
}

sys.exit(main())
