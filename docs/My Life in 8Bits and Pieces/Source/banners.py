"""Banners and profile pictures, sized for each site."""
import asyncio, os
from brand import *
from logo import wordmark, render, write, OUT, icon, logo_square

TAG = 'A homebrew OS  ·  retro people  ·  8-bit games'


def tagline(cx, y, size, text=TAG, fill='#c8c8d4', anchor='middle'):
    b, _ = text_bounds('Ada.64', text, size, 0.02)
    x = cx - (b[0] + b[2]) / 2 if anchor == 'middle' else cx
    d, _ = text_path('Ada.64', text, size, x, y, 0.02)
    return f'<path d="{d}" fill="{fill}"/>'


def pinstripes(y, x0, x1, gap_x0=None, gap_x1=None, sw=10, space=8):
    """GS/OS title-bar pinstripes, with an optional gap for a title."""
    out = []
    for i, c in enumerate(RAINBOW):
        yy = y + i * (sw + space)
        if gap_x0 is None:
            out.append(f'<rect x="{x0}" y="{yy}" width="{x1-x0}" height="{sw}" rx="{sw/2}" fill="{c}"/>')
        else:
            out.append(f'<rect x="{x0}" y="{yy}" width="{gap_x0-x0}" height="{sw}" rx="{sw/2}" fill="{c}"/>')
            out.append(f'<rect x="{gap_x1}" y="{yy}" width="{x1-gap_x1}" height="{sw}" rx="{sw/2}" fill="{c}"/>')
    return ''.join(out)


def dots(w, h, step=48, r=2.2, fill='#24243a'):
    return (f'<defs><pattern id="dots" width="{step}" height="{step}" patternUnits="userSpaceOnUse">'
            f'<circle cx="{step/2}" cy="{step/2}" r="{r}" fill="{fill}"/></pattern></defs>'
            f'<rect width="{w}" height="{h}" fill="url(#dots)"/>')


def lockup(uid, cx, cy, width):
    """Chip on the left, stacked wordmark on the right, centred on cx, cy."""
    k = width / 1600
    chip_w = 640 * k
    ch = chip(uid, w=chip_w, h=chip_w * 0.36)
    wm_w = 760 * k
    # measure wordmark height by drawing it once
    _, hgt = wordmark(uid + 'm', 0, 0, wm_w, shadow=True)
    wm, _ = wordmark(uid, cx + width / 2 - wm_w / 2, cy - hgt / 2, wm_w)
    chip_cx = cx - width / 2 + 360 * k
    return f'<g transform="translate({chip_cx:.1f},{cy + 10*k:.1f}) rotate(-21)">{ch}</g>' + wm


def youtube():
    W, H = 2560, 1440
    sx0, sx1 = (W - 1546) / 2, (W + 1546) / 2       # safe on every device
    sy0, sy1 = (H - 423) / 2, (H + 423) / 2
    p = [dots(W, H)]
    # pinstripes above and below the safe strip, full width for the TV view
    p.append(pinstripes(sy0 - 150, 0, W, sw=12, space=10))
    p.append(pinstripes(sy1 + 46, 0, W, sw=12, space=10))
    p.append(lockup('Y', W / 2 - 30, sy0 + 26 + 153, 1060))   # wordmark top 26 px inside the desktop strip
    p.append(tagline(W / 2, sy1 - 10, 34))
    return svg(W, H, ''.join(p), title='My Life in 8-Bits and Pieces: YouTube banner')


def bluesky():
    W, H = 3000, 1000
    p = [dots(W, H)]
    p.append(pinstripes(70, 0, W, sw=12, space=10))
    p.append(pinstripes(H - 70 - 6 * 22 + 10, 0, W, sw=12, space=10))
    # the avatar sits bottom-left, so keep the lockup centre-right
    p.append(lockup('B', W / 2 + 260, H / 2 - 40, 1500))
    p.append(tagline(W / 2 + 260, H / 2 + 300, 46))
    return svg(W, H, ''.join(p), title='My Life in 8-Bits and Pieces: Bluesky banner')


def square_post():
    """For Instagram (which has no banner): a 1080 square to pin first."""
    return logo_square(1080)


if __name__ == '__main__':
    jobs = []
    for name, s, w, h in [('banner-youtube.svg', youtube(), 2560, 1440),
                          ('banner-bluesky.svg', bluesky(), 3000, 1000),
                          ('instagram-post.svg', square_post(), 1080, 1080)]:
        p = write(name, s)
        jobs.append((p, p.replace('.svg', '.png'), w, h, False))
    for name, size in [('profile-youtube.svg', 800), ('profile-bluesky.svg', 1000), ('profile-instagram.svg', 320)]:
        p = write(name, icon(size))
        jobs.append((p, p.replace('.svg', '.png'), size, size, False))
    asyncio.run(render(jobs))
    print('ok')
