"""Thumbnail for the channel trailer, 1280 by 720."""
import asyncio, os, re
from logo import *

W, H = 1280, 720
HERE_OUT = os.path.join(HERE, 'out')


def inner(path):
    s = open(path).read()
    vb = re.search(r'viewBox="([^"]+)"', s).group(1)
    body = re.search(r'<svg[^>]*>(.*)</svg>', s, re.S).group(1)
    return vb, body


def place(path, x, y, w, rot=0):
    vb, body = inner(path)
    vx, vy, vw, vh = map(float, vb.split())
    k = w / vw
    return (f'<g transform="translate({x},{y}) rotate({rot}) scale({k:.4f}) translate({-vx},{-vy})">{body}</g>', vh * k)


def thumb():
    p = []
    # dots
    p.append('<g fill="#23233a">' + ''.join(f'<circle cx="{x}" cy="{y}" r="2.6"/>' for x in range(16, W, 40) for y in range(16, H, 40)) + '</g>')
    # a slanted band behind everything, like the intro's cards, with rainbow edges
    band = f'<rect x="-200" y="300" width="{W+400}" height="250" fill="#181822"/>'
    edge = ''.join(f'<rect x="-200" y="{294 - i*0 }" width="{W+400}" height="0"/>' for i in range(0))
    top = ''.join(f'<rect x="-200" y="{270 + i*5}" width="{W+400}" height="5" fill="{c}"/>' for i, c in enumerate(RAINBOW))
    bot = ''.join(f'<rect x="-200" y="{550 + i*5}" width="{W+400}" height="5" fill="{c}"/>' for i, c in enumerate(RAINBOW))
    p.append(f'<g transform="rotate(-5 {W/2} {H/2})">{band}{top}{bot}</g>')
    # Nibble (Paul's drawing) in a card, tilted
    card_x, card_y, card_w = 70, 120, 400
    nib, nh = place(os.path.join(HERE_OUT, 'intro/nibble-tile.svg'), 0, 0, card_w - 40)
    ch = nh + 40
    card = (f'<rect x="-8" y="-8" width="{card_w+16}" height="{ch+16}" rx="34" fill="#000" opacity=".45" transform="translate(14,14)"/>'
            f'<rect x="0" y="0" width="{card_w}" height="{ch}" rx="28" fill="#2a2a3a"/>')
    sw = 7
    for i, c in enumerate(RAINBOW):
        ins = i * sw + sw / 2
        card += f'<rect x="{ins}" y="{ins}" width="{card_w-2*ins}" height="{ch-2*ins}" rx="{28-i*3}" fill="none" stroke="{c}" stroke-width="{sw+.4}"/>'
    card += f'<clipPath id="cc"><rect x="{6*sw}" y="{6*sw}" width="{card_w-12*sw}" height="{ch-12*sw}" rx="10"/></clipPath>'
    card += f'<rect x="{6*sw}" y="{6*sw}" width="{card_w-12*sw}" height="{ch-12*sw}" rx="10" fill="#3a3f63"/>'
    card += f'<g clip-path="url(#cc)"><g transform="translate(20,30)">{nib}</g></g>'
    p.append(f'<g transform="translate({card_x},{card_y}) rotate(-4)">{card}</g>')
    # Scout waving at the card's corner
    sc, _ = place(os.path.join(HERE_OUT, 'characters/scout-wave.svg'), 380, 440, 210)
    p.append(sc)
    # right column: pill, "Welcome to", the wordmark
    pill_t = 'CHANNEL TRAILER'
    d, _ = text_path('Ada.64', pill_t, 34, 0, 0, 0.08)
    bb, _ = text_bounds('Ada.64', pill_t, 34, 0.08)
    pw = bb[2] - bb[0] + 92
    px = 1220 - pw
    p.append(f'<g transform="translate({px},40)"><rect width="{pw}" height="60" rx="30" fill="#eed276"/>'
             f'<path d="M26 16 L48 30 L26 44 Z" fill="#101016"/>'
             f'<path d="{d}" fill="#101016" transform="translate({64 - bb[0]},{30 + (-bb[1]-bb[3])/2 + 0})"/></g>')
    wt = 'Welcome to'
    d, _ = text_path('Kare.64', wt, 64, 0, 0, 0.02)
    bb, _ = text_bounds('Kare.64', wt, 64, 0.02)
    cx = 900
    p.append(f'<path d="{d}" fill="#000" opacity=".6" transform="translate({cx-(bb[0]+bb[2])/2+4},{190+4})"/>'
             f'<path d="{d}" fill="#eed276" transform="translate({cx-(bb[0]+bb[2])/2},190)"/>')
    wm, hgt = wordmark('T', cx, 225, 600)
    p.append(wm)
    return svg(W, H, ''.join(p), bg=INK, title='My Life in 8-Bits and Pieces: channel trailer')


if __name__ == '__main__':
    p = write('thumbnail-trailer.svg', thumb())
    asyncio.run(render([(p, p.replace('.svg', '.png'), W, H, False)]))
    print(p)
