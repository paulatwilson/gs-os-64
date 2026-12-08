"""svg.py: a small SVG writer for Little Foxcroft's pictures.

Only what Ink's reader takes (userland/ink/svg.c): shapes, paths, fills,
strokes, opacity, transforms, clips and gradients defined before use.
No text, no dashes, no filters, no even-odd fills.
"""
import math, random


def f(v):
    s = f'{v:.2f}'.rstrip('0').rstrip('.')
    return '0' if s in ('-0', '') else s


def pts(points):
    return ' '.join(f'{f(x)},{f(y)}' for x, y in points)


class Svg:
    ngrad = 0                    # shared, so ids never clash when one picture is grouped into another
    def __init__(self, w, h, vx=0, vy=0):
        self.w, self.h, self.vx, self.vy = w, h, vx, vy
        self.defs, self.body = [], []
        self.count = 0

    # ---- gradients ----
    def linear(self, stops, x1=0, y1=0, x2=0, y2=1, user=False):
        Svg.ngrad += 1
        gid = f'g{Svg.ngrad}'
        units = ' gradientUnits="userSpaceOnUse"' if user else ''
        s = ''.join(f'<stop offset="{f(o)}" stop-color="{c}"' + (f' stop-opacity="{f(a)}"' if a != 1 else '') + '/>'
                    for o, c, a in [(st + (1,))[:3] for st in stops])
        self.defs.append(f'<linearGradient id="{gid}" x1="{f(x1)}" y1="{f(y1)}" x2="{f(x2)}" y2="{f(y2)}"{units}>{s}</linearGradient>')
        return f'url(#{gid})'

    def radial(self, stops, cx=.5, cy=.5, r=.5, user=False):
        Svg.ngrad += 1
        gid = f'g{Svg.ngrad}'
        units = ' gradientUnits="userSpaceOnUse"' if user else ''
        s = ''.join(f'<stop offset="{f(o)}" stop-color="{c}"' + (f' stop-opacity="{f(a)}"' if a != 1 else '') + '/>'
                    for o, c, a in [(st + (1,))[:3] for st in stops])
        self.defs.append(f'<radialGradient id="{gid}" cx="{f(cx)}" cy="{f(cy)}" r="{f(r)}"{units}>{s}</radialGradient>')
        return f'url(#{gid})'

    # ---- shapes ----
    def _paint(self, fill, op, stroke=None, sw=None, extra=''):
        a = f' fill="{fill}"' if fill else ' fill="none"'
        if op is not None and op < 1:
            a += f' opacity="{f(op)}"'
        if stroke:
            a += f' stroke="{stroke}" stroke-width="{f(sw or 1)}" stroke-linecap="round" stroke-linejoin="round"'
        return a + extra

    def add(self, s):
        self.body.append(s)
        self.count += 1

    def rect(self, x, y, w, h, fill, op=None, rx=0, **k):
        r = f' rx="{f(rx)}"' if rx else ''
        self.add(f'<rect x="{f(x)}" y="{f(y)}" width="{f(w)}" height="{f(h)}"{r}{self._paint(fill, op, k.get("stroke"), k.get("sw"))}/>')

    def circle(self, cx, cy, r, fill, op=None, **k):
        self.add(f'<circle cx="{f(cx)}" cy="{f(cy)}" r="{f(r)}"{self._paint(fill, op, k.get("stroke"), k.get("sw"))}/>')

    def ellipse(self, cx, cy, rx, ry, fill, op=None, **k):
        self.add(f'<ellipse cx="{f(cx)}" cy="{f(cy)}" rx="{f(rx)}" ry="{f(ry)}"{self._paint(fill, op, k.get("stroke"), k.get("sw"))}/>')

    def poly(self, points, fill, op=None, **k):
        self.add(f'<polygon points="{pts(points)}"{self._paint(fill, op, k.get("stroke"), k.get("sw"))}/>')

    def path(self, d, fill, op=None, **k):
        self.add(f'<path d="{d}"{self._paint(fill, op, k.get("stroke"), k.get("sw"))}/>')

    def line(self, x1, y1, x2, y2, stroke, sw=1, op=None):
        o = f' opacity="{f(op)}"' if op is not None and op < 1 else ''
        self.add(f'<line x1="{f(x1)}" y1="{f(y1)}" x2="{f(x2)}" y2="{f(y2)}" stroke="{stroke}" stroke-width="{f(sw)}" stroke-linecap="round"{o}/>')

    def polyline(self, points, stroke, sw=1, op=None):
        o = f' opacity="{f(op)}"' if op is not None and op < 1 else ''
        self.add(f'<polyline points="{pts(points)}" fill="none" stroke="{stroke}" stroke-width="{f(sw)}" stroke-linecap="round" stroke-linejoin="round"{o}/>')

    def smooth(self, points, fill, op=None, closed=True, **k):
        """A smooth closed shape through the points (Catmull-Rom as cubics)."""
        self.path(smooth_d(points, closed), fill, op, **k)

    def clip(self, d):
        Svg.ngrad += 1
        cid = f'c{Svg.ngrad}'
        self.defs.append(f'<clipPath id="{cid}"><path d="{d}"/></clipPath>')
        return cid

    def group(self, inner, transform=None, op=None, clip=None):
        t = f' transform="{transform}"' if transform else ''
        if clip:
            t += f' clip-path="url(#{clip})"'
        o = f' opacity="{f(op)}"' if op is not None and op < 1 else ''
        self.add(f'<g{t}{o}>' + ''.join(inner.body) + '</g>')
        self.defs.extend(inner.defs)
        self.count += inner.count

    def text(self):
        d = f'<defs>{"".join(self.defs)}</defs>' if self.defs else ''
        return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{f(self.w)}" height="{f(self.h)}" '
                f'viewBox="{f(self.vx)} {f(self.vy)} {f(self.w)} {f(self.h)}">{d}{"".join(self.body)}</svg>\n')

    def save(self, path):
        t = self.text()
        assert len(t) < 1_000_000, (path, len(t))
        assert self.count < 8000, (path, self.count)
        open(path, 'w').write(t)


