"""The channel's GS/OS 64 desktop picture: the banner's lockup with Scout.

Only what Ink's SVG reader draws: shapes, paths, transforms, clip paths,
gradients, fill and stroke with opacity. It refuses masks, text, dashes,
patterns and even-odd fills, so the words are outlines and the chip's bite
is cut into its outline with an arc.

    python3 wallpaper.py OUT.svg
"""
import re, sys, random
from brand import *
from logo import wordmark
from banners import pinstripes
import characters

W, H = 1920, 1080
BG = '#1c1c24'          # the same as the other desktop pictures


def tagline(cx, y, size, text='A homebrew OS  ·  retro people  ·  8-bit games'):
    b, _ = text_bounds('Ada.64', text, size, 0.02)
    d, _ = text_path('Ada.64', text, size, cx - (b[0] + b[2]) / 2, y, 0.02)
    return f'<path d="{d}" fill="#9a9aae"/>'


def picture():
    rng = random.Random(8)
    p = []
    # twinkles, kept out of the middle and off the right-hand icon column
    for _ in range(60):
        x, y = rng.uniform(40, W - 280), rng.uniform(60, H - 40)
        if 80 < y < 980:
            continue
        s = rng.choice([3, 3, 4])
        p.append(f'<path d="M{x:.0f} {y - s:.0f}h{s}v{s}h{s}v{s}h{-s}v{s}h{-s}v{-s}h{-s}v{-s}h{s}z" '
                 f'fill="#ffffff" fill-opacity="{rng.uniform(0.2, 0.6):.2f}"/>')
    # the banner's pinstripes, above and below
    p.append(pinstripes(92, 0, W, sw=12, space=10))
    p.append(pinstripes(836, 0, W, sw=12, space=10))
    # the lockup: chip on the left, the words on the right
    k = 1180 / 1600
    cw = 640 * k
    p.append(f'<g transform="translate({860 - 590 + 360 * k:.1f} {540:.1f}) rotate(-21)">'
             + chip('W', w=cw, h=cw * 0.36, bite_fill=BG) + '</g>')
    wm_w = 760 * k
    _, hgt = wordmark('m', 0, 0, wm_w)
    wm, _ = wordmark('W', 860 + 590 - wm_w / 2, 500 - hgt / 2, wm_w)
    p.append(wm)
    p.append(tagline(860, 770, 34))
    # Scout, waving, standing on the lower stripes
    s = 2.5
    p.append(f'<g transform="translate({1500} {836 - 130 * s:.0f}) scale({s})">'
             + characters.scout('wave', 'ws') + '</g>')
    body = ''.join(p)
    # every clip path into one <defs> at the top
    clips = re.findall(r'<clipPath .*?</clipPath>', body, re.S)
    body = re.sub(r'<clipPath .*?</clipPath>', '', body, flags=re.S)
    body = body.replace('<defs></defs>', '')
    label = '8-Bits and Pieces'
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" '
            f'aria-label="{label}">\n<title>{label}</title>\n<defs><linearGradient id="sky" x1="0" y1="0" x2="0" y2="1">'
            f'<stop offset="0" stop-color="#15151c"/><stop offset="0.55" stop-color="#221c30"/>'
            f'<stop offset="1" stop-color="#2c1a33"/></linearGradient>{"".join(clips)}</defs>\n'
            f'<rect width="{W}" height="{H}" fill="url(#sky)"/>\n{body}\n</svg>\n')


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'out/12-eight-bits-and-pieces.svg'
    t = picture()
    for bad in ('<mask', '<text', 'dasharray', 'evenodd', '<pattern', '<use'):
        assert bad not in t, bad
    open(out, 'w').write(t)
    print(out, len(t) // 1024, 'KB')
