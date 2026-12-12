"""ghosts.py: what drifts about Little Foxcroft now the names are slipping.

The Fog-Hound, and three who walk: the Thirteenth Ringer, the Lady of the
Millpond, and the Late Postman. All on the same rig as the living
(figure.py), so they turn to any view; but pale, see-through, and
trailing away to nothing where their feet should be.

A ghost is drawn pale and whole, then laid on at part strength, so it
is the same faintness all over however its parts overlap.
"""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))   # svg.py is next door
import math
from svg import Svg, smooth_d, mix, f
from figure import Form, View, Painter, Body, capsule, blob, path_d, smooth_open, ink, LIGHT, DARK, VIEWS, PITCH
from person import Person, lerp, cm_deg, FRAME_W, FRAME_H, FRAME_GROUND

PALE, MIST, DEEP, EYE = '#eef6f4', '#c4dcdc', '#7fa2ac', '#fff2b8'


def wisp(s, a, b, r0, colour=PALE, op=.5):
    """A trail of fog from a to b, fading out."""
    p = capsule(a, b, [(0, r0), (.5, r0 * .7), (1, r0 * .15)])
    s.path(path_d([p]), s.linear([(0, colour, op), (1, colour, 0)], a[0], a[1], b[0], b[1], user=True))


class Ghost(Person):
    """One of the walking dead of the parish. Options say who."""
    frames = 8
    strength = .74
    C = dict(skin=PALE, body=MIST, body_lo=DEEP, hair=PALE, hat=DEEP, prop=PALE, sleeve=MIST)
    hat, hair, prop, arms_up = None, None, None, False
    build_w = 1.0
    hip_y, sh_y, sh_w = 92, 140, 14
    upper_arm, fore_arm, hand_len = 28, 25, 8.5
    upper = [(0, 4.6), (.5, 4.0), (1, 3.5)]
    fore = [(0, 3.5), (.4, 3.4), (1, 2.7)]
    head_y, tall = 166, 200

    def draw(self, s, deg, phase=None, act=None):
        t = phase or 0.0
        bob = 3.2 * math.sin(2 * math.pi * t)
        inner = Svg(FRAME_W, FRAME_H)
        v, g = View(deg), Painter(inner, {PALE: DEEP, MIST: DEEP}, {PALE: DEEP, MIST: '#4f7684', DEEP: '#3a5a6a'})
        P = self.pose(None)
        self.P, self.t = P, t
        parts = []
        self.build(v, g, P, parts)
        # a glow behind, the figure at part strength, then the fog it trails
        s.ellipse(0, -92 - bob, 40, 96, s.radial([(0, '#dff4f0', .22), (1, '#dff4f0', 0)]))
        for key, fn in sorted(parts, key=lambda q: q[0]):
            fn()
        self.tails(s, v, bob, t)
        s.group(inner, f'translate(0 {f(-bob)})', op=self.strength)
        s.ellipse(0, 2, 26, 4.5, s.radial([(0, PALE, .3), (1, PALE, 0)]))

    def tails(self, s, v, bob, t):
        for i in range(7):
            a = i * 51 + 20
            r0 = 5.5 - (i % 3)
            sw = 6 * math.sin(2 * math.pi * t + i * 1.3)
            x0, z0 = 16 * self.build_w * math.sin(math.radians(a)), 12 * math.cos(math.radians(a))
            p0 = v.p(x0, 34 + bob, z0)
            p1 = v.p(x0 * .5 + sw, 4 + (i % 2) * 5, z0 * .5 - 5)
            wisp(s, p0, p1, r0, MIST, .5 * self.strength)

    def pose(self, phase=None, act=None):
        P = super().pose(None)
        t = getattr(self, 't', 0.0)
        for side in (1, -1):
            A = P['arms'][side]
            sh = A['sh']
            if self.arms_up:                         # both hands on the bell rope, hauling
                pull = .5 + .5 * math.sin(2 * math.pi * t)
                hy = sh[1] + 46 - 34 * pull
                wr = (side * 2.2, hy - side * 4, 16)
                el = ((sh[0] + wr[0]) / 2 + side * 11, (sh[1] + wr[1]) / 2 - 3, (sh[2] + wr[2]) / 2 + 3)
                A.update(el=el, wr=wr, tip=(wr[0], wr[1] + 7, wr[2] + 1))
            elif self.prop == 'clasp':               # hands folded in front
                el = (sh[0] + side * 2, sh[1] - 26, sh[2] + 4)
                wr = (side * 2.5, sh[1] - 34, 13)
                A.update(el=el, wr=wr, tip=(wr[0] - side * 3, wr[1] - 5, wr[2] + 1))
            elif self.prop == 'letter' and side == -1:   # holding out a letter nobody can take
                reach = 3 * math.sin(2 * math.pi * t)
                el = (sh[0] - 2, sh[1] - 22, sh[2] + 14)
                wr = (sh[0] + 4, sh[1] - 18 + reach, sh[2] + 36)
                A.update(el=el, wr=wr, tip=(wr[0] + 2, wr[1] + 1, wr[2] + 8))
        return P

    def arm(self, v, g, A, side, only=None):
        sh, el, wr = (v.p(*A[k]) for k in ('sh', 'el', 'wr'))
        if only != 'upper':
            self.hand(v, g, A, side, PALE)
        caps = [(sh, el, self.upper), (el, wr, self.fore)]
        g.limb(caps if only is None else caps[:1] if only == 'upper' else caps[1:], MIST)

    def build(self, v, g, P, parts):
        s, w, t = g.s, self.build_w, self.t
        at = self.body_at(P)
        ph = 2 * math.pi * t
        self.add_arms(v, g, P, parts)
        sy, hy = self.sh_y, self.hip_y
        sway = 2.2 * math.sin(ph - .8)
        gown = Form([(sy + 8, 5.2, 5.2, 0), (sy + 5, 6.4, 6.0, 0), (sy + 2, 12 * w, 7.4, -.3), (sy - 4, 14.4 * w, 9.0, -.2),
                     (sy - 16, 14 * w, 10.4 * w, .6), (hy + 14, 12.6 * w, 9.8 * w, .2), (hy, 14.6 * w, 11.4 * w, 0),
                     (66, 18.5 * w, 14.6 * w, sway * .3), (44, 21 * w, 16.6 * w, sway * .7), (34, 19 * w, 15 * w, sway), (29, 12 * w, 9.6 * w, sway)], at=at)

        def draw_gown():
            sp = gown.span(v)
            g.shape([gown.outline(v)], MIST, sp)
            for a in range(-160, 181, 36):
                g.lines(gown.curves(v, [(y, a + 3 * math.sin(y * .1 + a)) for y in range(32, int(hy) + 10, 8)]), DEEP, .5, .6)
            if self.prop in ('rope', 'letter'):                                    # a long coat: buttons, a belt
                g.shape([gown.band(v, hy + 12, hy + 15.5)], DEEP, sp, w=.4)
                for yy in range(int(hy) + 20, int(sy) - 4, 8):
                    if gown.facing(v, yy, 0) > .2:
                        p = gown.pt(v, yy, 0, .3)
                        s.circle(p[0], p[1], 1.1, PALE, stroke=DEEP, sw=.3)
            if self.prop == 'clasp':                                               # pondweed caught in her shift
                for a0 in (-50, 20, 80, 150):
                    g.lines(gown.curves(v, [(y, a0 + 8 * math.sin(y * .16 + a0)) for y in range(36, 96, 5)], .4), '#7fae8a', 1.2, .8)
        parts.append((0, draw_gown))

        if self.prop == 'letter':                                                  # his bag, and the letter
            bag = Form([(hy - 6, 4.4, 8.4), (hy - 3, 5.6, 9.8), (hy + 10, 5.6, 9.8), (hy + 13, 4.6, 8.8)], at=(at[0] + 17 * w, at[1], at[2] - 1))
            def draw_bag():
                g.shape([bag.outline(v)], DEEP, bag.span(v))
                for k in range(3):
                    p = bag.pt(v, hy + 13, 60 + k * 50, .3)
                    g.shape([[(p[0] - 2.2, p[1] - 4.6 - k), (p[0] + 2.6, p[1] - 5.2 - k), (p[0] + 2.8, p[1] - .4), (p[0] - 2, p[1] + .2)]], PALE, w=.35)
            parts.append((18 if bag.depth(v) > 2 else -55, draw_bag))
            def strap(y):
                return -40 + (sy + 3 - y) / (sy + 3 - hy - 12) * 110
            parts.append((1, lambda: g.shape(gown.region(v, hy + 12, sy + 3, lambda y: strap(y) - 4, lambda y: strap(y) + 4), DEEP, gown.span(v), w=.4)))
            A = P['arms'][-1]
            def draw_letter():
                c = v.p(A['tip'][0], A['tip'][1] + 1, A['tip'][2] + 2)
                k = max(.35, abs(v.s) * .8 + abs(v.c) * .5)
                pts = [(c[0] - 6 * k, c[1] - 4), (c[0] + 6 * k, c[1] - 4.6), (c[0] + 6.2 * k, c[1] + 3.6), (c[0] - 5.8 * k, c[1] + 4.2)]
                g.shape([pts], PALE, w=.4)
                s.path(f'M{f(pts[0][0])},{f(pts[0][1])} L{f(c[0])},{f(c[1] + .6)} L{f(pts[1][0])},{f(pts[1][1])}', None, stroke=DEEP, sw=.35)
            parts.append((21, draw_letter))

        if self.prop == 'rope':                                                    # the rope goes up, to no bell at all
            def draw_rope():
                top, bot = v.p(0, 236, 16), v.p(2 * math.sin(ph), sy - 34, 16)
                s.path(smooth_open([top[:2], ((top[0] + bot[0]) / 2 + 1.5 * math.sin(ph), (top[1] + bot[1]) / 2), bot[:2]]), None, stroke=DEEP, sw=2.2)
                s.path(smooth_open([top[:2], ((top[0] + bot[0]) / 2 + 1.5 * math.sin(ph), (top[1] + bot[1]) / 2), bot[:2]]), None, stroke=PALE, sw=1.2)
                for k in range(3):                                                 # the sally: the woolly grip
                    hyy = P['arms'][1]['wr'][1] + 10 + k * 5
                    c = v.p(0, hyy, 16)
                    s.ellipse(c[0], c[1], 2.4, 3, [PALE, MIST, DEEP][k], stroke=DEEP, sw=.3)
            parts.append((19 if v.c > -.2 else -5, draw_rope))

        # ---- head ----
        hk = 1.08
        hat_ = (at[0] * .7, at[1], at[2] + .4)
        base = sy + 9
        head = Form([(base, 2.6, 3.4, 4.3), (base + 1.6, 4.9, 5.9, 3.1), (base + 4.6, 6.9, 8.0, 1.6), (base + 8.6, 8.0, 9.2, .7),
                     (base + 13.6, 8.5, 10.1, .2), (base + 18.6, 8.4, 10.5, 0), (base + 22.9, 7.3, 9.2, -.2), (base + 25.4, 4.8, 6.0, -.3),
                     (base + 26.4, 1.8, 2.2, -.3), (base + 26.6, .3, .3, -.3)], at=hat_, step=.9, scale=hk, about=base)
        EY = base + 13.2

        def draw_head():
            g.shape([head.outline(v)], PALE, head.span(v), k=.8)
            for side in (1, -1):                                                   # hollows for eyes, a light far back in each
                pc = side * 23
                if head.facing(v, EY, pc) < .1:
                    continue
                ts = [i * math.pi / 8 for i in range(16)]
                eye = head.patch(v, [(EY + 2.3 * math.sin(q) - .5 * side * math.cos(q) * side, pc + 10.5 * math.cos(q)) for q in ts], .12, centre=(EY, pc))
                g.flat([eye], '#2a3e4a', .85)
                c = head.pt(v, EY - .2, pc, .2)
                if head.facing(v, EY, pc) > .25:
                    s.circle(c[0], c[1], 1.5, s.radial([(0, EYE, 1), (.5, EYE, .6), (1, EYE, 0)], c[0], c[1], 1.5, user=True))
            if head.facing(v, EY - 9, 0) > .1:
                op = 1.2 + .8 * math.sin(ph) if self.prop == 'clasp' else .6
                m = [(EY - 8.6 + op * math.sin(q) * .9, 8 * math.cos(q)) for q in [i * math.pi / 6 for i in range(12)]]
                g.flat([head.patch(v, m, centre=(EY - 8.6, 0))], '#2a3e4a', .8)
            for side in (1, -1):                                                   # sunken cheeks
                g.lines(head.curves(v, [(EY - 3, side * 32), (EY - 6, side * 36), (EY - 9.5, side * 30)], .15), DEEP, .45, .7)
        parts.append((30, draw_head))

        if self.hair == 'long':
            hair = Form([(sy - 46, 6, 5, -8), (sy - 40, 11.5, 8.4, -7), (sy - 20, 13.6, 10.2, -5.4), (sy + 4, 13.4, 11.4, -3.4),
                         (base + 9, 12.6, 12.2, -2.6), (base + 15, 12.6, 13.2, -1.4), (base + 21, 12, 13.2, -.9), (base + 26, 9.6, 10.8, -.6),
                         (base + 29.6, 4, 4.6, -.4), (base + 30.4, .4, .5, -.4)], at=(hat_[0] + sway * .3, hat_[1], hat_[2]), step=1.6)

            def win(y):
                if y >= base + 25.6:
                    return 0
                if y >= base + 16:
                    return 62 * (1 - ((y - base - 16) / 9.6) ** 2)
                if y >= sy + 4:
                    return 62 + (base + 16 - y) * .5
                return 70

            def draw_hair():
                g.shape(hair.region(v, hair.y0, hair.y1, win, lambda y: 360 - win(y), step=1.2), PALE, hair.span(v))
                for a in range(80, 281, 20):
                    g.lines(hair.curves(v, [(y, a + 7 * math.sin(y * .12 + a + ph)) for y in range(int(hair.y0) + 3, int(base) + 22, 5)]), DEEP, .5, .6)
                for a in (100, 170, 250):                                          # weed and a lily in it
                    g.lines(hair.curves(v, [(y, a + 6 * math.sin(y * .2)) for y in range(int(sy) - 30, int(sy) + 6, 4)], .4), '#7fae8a', 1.3, .85)
                if hair.facing(v, base + 20, 60) > .2:
                    c = hair.pt(v, base + 20, 60, .6)
                    for k in range(6):
                        s.ellipse(c[0] + 2.4 * math.cos(k * 1.05), c[1] + 1.6 * math.sin(k * 1.05), 1.8, 1.2, '#fbeef2', stroke=DEEP, sw=.2)
                    s.circle(c[0], c[1], 1, '#f2d36b')
            parts.append((31, draw_hair))
            back = lambda: g.shape([hair.outline(v)], DEEP, hair.span(v))
            if v.c > .1:
                parts.append((-10, back))

        if self.hat:
            tall_ = 9 if self.hat == 'flat' else 6.5
            crown = Form([(base + 21.5, 9.6, 11.2, -.2), (base + 23, 9.2, 10.8, -.2), (base + 21.5 + tall_, 8.8 if self.hat == 'flat' else 9.8, 10.2 if self.hat == 'flat' else 11.2, -.3),
                          (base + 22.6 + tall_, 6.5, 7.5, -.3)], at=hat_, step=.9, scale=hk, about=base)

            def draw_hat():
                if self.hat == 'flat':                                             # a sexton's wide, flat-brimmed hat
                    g.shape([crown.ring(v, base + 22.2, 7.5)], DEEP, w=.5)
                else:                                                              # a postman's cap: a peak in front
                    pk = crown.patch(v, [(base + 22.4, a) for a in range(-58, 59, 12)] + [(base + 21.2, a) for a in range(58, -59, -12)], 5.5, centre=(base + 22, 0), need=-.2)
                    g.flat([pk], DEEP, stroke='#3a5a6a', w=.4)
                g.shape([crown.outline(v)], DEEP, crown.span(v))
                g.shape([crown.band(v, base + 23, base + 25)], MIST, crown.span(v), w=.35)
                if self.hat == 'cap' and crown.facing(v, base + 26, 0) > .3:
                    c = crown.pt(v, base + 26.4, 0, .3)
                    s.circle(c[0], c[1], 1.4, PALE, stroke='#3a5a6a', sw=.3)
            parts.append((32, draw_hat))


