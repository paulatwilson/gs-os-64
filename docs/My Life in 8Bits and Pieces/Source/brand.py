"""My Life in 8-Bits & Pieces: shared brand drawing.

Everything is plain SVG, with text turned into outlines from GS/OS 64's own
fonts, so the files open anywhere without the fonts installed.
"""
from fontTools.ttLib import TTFont
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.boundsPen import BoundsPen
import math, os

HERE = os.path.dirname(os.path.abspath(__file__))

# GS/OS 64 palette, top stripe first (as on the badge)
RAINBOW = ['#61BB46', '#FDB827', '#F5821F', '#E03A3E', '#963D97', '#009DDC']
GREEN, YELLOW, ORANGE, RED, PURPLE, BLUE = RAINBOW
INK = '#101016'        # background
BODY = '#3a3a46'       # disk / chip body
BODY_HI = '#4a4a58'
PIN = '#9aa0a8'        # shutter grey
PIN_DK = '#6c7078'
WHITE = '#f1f0ed'

_fonts = {}


def font(name):
    if name not in _fonts:
        _fonts[name] = TTFont(os.path.join(HERE, name + '.ttf'))
    return _fonts[name]


def text_path(fontname, text, size, x=0, y=0, track=0.0):
    """Outline of `text` with its baseline at y, starting at x.
    track is extra space between letters, in ems. Returns (d, width)."""
    f = font(fontname)
    gs = f.getGlyphSet()
    cmap = f.getBestCmap()
    upm = f['head'].unitsPerEm
    s = size / upm
    pen = SVGPathPen(gs)
    cx = 0.0
    for i, ch in enumerate(text):
        g = cmap.get(ord(ch))
        if g is None:
            continue
        tp = TransformPen(pen, (s, 0, 0, -s, x + cx, y))
        gs[g].draw(tp)
        cx += gs[g].width * s
        if i < len(text) - 1:
            cx += track * size
    return pen.getCommands(), cx


def text_bounds(fontname, text, size, track=0.0):
    f = font(fontname)
    gs = f.getGlyphSet()
    cmap = f.getBestCmap()
    s = size / f['head'].unitsPerEm
    bp = BoundsPen(gs)
    cx = 0.0
    for i, ch in enumerate(text):
        g = cmap[ord(ch)]
        gs[g].draw(TransformPen(bp, (s, 0, 0, -s, cx, 0)))
        cx += gs[g].width * s + (track * size if i < len(text) - 1 else 0)
    return bp.bounds, cx   # (xmin, ymin, xmax, ymax) with y down from baseline


def stripes(x, y, w, h, colours=RAINBOW, gap=0.0):
    """Six hard bands filling a box, top to bottom."""
    n = len(colours)
    bh = h / n
    out = []
    for i, c in enumerate(colours):
        out.append(f'<rect x="{x:.2f}" y="{y + i * bh:.2f}" width="{w:.2f}" '
                   f'height="{bh - gap + (0.6 if gap == 0 else 0):.2f}" fill="{c}"/>')
    return ''.join(out)


