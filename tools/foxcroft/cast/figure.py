"""figure.py: the rig behind Little Foxcroft's people.

A figure is built in three dimensions, in centimetres, and turned to any
of eight views, so every view and every walking frame is the same person.

- A Form is a body part made of stacked oval slices (a torso, a skirt, a
  head, a mass of hair). Its outline, and patches and lines drawn on its
  surface (a lapel, an eye, a strap), are worked out for the view.
- A capsule is a limb between two joints, with its own thickness along
  its length.
- Light comes from the upper left of the picture, warm; shade is cool.

All of it comes out as plain SVG that Ink reads: paths, gradients,
opacity, clips. No text, filters, dashes or even-odd fills (svg.py).

Character space: x is the figure's own left, y is up, z is forwards.
The camera sits a little above, as in a Sierra room, so hems curve and
the nearer foot sits lower in the picture.
"""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))   # svg.py is next door
import math
from svg import Svg, f, mix

PITCH = 0.20                       # sin of the camera's height
LIGHT, DARK = '#fff0cc', '#22183a'
STEP = 1.25                        # cm between slices
INK_W = 0.55                       # outline width, cm

VIEWS = [('front', 0), ('front-right', 45), ('right', 90), ('back-right', 135),
         ('back', 180), ('back-left', 225), ('left', 270), ('front-left', 315)]


def tones(c, k=1.0, dark=DARK):
    return mix(c, LIGHT, .30 * k), c, mix(c, dark, .28 * k), mix(c, dark, .46 * k)


def ink(c, k=.6):
    return mix(c, '#1a1024', k)


class View:
    def __init__(self, deg):
        self.deg = deg % 360
        self.t = math.radians(deg)
        self.c, self.s = math.cos(self.t), math.sin(self.t)
        self.warp = None

    def p(self, X, Y, Z):
        """Character space to (picture x, picture y, depth towards us)."""
        if self.warp and Y > self.warp[0]:              # the body bent forward from the hips
            Z += self.warp[1] * (Y - self.warp[0])
            Y -= self.warp[1] ** 2 * .5 * (Y - self.warp[0])
        d = Z * self.c - X * self.s
        return (X * self.c + Z * self.s, -(Y - d * PITCH), d)


def _hermite(xs, ys, x):
    """Smooth curve through (xs, ys), xs rising."""
    n = len(xs)
    if x <= xs[0]:
        return ys[0]
    if x >= xs[-1]:
        return ys[-1]
    i = max(k for k in range(n - 1) if xs[k] <= x)
    h = xs[i + 1] - xs[i]
    t = (x - xs[i]) / h

    def slope(k):
        if k == 0:
            return (ys[1] - ys[0]) / (xs[1] - xs[0])
        if k == n - 1:
            return (ys[-1] - ys[-2]) / (xs[-1] - xs[-2])
        a = (ys[k] - ys[k - 1]) / (xs[k] - xs[k - 1])
        b = (ys[k + 1] - ys[k]) / (xs[k + 1] - xs[k])
        return 0 if a * b <= 0 else 2 * a * b / (a + b)      # no overshoot
    m0, m1 = slope(i), slope(i + 1)
    return ((2 * t**3 - 3 * t**2 + 1) * ys[i] + (t**3 - 2 * t**2 + t) * h * m0 +
            (-2 * t**3 + 3 * t**2) * ys[i + 1] + (t**3 - t**2) * h * m1)