class Ringer(Ghost):
    name, key = 'The Thirteenth Ringer', 'ringer'
    hat, prop, arms_up = 'flat', 'rope', True
    hip_y, sh_y, sh_w, build_w = 98, 148, 14.5, .95
    head_y, tall = 176, 244


class Lady(Ghost):
    name, key = 'The Lady of the Millpond', 'lady'
    hair, prop = 'long', 'clasp'
    hip_y, sh_y, sh_w, build_w = 88, 134, 12.4, .88
    upper = [(0, 4.0), (.5, 3.5), (1, 3.0)]
    fore = [(0, 3.0), (.4, 2.9), (1, 2.3)]
    head_y, tall = 160, 196


class Postman(Ghost):
    name, key = 'The Late Postman', 'postman'
    hat, prop = 'cap', 'letter'
    hip_y, sh_y, sh_w, build_w = 80, 124, 15, 1.18
    upper_arm, fore_arm = 25, 22
    head_y, tall = 150, 190


# ---------------------------------------------------------------- the Fog-Hound
class Hound:
    """A great grey hound made of fog: a deerhound's shape, loping, with
    lantern eyes. Not a monster. It turns to any view, like the people."""
    name, key = 'The Fog-Hound', 'hound'
    frames, show, tall, turn_half, shadow, head_y, head_h = 8, 1.3, 140, 64, 0, 78, 26
    strength = .7
    C = dict(pale=PALE, mist=MIST, deep=DEEP, eye=EYE)

    frame_w = 192                # cm: longer than a person's frame is wide (72 game units, not 48)

    def frame(self, deg, phase=None, act=None):
        s = Svg(self.frame_w, FRAME_H, -self.frame_w / 2, -FRAME_GROUND)
        self.draw(s, deg, phase, act)
        return s

    def joints(self, t, walk):
        J = {}
        lope = math.sin(2 * math.pi * t) if walk else 0
        up = 2.5 * math.cos(4 * math.pi * t) if walk else 0
        J['hip'] = (0, 61 + up - lope * 1.5, -30)
        J['sh'] = (0, 63 + up + lope * 1.5, 26)
        J['neck'] = (0, 72 + up + lope * 2.5, 40)
        J['head'] = (0, 82 + up + lope * 3, 53)
        J['nose'] = (0, 76 + up + lope * 3.6, 77)
        wag = 8 * math.sin(4 * math.pi * t) if walk else 3
        J['tail'] = [(0, 62 + up, -37), (wag * .4, 50 + up, -52), (wag, 42 + up - lope * 3, -66), (wag * 1.4, 46 + up - lope * 5, -78)]
        legs = []
        for name, hx, hz, L1, L2, off in (('fl', 7, 24, 27, 29, 0.0), ('fr', -7, 24, 27, 29, .5), ('hl', 7, -30, 28, 29, .55), ('hr', -7, -30, 28, 29, .05)):
            top = (hx, (57 if hz > 0 else 56) + up, hz)
            if walk:
                q = (t + off) % 1
                S = 40
                if q < .55:
                    z, y = hz + S / 2 - S * q / .55, 3
                else:
                    w_ = (q - .55) / .45
                    z, y = hz - S / 2 + S * w_, 3 + 13 * math.sin(math.pi * w_)
            else:
                z, y = hz + (3 if hx > 0 else -3), 3
            dz, dy = z - top[2], y - top[1]
            d = min(math.hypot(dz, dy), (L1 + L2) * .995)
            beta = math.atan2(dz, -dy)
            A = math.acos(max(-1, min(1, (L1 * L1 + d * d - L2 * L2) / (2 * L1 * d))))
            bend = -A if hz < 0 else A * .0 - A * .55                 # hocks go back; so, a little, do elbows
            if hz > 0:
                bend = -A * .9
            k = (top[0], top[1] - L1 * math.cos(beta + bend), top[2] + L1 * math.sin(beta + bend))
            sc_ = d / (math.hypot(dz, dy) or 1)
            foot = (hx * .8, top[1] + dy * sc_, top[2] + dz * sc_)
            legs.append((top, k, foot, hx))
        J['legs'] = legs
        return J

    def draw(self, s, deg, phase=None, act=None):
        v = View(deg)
        t = phase or 0.0
        walk = phase is not None and act is None
        J = self.joints(t, walk)
        P = lambda k: v.p(*J[k])
        inner = Svg(FRAME_W, FRAME_H)
        polys = []
        # fog trailing behind and below, before the hound itself
        for i, (key, dz, r0) in enumerate((('hip', -34, 9), ('sh', -40, 8), ('neck', -30, 6), ('head', -26, 5))):
            a = J[key]
            sw = 5 * math.sin(2 * math.pi * t + i)
            wisp(s, v.p(a[0], a[1] + 2, a[2] - 4), v.p(a[0] + sw * .3, a[1] + 8 + sw, a[2] + dz), r0, MIST, .34)
        body = [capsule(P('sh'), P('hip'), [(0, 14.5), (.4, 12.5), (.75, 9), (1, 9.5)]),
                capsule(P('sh'), P('neck'), [(0, 11), (1, 7.4)]),
                capsule(P('neck'), P('head'), [(0, 7.4), (1, 7.0)]),
                capsule(P('head'), P('nose'), [(0, 7.0), (.4, 5.0), (1, 3.4)])]
        tl = [v.p(*q) for q in J['tail']]
        for a, b, r0, r1 in zip(tl, tl[1:], (3.4, 2.6, 1.8), (2.6, 1.8, .7)):
            body.append(capsule(a, b, [(0, r0), (1, r1)]))
        far, near = [], []
        for top, k, foot, hx in J['legs']:
            caps = [capsule(v.p(*top), v.p(*k), [(0, 6.4), (1, 3.3)]), capsule(v.p(*k), v.p(*foot), [(0, 3.3), (.8, 2.3), (1, 3.0)])]
            (near if -hx * v.s + 0.001 * hx >= 0 else far).append(caps)
        for side in (1, -1):                                             # ears, folded back
            e0 = v.p(side * 5.4, J['head'][1] + 5, J['head'][2] - 2)
            e1 = v.p(side * 9.4, J['head'][1] - 5, J['head'][2] - 9)
            body.append(capsule(e0, e1, [(0, 3.4), (1, 1.6)]))
        # a ragged coat: wisps of it lifting off his back and trailing from his chest
        for i in range(7):
            u = (i + .5) / 7
            a = lerp(J['sh'], J['hip'], u)
            r_ = 14.5 - 5 * u
            p0, p1 = v.p(a[0], a[1] + r_ - 3, a[2] + 4), v.p(a[0], a[1] + r_ - 3, a[2] - 2)
            tip = v.p(a[0], a[1] + r_ + 1.5 + (i * 7 % 3), a[2] - 9 - (i * 5 % 4))
            body.append([p0[:2], tip[:2], p1[:2]])
        for i in range(4):
            u = (i + .3) / 6
            a = lerp(J['sh'], J['hip'], u)
            r_ = 14.5 - 5 * u
            b, b1 = v.p(a[0], a[1] - r_ + 3, a[2] + 3), v.p(a[0], a[1] - r_ + 3, a[2] - 3)
            tip2 = v.p(a[0], a[1] - r_ - 3 - (i % 2) * 2, a[2] - 7)
            body.append([b[:2], b1[:2], tip2[:2]])
        for caps in near:
            body.extend(caps)
        ys = [y for p in body for x, y in p]
        g = Painter(inner, {MIST: DEEP, PALE: DEEP}, {MIST: '#4f7684', PALE: DEEP})
        fade = lambda: inner.linear([(0, PALE, 1), (.5, MIST, 1), (.78, MIST, .8), (1, MIST, 0)], 0, min(ys), 0, 3, user=True)
        for caps in far:
            inner.path(path_d(caps), inner.linear([(0, DEEP, .9), (1, DEEP, 0)], 0, min(ys) + 40, 0, 2, user=True))
        inner.path(path_d(body), fade(), stroke=DEEP, sw=1.1)
        inner.path(path_d(body), fade())
        s.ellipse(0, -66, 74, 60, s.radial([(0, '#dff4f0', .16), (1, '#dff4f0', 0)]))
        s.group(inner, op=self.strength)
        # the eyes: two small lanterns
        for side in (1, -1):
            e = v.p(side * 5, J['head'][1] + 2, J['head'][2] + 6)
            if e[2] > v.p(0, J['head'][1], J['head'][2])[2] - 3:
                s.circle(e[0], e[1], 5, s.radial([(0, EYE, .8), (.3, EYE, .35), (1, EYE, 0)], e[0], e[1], 5, user=True))
                s.circle(e[0], e[1], 1.05, '#fffbe0')
        s.ellipse(0, 3, 60, 7, s.radial([(0, PALE, .28), (1, PALE, 0)]))


