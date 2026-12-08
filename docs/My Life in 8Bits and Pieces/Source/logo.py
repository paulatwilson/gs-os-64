"""Draws the channel logo, its icon, and renders PNGs."""
import sys, os, asyncio
from brand import *

OUT = os.path.join(HERE, 'out')
os.makedirs(OUT, exist_ok=True)

WORD = 'Kare.64'
SMALL = 'Kare.64'


def wordmark(uid, cx, top, width, light=WHITE, shadow=True):
    """'my life in / 8-bits / & pieces' stacked, centred on cx, fitted to width.
    Returns (svg, height)."""
    # the big line sets the scale
    big = '8-bits'
    b, adv = text_bounds(WORD, big, 1000, track=0.02)
    bw = b[2] - b[0]
    s_big = 1000 * width / bw
    capb = -b[1] * s_big / 1000                     # height above baseline
    # small lines: same width as each other, about 0.62 of the big line
    l1, l3 = 'my life in', '& pieces'
    b1, _ = text_bounds(SMALL, l1, 1000, 0.04)
    b3, _ = text_bounds(SMALL, l3, 1000, 0.04)
    s_small = 1000 * width * 0.98 / max(b1[2] - b1[0], b3[2] - b3[0])
    s_small = min(s_small, s_big * 0.42)
    asc1 = -b1[1] * s_small / 1000
    gap = s_big * 0.10
    y1 = top + asc1
    yb = y1 + gap + capb + s_small * 0.08
    desc_big = b[3] * s_big / 1000
    asc3 = -b3[1] * s_small / 1000
    y3 = yb + desc_big + gap + asc3
    out = []

    def line(text, fsize, y, track, fill, sh=None):
        bb, _ = text_bounds(SMALL if fsize != s_big else WORD, text, fsize, track)
        x = cx - (bb[0] + bb[2]) / 2
        d, _ = text_path(SMALL if fsize != s_big else WORD, text, fsize, x, y, track)
        r = ''
        if sh:
            r += f'<path d="{d}" fill="{sh}" transform="translate({fsize * 0.035:.1f},{fsize * 0.035:.1f})"/>'
        r += f'<path d="{d}" fill="{fill}"/>'
        return r, d, bb, x

    s1, *_ = line(l1, s_small, y1, 0.04, light)
    out.append(s1)
    # big line: a hard shadow, then rainbow bands clipped to the letters
    bb, _ = text_bounds(WORD, big, s_big, 0.02)
    x = cx - (bb[0] + bb[2]) / 2
    d, _ = text_path(WORD, big, s_big, x, yb, 0.02)
    if shadow:
        off = s_big * 0.045
        out.append(f'<path d="{d}" fill="#000" opacity="0.55" transform="translate({off:.1f},{off:.1f})"/>')
    out.append(f'<clipPath id="wm{uid}"><path d="{d}"/></clipPath>')
    top_b = yb + bb[1]
    out.append(f'<g clip-path="url(#wm{uid})">' + stripes(x + bb[0] - 4, top_b, bb[2] - bb[0] + 8, bb[3] - bb[1]) + '</g>')
    s3, *_ = line(l3, s_small, y3, 0.04, light)
    out.append(s3)
    height = y3 + b3[3] * s_small / 1000 - top
    return ''.join(out), height


def logo_square(size=2000, bg=INK, frame=True):
    W = H = size
    k = size / 2000
    parts = []
    if frame:
        # rounded dark tile with a thin rainbow pinstripe frame, like a GS/OS window
        parts.append(f'<rect x="{40*k}" y="{40*k}" width="{W-80*k}" height="{H-80*k}" rx="{90*k}" fill="#181822"/>')
        sw = 9 * k
        for i, c in enumerate(RAINBOW):
            inset = 40 * k + i * sw + sw / 2
            parts.append(f'<rect x="{inset:.1f}" y="{inset:.1f}" width="{W-2*inset:.1f}" height="{H-2*inset:.1f}" '
                         f'rx="{max(10, 90*k - i*sw):.1f}" fill="none" stroke="{c}" stroke-width="{sw+0.5:.1f}"/>')
    chip_svg = chip('L', w=900 * k, h=320 * k)
    parts.append(f'<g transform="translate({960*k},{500*k}) rotate(-21)">{chip_svg}</g>')
    wm, hgt = wordmark('L', 1000 * k, 960 * k, 1380 * k)
    parts.append(wm)
    return svg(W, H, ''.join(parts), bg=bg, title='My Life in 8-Bits and Pieces')


def icon(size=1000, bg=INK):
    """Just the chip, for profile pictures (shown in a circle)."""
    k = size / 1000
    chip_svg = chip('I', w=700 * k, h=260 * k)
    body = f'<g transform="translate({500*k},{530*k}) rotate(-21)">{chip_svg}</g>'
    return svg(size, size, body, bg=bg, title='My Life in 8-Bits and Pieces')


async def render(pairs):
    from playwright.async_api import async_playwright
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome')
        for svgfile, png, w, h, transparent in pairs:
            pg = await b.new_page(viewport={'width': w, 'height': h})
            await pg.goto('file://' + svgfile)
            await pg.screenshot(path=png, omit_background=transparent)
            await pg.close()
        await b.close()


def write(name, s):
    p = os.path.join(OUT, name)
    open(p, 'w').write(s)
    return p


if __name__ == '__main__':
    jobs = []
    p = write('logo.svg', logo_square())
    jobs.append((p, p.replace('.svg', '.png'), 2000, 2000, False))
    p = write('logo-transparent.svg', logo_square(bg=None, frame=False))
    jobs.append((p, p.replace('.svg', '.png'), 2000, 2000, True))
    p = write('icon.svg', icon())
    jobs.append((p, p.replace('.svg', '.png'), 1000, 1000, False))
    asyncio.run(render(jobs))
    print('done')