class Form:
    """Stacked oval slices: (y, rx, rz, cz, cx), the last two optional."""

    def __init__(self, secs, at=(0, 0, 0), yaw=0, shear=(0, 0), pivot=None, step=STEP, scale=1.0, about=None):
        secs = sorted(tuple(s) + (0,) * (5 - len(s)) for s in secs)
        self.y0, self.y1 = secs[0][0], secs[-1][0]
        self.at, self.yaw, self.shear = at, math.radians(yaw), shear
        self.pivot = self.y0 if pivot is None else pivot
        self.k, self.about = scale, (self.y0 if about is None else about)   # the whole part made bigger
        n = max(2, int(math.ceil((self.y1 - self.y0) / step)))
        self.ys = [self.y0 + (self.y1 - self.y0) * i / n for i in range(n + 1)]
        ky = [s[0] for s in secs]
        self.rows = []
        for y in self.ys:
            rx, rz, cz, cx = (_hermite(ky, [s[k] for s in secs], y) for k in (1, 2, 3, 4))
            self.rows.append((cx, cz, max(rx, .05), max(rz, .05)))

    def sec(self, y):
        y = min(max(y, self.y0), self.y1)
        t = (y - self.y0) / (self.y1 - self.y0) * (len(self.ys) - 1)
        i = min(int(t), len(self.ys) - 2)
        u = t - i
        a, b = self.rows[i], self.rows[i + 1]
        return tuple(a[k] + (b[k] - a[k]) * u for k in range(4))

    def pt(self, v, y, phi, out=0.0):
        """A point on the surface at height y, phi degrees round from the front
        (90: the figure's left), 'out' cm proud of it."""
        cx, cz, rx, rz = self.sec(y)
        ph = math.radians(phi)
        x = cx + (rx + out) * math.sin(ph) + self.shear[0] * (y - self.pivot)
        z = cz + (rz + out) * math.cos(ph) + self.shear[1] * (y - self.pivot)
        c, s = math.cos(self.yaw), math.sin(self.yaw)
        x, z, y = x * self.k, z * self.k, self.about + (y - self.about) * self.k
        return v.p(self.at[0] + x * c + z * s, self.at[1] + y, self.at[2] - x * s + z * c)

    def phi0(self, v, y):
        """The surface we can see at height y runs from phi0-180 to phi0."""
        cx, cz, rx, rz = self.sec(y)
        a = v.t + self.yaw
        return math.degrees(math.atan2(rx * math.cos(a), rz * math.sin(a)))

    def facing(self, v, y, phi):
        """How squarely the surface there faces us: 1 full on, 0 edge on, below 0 hidden."""
        cx, cz, rx, rz = self.sec(y)
        a, ph = v.t + self.yaw, math.radians(phi)
        nx, nz = math.sin(ph) / rx, math.cos(ph) / rz
        L = math.hypot(nx, nz) or 1
        return (nz * math.cos(a) - nx * math.sin(a)) / L

    def outline(self, v, y0=None, y1=None):
        y0 = self.y0 if y0 is None else y0
        y1 = self.y1 if y1 is None else y1
        ys = [y0] + [y for y in self.ys if y0 < y < y1] + [y1]
        left = [self.pt(v, y, self.phi0(v, y) - 180) for y in ys]
        right = [self.pt(v, y, self.phi0(v, y)) for y in ys]
        pt, pb = self.phi0(v, y1), self.phi0(v, y0)
        top = [self.pt(v, y1, pt + 180 - 180 * k / 10) for k in range(1, 10)]
        bot = [self.pt(v, y0, pb - 180 * k / 10) for k in range(1, 10)]
        return [(p[0], p[1]) for p in left + top + right[::-1] + bot]

    def span(self, v):
        xs = [p[0] for p in self.outline(v)]
        return min(xs), max(xs)

    def depth(self, v, y=None):
        return self._centre(v, (self.y0 + self.y1) / 2 if y is None else y)[2]

    def _centre(self, v, y):
        cx, cz, rx, rz = self.sec(y)
        x = cx + self.shear[0] * (y - self.pivot)
        z = cz + self.shear[1] * (y - self.pivot)
        c, s = math.cos(self.yaw), math.sin(self.yaw)
        x, z, y = x * self.k, z * self.k, self.about + (y - self.about) * self.k
        return v.p(self.at[0] + x * c + z * s, self.at[1] + y, self.at[2] - x * s + z * c)

    def band(self, v, y0, y1):
        """All we can see of the surface between two heights."""
        y0, y1 = max(y0, self.y0), min(y1, self.y1)
        ys = [y0] + [y for y in self.ys if y0 < y < y1] + [y1]
        left = [self.pt(v, y, self.phi0(v, y) - 180) for y in ys]
        right = [self.pt(v, y, self.phi0(v, y)) for y in ys]
        pt, pb = self.phi0(v, y1), self.phi0(v, y0)
        top = [self.pt(v, y1, pt - 180 + 180 * k / 10) for k in range(1, 10)]
        bot = [self.pt(v, y0, pb - 180 * k / 10) for k in range(1, 10)]
        return [(p[0], p[1]) for p in left + top + right[::-1] + bot]

    def region(self, v, y0, y1, lo, hi, step=None):
        """The part we can see of a patch running from lo to hi degrees
        (numbers, or functions of y) between two heights: a list of polygons."""
        flo = lo if callable(lo) else (lambda y: lo)
        fhi = hi if callable(hi) else (lambda y: hi)
        y0, y1 = max(y0, self.y0), min(y1, self.y1)
        if y1 <= y0:
            return []
        n = max(2, int(math.ceil((y1 - y0) / (step or STEP))))
        ys = [y0 + (y1 - y0) * i / n for i in range(n + 1)]
        polys = []
        for k in (-360, 0, 360):
            run = []
            for y in ys + [None]:
                ok = False
                if y is not None:
                    b = self.phi0(v, y)
                    l, h = max(flo(y) + k, b - 180), min(fhi(y) + k, b)
                    ok = h - l > .4
                if ok:
                    run.append((y, l, h))
                elif run:
                    if len(run) > 1:
                        polys.append(self._strip(v, run))
                    run = []
        return polys

    def _strip(self, v, run):
        def edge(y, l, h, rev):
            m = max(1, int((h - l) / 12))
            ps = [self.pt(v, y, l + (h - l) * i / m) for i in range(m + 1)]
            return ps[::-1] if rev else ps
        pts = [self.pt(v, y, l) for y, l, h in run]
        pts += edge(*run[-1], False)[1:-1]
        pts += [self.pt(v, y, h) for y, l, h in run[::-1]]
        pts += edge(*run[0], True)[1:-1]
        return [(p[0], p[1]) for p in pts]

    def curves(self, v, pts, out=0.15, edge=.04):
        """Lines on the surface through (y, phi) points: the parts we can see."""
        lines, cur = [], []
        for y, phi in pts:
            if self.y0 <= y <= self.y1 and self.facing(v, y, phi) > edge:
                p = self.pt(v, y, phi, out)
                cur.append((p[0], p[1]))
            else:
                if len(cur) > 1:
                    lines.append(cur)
                cur = []
        if len(cur) > 1:
            lines.append(cur)
        return lines

    def patch(self, v, pts, out=0.1, need=.12, centre=None):
        """A small shape on the surface through (y, phi) points, squashed
        towards the edge as it turns away; None once it has turned out of sight."""
        cy = sum(p[0] for p in pts) / len(pts)
        cp = sum(p[1] for p in pts) / len(pts)
        if centre:
            cy, cp = centre
        if self.facing(v, cy, cp) < need:
            return None
        res = []
        for y, phi in pts:
            b = self.phi0(v, y)
            d = (phi - b + 180) % 360 - 180          # relative to phi0: we see -180..0
            if d > 0:
                d = -1.5 if d < 90 else -178.5
            ph = b + min(max(d, -178.5), -1.5)
            p = self.pt(v, y, ph, out)
            res.append((p[0], p[1]))
        return res

    def ring(self, v, y, grow=0.0, n=28):
        """The whole slice at height y, grown by 'grow' cm: a brim, a plate."""
        return [self.pt(v, y, 360 * i / n, grow)[:2] for i in range(n)]