GHOSTS = [Hound(), Ringer(), Lady(), Postman()]


def wisp_frame(i, label=0):
    """A name-wisp: a little light carrying off a luggage label. Four frames, 24 by 32 units."""
    s = Svg(24, 32)
    b = math.sin(i * math.pi / 2)
    cx, cy = 12 + b * .8, 11 - abs(b) * 1.2
    s.circle(cx, cy, 10, s.radial([(0, '#fff6c8', .55), (.4, '#ffe9a0', .22), (1, '#ffe9a0', 0)], cx, cy, 10, user=True))
    s.circle(cx, cy, 3.2 + .4 * math.cos(i * math.pi / 2), s.radial([(0, '#ffffff', 1), (.6, '#fff2b0', .95), (1, '#ffd870', .5)], cx, cy, 3.6, user=True))
    for k in range(3):
        s.circle(cx - 2 + k * 2 - b * 2, cy - 5 - k * 1.6, .5 - k * .1, '#fff6c8', .7 - k * .2)
    sw = b * 2.2
    s.path(f'M{f(cx)},{f(cy + 3)} Q{f(cx - sw)},{f(cy + 7)} {f(cx + sw * .6)},{f(cy + 10)}', None, stroke='#8a7a5a', sw=.4)
    tx, ty = cx + sw * .6, cy + 10
    tag = Svg(24, 32)
    tag.path(f'M{f(tx - 1.6)},{f(ty)} L{f(tx + 1.6)},{f(ty)} L{f(tx + 3.2)},{f(ty + 1.8)} L{f(tx + 3.2)},{f(ty + 8)} L{f(tx - 3.2)},{f(ty + 8)} L{f(tx - 3.2)},{f(ty + 1.8)} Z',
             tag.linear([(0, '#f6ecd0'), (1, '#d8c8a0')], 0, ty, 0, ty + 8, user=True), stroke='#8a7a5a', sw=.3)
    tag.circle(tx, ty + 1.5, .55, '#8a7a5a')
    for k in range(3):                                # the name on it, already fading
        tag.line(tx - 2.2, ty + 3.6 + k * 1.4, tx + 2.2 - k * .9, ty + 3.6 + k * 1.4, '#5a4a3a', .3, .7 - k * .22)
    s.group(tag, f'rotate({f(sw * 6)} {f(tx)} {f(ty)})')
    return s