def smooth_d(p, closed=True, t=0.5):
    n = len(p)
    if n < 3:
        return 'M' + ' L'.join(f'{f(x)},{f(y)}' for x, y in p)
    d = f'M{f(p[0][0])},{f(p[0][1])}'
    rng = range(n) if closed else range(n - 1)
    for i in rng:
        p0 = p[(i - 1) % n] if closed or i > 0 else p[0]
        p1 = p[i]
        p2 = p[(i + 1) % n]
        p3 = p[(i + 2) % n] if closed or i + 2 < n else p2
        c1 = (p1[0] + (p2[0] - p0[0]) * t / 3, p1[1] + (p2[1] - p0[1]) * t / 3)
        c2 = (p2[0] - (p3[0] - p1[0]) * t / 3, p2[1] - (p3[1] - p1[1]) * t / 3)
        d += f' C{f(c1[0])},{f(c1[1])} {f(c2[0])},{f(c2[1])} {f(p2[0])},{f(p2[1])}'
    return d + (' Z' if closed else '')


def blob(cx, cy, r, n=9, jag=0.18, rnd=random, squash=1.0):
    pts_ = []
    for i in range(n):
        a = 2 * math.pi * i / n + rnd.uniform(-.2, .2)
        rr = r * (1 + rnd.uniform(-jag, jag))
        pts_.append((cx + math.cos(a) * rr, cy + math.sin(a) * rr * squash))
    return pts_


def limb(a, b, wa, wb):
    """A tapered limb from joint a (width wa) to joint b (width wb), as a polygon."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    L = math.hypot(dx, dy) or 1
    nx, ny = -dy / L, dx / L
    return [(a[0] + nx * wa / 2, a[1] + ny * wa / 2), (b[0] + nx * wb / 2, b[1] + ny * wb / 2),
            (b[0] - nx * wb / 2, b[1] - ny * wb / 2), (a[0] - nx * wa / 2, a[1] - ny * wa / 2)]


def mix(c1, c2, t):
    a = [int(c1[i:i + 2], 16) for i in (1, 3, 5)]
    b = [int(c2[i:i + 2], 16) for i in (1, 3, 5)]
    return '#' + ''.join(f'{round(a[i] + (b[i] - a[i]) * t):02x}' for i in range(3))