# ---------------------------------------------------------------- limbs
def capsule(a, b, prof, n=7, round_=True):
    """A limb from a to b (picture points). prof: (t, radius) along it."""
    ts = [p[0] for p in prof]
    rs = [p[1] for p in prof]
    dx, dy = b[0] - a[0], b[1] - a[1]
    L = math.hypot(dx, dy)
    rmax = max(rs)

    def arc(c, r, a0, a1, m=6):
        return [(c[0] + r * math.cos(a0 + (a1 - a0) * i / m), c[1] + r * math.sin(a0 + (a1 - a0) * i / m))
                for i in range(m + 1)]
    if L < .3 * rmax:
        mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        return arc(mid, rmax, 0, 2 * math.pi, 18)[:-1]
    ux, uy = dx / L, dy / L
    ang = math.atan2(uy, ux)
    # foreshortened limbs get rounder: the widest part shows from end on
    squash = min(1.0, L / (rmax * .9)) if round_ else 1.0
    samples = [i / n for i in range(n + 1)]
    rr = [(_hermite(ts, rs, t) * squash + rmax * (1 - squash)) for t in samples]
    left = [(a[0] + ux * L * t - uy * r, a[1] + uy * L * t + ux * r) for t, r in zip(samples, rr)]
    right = [(a[0] + ux * L * t + uy * r, a[1] + uy * L * t - ux * r) for t, r in zip(samples, rr)]
    end = arc(b, rr[-1], ang + math.pi / 2, ang - math.pi / 2)
    start = arc(a, rr[0], ang - math.pi / 2, ang - 3 * math.pi / 2)
    return left[:-1] + end + right[::-1][1:-1] + start[:-1]