def chip(uid, w=520, h=190, pins=8, crumbs=True, bite_r=None, bite_fill=None):
    # bite_fill: any true value draws the Ink-safe way (no mask)
    """The channel's chip: a DIP chip drawn the GS/OS badge's way.
    Dark body, six-stripe rainbow label, a round bite from the top-right
    corner, and the bitten-off pieces (rainbow crumbs) tumbling away.
    Drawn centred on 0,0, unrotated. Returns SVG."""
    r = 16
    bite_r = bite_r or h * 0.62
    bx, by = w / 2, -h / 2          # bite centre: the top-right corner
    left, top = -w / 2, -h / 2
    if bite_fill:
        # no mask (Ink has none): the body's own outline has the bite cut out
        # with an arc, the way the system badge's path does it
        bl = bx - bite_r
        bt = top + bite_r
        notch = (f'M{left + r:.1f} {top:.1f} H{bl:.1f} A{bite_r:.1f} {bite_r:.1f} 0 0 0 {bx:.1f} {bt:.1f} '
                 f'V{-top - r:.1f} Q{bx:.1f} {-top:.1f} {bx - r:.1f} {-top:.1f} H{left + r:.1f} '
                 f'Q{left:.1f} {-top:.1f} {left:.1f} {-top - r:.1f} V{h * 0.11:.1f} A{h * 0.11:.1f} {h * 0.11:.1f} 0 0 0 {left:.1f} {-h * 0.11:.1f} '
                 f'V{top + r:.1f} Q{left:.1f} {top:.1f} {left + r:.1f} {top:.1f} Z')
        out = [f'<defs><clipPath id="body{uid}"><path d="{notch}"/></clipPath></defs>']
    else:
        out = [f'<defs><mask id="bite{uid}"><rect x="{left - 200}" y="{top - 200}" '
           f'width="{w + 400}" height="{h + 400}" fill="#fff"/>'
           f'<circle cx="{bx:.1f}" cy="{by:.1f}" r="{bite_r:.1f}" fill="#000"/></mask>'
           f'<clipPath id="body{uid}"><rect x="{left}" y="{top}" width="{w}" height="{h}" rx="{r}"/></clipPath></defs>']
    # legs: on both long sides, like a 40-pin DIP seen from above
    pitch = w / (pins + 0.5)
    leg_w = pitch * 0.42
    leg_l = h * 0.20
    legs = []
    for i in range(pins):
        lx = left + pitch * (i + 0.75) - leg_w / 2
        for side in (-1, 1):
            # a leg the bite reaches is gone altogether
            ex = lx + leg_w / 2
            ey = top - leg_l if side < 0 else top + h + leg_l
            if (ex - bx) ** 2 + (ey - by) ** 2 < (bite_r + leg_w) ** 2:
                continue
            if side < 0:
                ly = top - leg_l
            else:
                ly = top + h
            legs.append(f'<rect x="{lx:.1f}" y="{ly:.1f}" width="{leg_w:.1f}" height="{leg_l + 2:.1f}" '
                        f'rx="{leg_w * 0.18:.1f}" fill="{PIN}"/>')
            # the bend: a darker band near the body
            by2 = ly + (leg_l * 0.62 if side < 0 else 2)
            legs.append(f'<rect x="{lx:.1f}" y="{by2:.1f}" width="{leg_w:.1f}" height="{leg_l * 0.38:.1f}" fill="{PIN_DK}"/>')
    out.append('<g>' if bite_fill else f'<g mask="url(#bite{uid})">')
    out.append(''.join(legs))
    out.append(f'<g clip-path="url(#body{uid})">')
    out.append(f'<rect x="{left}" y="{top}" width="{w}" height="{h}" fill="{BODY}"/>')
    # top bevel line
    out.append(f'<rect x="{left}" y="{top}" width="{w}" height="{h * 0.06:.1f}" fill="{BODY_HI}"/>')
    # rainbow label, the badge's proportions: lower part of the body
    lt = top + h * 0.36
    out.append(stripes(left + h * 0.24, lt, w - h * 0.24, h * 0.54))
    out.append('</g>')
    # orientation notch on the left end, and the pin-1 dot
    if not bite_fill:
        out.append(f'<circle cx="{left}" cy="0" r="{h * 0.11:.1f}" fill="{INK}"/>')
    out.append(f'<circle cx="{left + h * 0.17:.1f}" cy="{top + h * 0.18:.1f}" r="{h * 0.045:.1f}" fill="{INK}" opacity="0.8"/>')
    out.append('</g>')
    if crumbs:
        # pieces: rainbow crumbs falling out of the bite, biggest first
        # (x, y) in bite radii from the bite's centre; y down. Inside the bitten
        # space first, then tumbling out to the right and down.
        pts = [(-0.30, 0.42, 0.20, 0, 18), (0.12, 0.62, 0.16, 2, -14), (0.42, 0.30, 0.13, 3, 30),
               (0.62, 0.78, 0.11, 5, -24), (0.86, 0.46, 0.085, 1, 12), (0.98, 1.02, 0.065, 4, 40)]
        for fx, fy, fs, ci, rot in pts:
            cx = bx + fx * bite_r
            cy = by + fy * bite_r
            s = fs * h
            out.append(f'<rect x="{cx - s / 2:.1f}" y="{cy - s / 2:.1f}" width="{s:.1f}" height="{s:.1f}" '
                       f'rx="{s * 0.12:.1f}" fill="{RAINBOW[ci]}" transform="rotate({rot} {cx:.1f} {cy:.1f})"/>')
    return ''.join(out)


def svg(w, h, body, bg=INK, title=''):
    bgr = f'<rect width="{w}" height="{h}" fill="{bg}"/>' if bg else ''
    t = f'<title>{title}</title>' if title else ''
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" '
            f'viewBox="0 0 {w} {h}">{t}{bgr}{body}</svg>')