def strap(a, b, r0, r1):
    """A flat-ended band across a limb from a to b."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    L = math.hypot(dx, dy) or 1
    nx, ny = -dy / L, dx / L
    return [(a[0] + nx * r0, a[1] + ny * r0), (b[0] + nx * r1, b[1] + ny * r1),
            (b[0] - nx * r1, b[1] - ny * r1), (a[0] - nx * r0, a[1] - ny * r0)]


def blob(c, r, n=14):
    return [(c[0] + r * math.cos(2 * math.pi * i / n), c[1] + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


def _area(p):
    return sum(p[i][0] * p[(i + 1) % len(p)][1] - p[(i + 1) % len(p)][0] * p[i][1] for i in range(len(p))) / 2


def path_d(polys):
    d = []
    for p in polys:
        if len(p) < 3:
            continue
        if _area(p) < 0:
            p = p[::-1]
        d.append('M' + ' L'.join(f'{f(x)},{f(y)}' for x, y in p) + ' Z')
    return ''.join(d)


def smooth_open(p):
    """A smooth open line through points, as a path."""
    if len(p) < 3:
        return 'M' + ' L'.join(f'{f(x)},{f(y)}' for x, y in p)
    d = f'M{f(p[0][0])},{f(p[0][1])}'
    for i in range(len(p) - 1):
        p0, p1, p2 = p[max(i - 1, 0)], p[i], p[i + 1]
        p3 = p[min(i + 2, len(p) - 1)]
        c1 = (p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6)
        c2 = (p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6)
        d += f' C{f(c1[0])},{f(c1[1])} {f(c2[0])},{f(c2[1])} {f(p2[0])},{f(p2[1])}'
    return d


class Painter:
    """Draws shaded shapes into an Svg."""

    def __init__(self, s, inks=None, tints=None):
        self.s = s
        self.inks = inks or {}            # outline colours chosen by hand (skin wants a warm line)
        self.tints = tints or {}          # and shadow colours (skin shades warm, not grey)

    def across(self, colour, x0, x1, k=1.0, y0=0, y1=0):
        """Shading across a rounded thing: lit on the left, shade on the right."""
        lt, base, sh, deep = tones(colour, k, self.tints.get(colour, DARK))
        if abs(x1 - x0) + abs(y1 - y0) < .2:
            return base
        return self.s.linear([(0, lt), (.34, base), (.72, sh), (1, deep)], x0, y0, x1, y1, user=True)

    def shape(self, polys, colour, span=None, k=1.0, line=True, w=INK_W, op=None, flat=False, inkc=None):
        if inkc is None and colour in self.inks:
            inkc = self.inks[colour]
        """One or more polygons as one thing: outlined together, shaded together."""
        polys = [p for p in polys if p and len(p) > 2]
        if not polys:
            return
        if span is None:
            xs = [x for p in polys for x, y in p]
            span = (min(xs), max(xs))
        fill = colour if flat else (self.across(colour, *span, k) if len(span) == 2 else
                                    self.across(colour, span[0], span[2], k, span[1], span[3]))
        d = path_d(polys)
        if line:
            self.s.path(d, fill, op, stroke=inkc or ink(colour), sw=w * 2)
        self.s.path(d, fill, op)

    def limb(self, caps, colour, k=1.0, line=True):
        """Capsules ((a, b, prof), ...) drawn as one limb: outlined together,
        each shaded across its own length."""
        polys = [capsule(a, b, prof) for a, b, prof in caps]
        if line:
            self.s.path(path_d(polys), colour, stroke=self.inks.get(colour, ink(colour)), sw=INK_W * 2)
        for (a, b, prof), poly in zip(caps, polys):
            rmax = max(r for t, r in prof)
            dx, dy = b[0] - a[0], b[1] - a[1]
            L = math.hypot(dx, dy)
            if L < rmax:
                nx, ny = -1.0, 0.0
            else:
                nx, ny = -dy / L, dx / L
                if nx * -.85 + ny * -.5 < 0:               # the side towards the light
                    nx, ny = -nx, -ny
            mx, my = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
            self.shape([poly], colour, (mx + nx * rmax, my + ny * rmax, mx - nx * rmax, my - ny * rmax), k, False)

    def paint(self, colour, span, k=1.0):
        return self.across(colour, *span, k)

    def shade(self, polys, y0, y1, strength=.3, colour=DARK):
        """A soft shadow falling down over polygons, darkest at y0, gone by y1 (picture y)."""
        polys = [p for p in polys if p and len(p) > 2]
        if polys:
            g = self.s.linear([(0, colour, strength), (1, colour, 0)], 0, y0, 0, y1, user=True)
            self.s.path(path_d(polys), g)

    def sheen(self, polys, colour=LIGHT, strength=.4):
        """A soft band of light across polygons, fading out above and below."""
        polys = [p for p in polys if p and len(p) > 2]
        if polys:
            ys = [y for p in polys for x, y in p]
            g = self.s.linear([(0, colour, 0), (.5, colour, strength), (1, colour, 0)], 0, min(ys), 0, max(ys), user=True)
            self.s.path(path_d(polys), g)

    def glow(self, polys, x0, x1, strength=.3, colour=LIGHT):
        polys = [p for p in polys if p and len(p) > 2]
        if polys:
            g = self.s.linear([(0, colour, strength), (1, colour, 0)], x0, 0, x1, 0, user=True)
            self.s.path(path_d(polys), g)

    def lines(self, lines, colour, w=.5, op=None):
        for ln in lines:
            if len(ln) > 1:
                self.s.path(smooth_open(ln), None, op, stroke=colour, sw=w)

    def flat(self, polys, colour, op=None, stroke=None, w=.4):
        polys = [p for p in polys if p and len(p) > 2]
        if polys:
            self.s.path(path_d(polys), colour, op, stroke=stroke, sw=w)


# ---------------------------------------------------------------- the skeleton
def rot(z, y, a):
    c, s = math.cos(a), math.sin(a)
    return z * c - y * s, z * s + y * c


def bump(x, c, w):
    d = (x - c + .5) % 1 - .5
    return math.exp(-(d / w) ** 2)


class Body:
    """Proportions and gait; makes poses. Lengths in cm."""
    hip_y, knee_y, ankle_y = 86, 46, 8
    hip_w, foot_w = 8.5, 6.0           # half the gap between hip joints, and between feet
    sh_y, sh_w = 134, 16.5
    upper_arm, fore_arm, hand_len = 27, 24, 9
    stride, bob, arm_swing, frames = 60, 2.2, 20, 8
    elbow, lean, toe_out = 14, 0.0, 9
    heel, ball, toe = 5.0, 9.5, 15.0   # foot: back of heel, ball, tip, from the ankle
    stance = .62
    sway = 1.2
    twist = 7
    arm_out = 5
    walk_drop = 1.6
    lift = 7.5

    def pose(self, phase=None, act=None):
        """phase None: standing. Otherwise 0 to 1 round the walk; at 0 the
        figure's left heel strikes. With act ('idle', 'talk' or 'take'),
        phase runs 0 to 1 through that instead, on the spot."""
        t = phase or 0.0
        walk = phase is not None and act is None
        P = dict(walk=walk, phase=t if walk else 0.0, act=act, t=t, blink=False, mouth=0.0, lean=0.0)
        phase = phase if walk else None
        drop, shift, reach = 0.0, 0.0, 0.0
        if act == 'idle':
            drop = .35 - .35 * math.cos(2 * math.pi * t)              # breathing out, settling
            shift = .8 * math.sin(2 * math.pi * t)
            P['blink'] = .62 <= t < .76
        elif act == 'talk':
            P['mouth'] = max(0.0, math.sin(2 * math.pi * t * 2 + .4)) * (.55 + .45 * math.sin(2 * math.pi * t) ** 2)
            P['blink'] = .5 <= t < .62
            P['lean'] = .03 + .015 * math.sin(2 * math.pi * t)
            drop = .2 * math.sin(4 * math.pi * t)
        elif act == 'take':
            u = min(1.0, t / .42) if t < .6 else max(0.0, (1 - t) / .4)
            reach = u * u * (3 - 2 * u)
            P['lean'] = .34 * reach
            drop = 7.5 * reach * (self.hip_y / 88)
        P['reach'] = reach
        Lt, Ls = self.hip_y - self.knee_y, self.knee_y - self.ankle_y
        ah = self.ankle_y
        legs = {}
        py = self.hip_y
        if walk:
            py = self.hip_y - self.walk_drop - self.bob / 2 + self.bob / 2 * math.cos(4 * math.pi * (phase - self.stance / 2))
        px = self.sway * math.sin(2 * math.pi * (phase - self.stance / 2 + .25)) if walk else shift
        py -= drop
        P['pelvis'] = (px, py)
        P['dy'] = py - self.hip_y
        P['yaw_p'] = (self.twist * .6 * math.cos(2 * math.pi * phase)) if walk else 0
        P['yaw_t'] = (-self.twist * math.cos(2 * math.pi * phase)) if walk else 0
        for side in (1, -1):
            q = (phase + (0 if side == 1 else .5)) % 1 if walk else None
            pitch = 0.0
            if not walk:
                az, ay = 0.0, ah
            else:
                S, st = self.stride, self.stance
                if q < st:
                    u = q / st
                    z = S / 2 - S * u
                    if u < .16:
                        pitch = math.radians(16) * (1 - u / .16)
                        hz, hy = rot(self.heel, ah, pitch)
                        az, ay = z - self.heel + hz, hy
                    elif u > .66:
                        pitch = -math.radians(40) * ((u - .66) / .34) ** 1.3
                        bz, by = rot(-self.ball, ah, pitch)
                        az, ay = z + self.ball + bz, by
                    else:
                        az, ay = z, ah
                else:
                    w = (q - st) / (1 - st)
                    e = w * w * (3 - 2 * w)
                    lift = self.lift * math.sin(math.pi * w) ** .8 * (self.stride / 60)
                    # carry on from toe-off, swing through, reach with the heel
                    pitch = math.radians(-40 + 56 * e)
                    bz, by = rot(-self.ball, ah, math.radians(-40))
                    z0, y0 = -S / 2 + self.ball + bz, by
                    hz, hy = rot(self.heel, ah, math.radians(16))
                    z1, y1 = S / 2 - self.heel + hz, hy
                    az, ay = z0 + (z1 - z0) * e, y0 + (y1 - y0) * e + lift
            hx = side * self.hip_w
            yp = math.radians(P['yaw_p'])
            hip = (px + hx * math.cos(yp), py, -hx * math.sin(yp))
            fx = px * .4 + side * (self.foot_w if walk else self.foot_w + .6)
            dz, dy = az - hip[2], ay - hip[1]
            d = min(math.hypot(dz, dy), (Lt + Ls) * .997)
            beta = math.atan2(dz, -dy)
            A = math.acos(max(-1, min(1, (Lt * Lt + d * d - Ls * Ls) / (2 * Lt * d))))
            kz, ky = hip[2] + Lt * math.sin(beta + A), hip[1] - Lt * math.cos(beta + A)
            kx = hip[0] + (fx - hip[0]) * .45
            # if the leg couldn't reach, the ankle comes back to where it can
            sc = d / (math.hypot(dz, dy) or 1)
            az, ay = hip[2] + dz * sc, hip[1] + dy * sc
            tout = math.radians(self.toe_out) * side

            def foot(z, y, pitch=pitch, az=az, ay=ay, fx=fx, tout=tout):
                rz_, ry_ = rot(z, y, pitch)
                return (fx + rz_ * math.sin(tout), ay + ry_, az + rz_ * math.cos(tout))
            legs[side] = dict(hip=hip, knee=(kx, ky, kz), ankle=(fx, ay, az), foot=foot, pitch=pitch, q=q)
        P['legs'] = legs
        arms = {}
        yt = math.radians(P['yaw_t'])
        for side in (1, -1):
            sx = side * self.sh_w
            sh = (px * .6 + sx * math.cos(yt), self.sh_y + P['dy'], -sx * math.sin(yt) + self.lean * (self.sh_y - self.hip_y))
            if walk:
                a = math.radians(-self.arm_swing * math.cos(2 * math.pi * (phase + (0 if side == 1 else .5))))
                e = math.radians(self.elbow + 12 * max(0.0, math.sin(a) * 2.2))
            else:
                a, e = math.radians(2), math.radians(self.elbow * .7)
                if act == 'idle':
                    e += math.radians(2.5 * math.sin(2 * math.pi * t + side))
                if side == -1 and act == 'talk':                   # the right hand does the talking
                    a = math.radians(16 + 8 * math.sin(2 * math.pi * t))
                    e = math.radians(78 + 24 * math.sin(4 * math.pi * t + .6))
                if side == -1 and act == 'take':
                    a = math.radians(2 + 62 * reach)
                    e = math.radians(self.elbow * .7 + 30 * math.sin(math.pi * reach) - 6 * reach)
            b = math.radians(self.arm_out) * side
            el = (sh[0] + self.upper_arm * math.sin(b), sh[1] - self.upper_arm * math.cos(a) * math.cos(b),
                  sh[2] + self.upper_arm * math.sin(a))
            wr = (el[0] + self.fore_arm * math.sin(b * .3), el[1] - self.fore_arm * math.cos(a + e),
                  el[2] + self.fore_arm * math.sin(a + e))
            tip = (wr[0] - side * 0.6, wr[1] - self.hand_len * math.cos(a + e + .25), wr[2] + self.hand_len * math.sin(a + e + .25))
            arms[side] = dict(sh=sh, el=el, wr=wr, tip=tip, a=a)
        P['arms'] = arms
        return P
