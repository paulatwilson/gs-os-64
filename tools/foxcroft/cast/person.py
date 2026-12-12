"""person.py: what every figure in Little Foxcroft shares: how a leg, an
arm, a hand, a boot and a face are drawn on the rig (figure.py)."""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))   # svg.py is next door
import math
from svg import Svg, f, mix
from figure import (Form, View, Painter, Body, capsule, blob, strap, path_d, smooth_open, tones, ink,
                    LIGHT, DARK, PITCH, INK_W, VIEWS)

FRAME_W, FRAME_H, FRAME_GROUND = 128, 192, 180      # cm: 48 by 72 game units at 0.375


def lerp(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(len(a)))


def cm_deg(form, y, cm):
    cx, cz, rx, rz = form.sec(y)
    return cm / ((rx + rz) / 2) * 57.3


class Person(Body):
    name = ''
    thigh = [(0, 8.0), (.5, 6.9), (1, 4.9)]
    shin = [(0, 4.9), (.28, 5.3), (.75, 3.7), (1, 3.2)]
    upper = [(0, 5.2), (.5, 4.6), (1, 4.0)]
    fore = [(0, 4.0), (.3, 4.2), (1, 3.1)]
    palm = [(0, 2.3), (.45, 3.0), (1, 1.9)]
    foot_r = 1.0                       # boots: 1; small shoes less
    C = {}

    # ---- a frame ----
    def frame(self, deg, phase=None, act=None):
        s = Svg(FRAME_W, FRAME_H, -FRAME_W / 2, -FRAME_GROUND)
        self.draw(s, deg, phase, act)
        return s

    def draw(self, s, deg, phase=None, act=None):
        skin = self.C.get('skin')
        v, g, P = View(deg), Painter(s, {skin: mix(skin, '#6b2a1c', .5)} if skin else None, {skin: mix(skin, '#8a3a36', .8)} if skin else None), self.pose(phase, act)
        self.P = P
        v.warp = (P['pelvis'][1], P['lean']) if P['lean'] else None
        parts = []
        self.build(v, g, P, parts)
        for key, fn in sorted(parts, key=lambda t: t[0]):
            fn()

    def build(self, v, g, P, parts):
        raise NotImplementedError

    def body_at(self, P):
        return (P['pelvis'][0], P['dy'], 0)

    # ---- skirts and coats give way to the legs under them ----
    def leg_span(self, P, y):
        zs = []
        for side in (1, -1):
            L = P['legs'][side]
            h, k, a = L['hip'], L['knee'], L['ankle']
            if y >= k[1]:
                t = (h[1] - y) / max(1e-6, h[1] - k[1])
                zs.append(h[2] + (k[2] - h[2]) * min(max(t, 0), 1))
            else:
                t = (k[1] - y) / max(1e-6, k[1] - a[1])
                zs.append(k[2] + (a[2] - k[2]) * min(max(t, 0), 1))
        return min(zs), max(zs)

    def hem(self, P, y, rx, rz, cz=0.0, pad=6.0, give=1.0):
        """A slice of a skirt at height y, pushed out where a leg needs the room."""
        lo, hi = self.leg_span(P, y + P['dy'])
        lo, hi = min(lo - pad, cz - rz), max(hi + pad, cz + rz)
        return (y, rx, rz + ((hi - lo) / 2 - rz) * give, cz + ((lo + hi) / 2 - cz) * give)

    # ---- legs ----
    def add_legs(self, v, g, P, parts, kind='boots', base=-100):
        for side in (1, -1):
            L = P['legs'][side]
            d = v.p(*L['ankle'])[2] * .6 + v.p(*L['knee'])[2] * .4
            parts.append((base + d * .2, lambda L=L, side=side: self.leg(v, g, L, side, kind)))

    def foot_points(self, v, L):
        ah, r = self.ankle_y, self.foot_r
        ft = L['foot']
        return dict(heel=v.p(*ft(-self.heel + 3.3 * r, -ah + 3.4 * r)), mid=v.p(*ft(4.5, -ah + 3.7 * r)),
                    toe=v.p(*ft(self.toe - 2.8 * r, -ah + 2.9 * r)),
                    sole0=v.p(*ft(-self.heel + 1.6, -ah + 1.0)), sole1=v.p(*ft(self.toe - 1.6, -ah + 1.0)),
                    heel0=v.p(*ft(-self.heel + 2.2, -ah + 1.2)), heel1=v.p(*ft(-self.heel + 5.2, -ah + 1.2)))

    def sole(self, v, g, L, colour, grow=0.0):
        ah, ft = self.ankle_y, L['foot']
        a0, a1, w = -self.heel + .2 - grow, self.toe + grow, 4.3 * self.foot_r + grow
        pts = []
        for i in range(18):
            t = 2 * math.pi * i / 18
            z = (a0 + a1) / 2 + (a1 - a0) / 2 * math.cos(t)
            x = w * math.sin(t) * (1.0 if math.cos(t) > -.2 else .82)
            p = ft(z, -ah + .7)
            c = v.p(p[0] + x, p[1], p[2])
            pts.append((c[0], c[1]))
        g.flat([pts], colour, stroke=colour, w=1.3)

    def leg(self, v, g, L, side, kind):
        C = self.C
        hip, knee, ank = (v.p(*L[k]) for k in ('hip', 'knee', 'ankle'))
        F = self.foot_points(v, L)
        r = self.foot_r
        if kind == 'boots':
            g.limb([(hip, knee, self.thigh), (knee, ank, self.shin)], C['legs'])
            self.sole(v, g, L, C['sole'])
            top = lerp(knee, ank, .66)
            g.shape([capsule(top, ank, [(0, 4.5), (1, 3.9)]), capsule(ank, F['mid'], [(0, 3.9), (1, 3.7)]),
                     capsule(F['heel'], F['toe'], [(0, 3.4), (.55, 3.6), (1, 2.8)])], C['boot'],
                    (ank[0] - 5, ank[0] + 6))
            g.shape([strap(lerp(top, ank, -.03), lerp(top, ank, .2), 4.75, 4.6)], C['boot2'],
                    (ank[0] - 5, ank[0] + 6), w=.45)
            # a glint along the toe
            t0, t1 = lerp(F['mid'], F['toe'], .35), lerp(F['mid'], F['toe'], .95)
            g.s.line(t0[0] - .6, t0[1] - 1.6, t1[0] - .5, t1[1] - 1.3, mix(C['boot'], LIGHT, .45), .8, .7)
        elif kind == 'trousers':
            self.sole(v, g, L, C['sole'])
            g.shape([capsule(ank, F['mid'], [(0, 3.7 * r), (1, 3.6 * r)]),
                     capsule(F['heel'], F['toe'], [(0, 3.4 * r), (.55, 3.6 * r), (1, 2.9 * r)])], C['boot'],
                    (ank[0] - 5, ank[0] + 6))
            t0, t1 = lerp(F['mid'], F['toe'], .35), lerp(F['mid'], F['toe'], .95)
            g.s.line(t0[0] - .6, t0[1] - 1.6, t1[0] - .5, t1[1] - 1.3, mix(C['boot'], LIGHT, .45), .8, .7)
            hem = lerp(knee, ank, .93)
            g.limb([(hip, knee, self.thigh), (knee, hem, self.shin)], C['legs'])
            crease = [lerp(hip, knee, .35), knee, lerp(knee, hem, .9)]
            g.lines([[(p[0] - .8, p[1]) for p in crease]], mix(C['legs'], DARK, .35), .45, .6)
        elif kind == 'stockings':
            g.limb([(hip, knee, self.thigh), (knee, ank, self.shin)], C['legs'])
            self.sole(v, g, L, C['sole'], -.4)
            g.shape([capsule(ank, F['mid'], [(0, 3.3), (1, 3.2 * r)]),
                     capsule(F['heel'], F['toe'], [(0, 3.2 * r), (.55, 3.3 * r), (1, 2.6 * r)])], C['boot'],
                    (ank[0] - 5, ank[0] + 6))
            g.limb([(F['mid'], lerp(F['mid'], ank, .25), [(0, 3.3), (1, 3.4)])], C['boot2'], line=False)

    # ---- arms ----
    def add_arms(self, v, g, P, parts, front=20, back=-60):
        for side in (1, -1):
            A = P['arms'][side]
            d = v.p(*A['sh'])[2]
            dh = v.p(*A['wr'])[2]
            key = front if d > -2.5 or (abs(d) < 6 and dh > 4) else back
            if key == front and dh < -5:              # an arm bent round behind the body
                parts.append((key + d * .01, lambda A=A, side=side: self.arm(v, g, A, side, 'upper')))
                parts.append((back + dh * .01, lambda A=A, side=side: self.arm(v, g, A, side, 'fore')))
            else:
                parts.append((key + d * .01, lambda A=A, side=side: self.arm(v, g, A, side)))

    def hand(self, v, g, A, side, colour=None):
        colour = colour or self.C['skin']
        wr, tip = A['wr'], A['tip']
        base = lerp(wr, tip, .22)
        th = (base[0] - side * .8, base[1] - 3.4, base[2] + 3.4)
        pw, pt, pb, pth = v.p(*wr), v.p(*tip), v.p(*base), v.p(*th)
        g.shape([capsule(pw, pt, self.palm), capsule(pb, pth, [(0, 1.5), (1, 1.15)])], colour,
                (pw[0] - 3.4, pw[0] + 3.4))
        # the fingers, hinted
        mid = lerp(pw, pt, .62)
        g.s.line(mid[0], mid[1], lerp(pw, pt, .95)[0], lerp(pw, pt, .95)[1], ink(colour, .35), .35, .6)

    def arm(self, v, g, A, side, only=None):
        C = self.C
        sh, el, wr = (v.p(*A[k]) for k in ('sh', 'el', 'wr'))
        if only != 'upper':
            self.hand(v, g, A, side)
        caps = [(sh, el, self.upper), (el, wr, self.fore)]
        g.limb(caps if only is None else caps[:1] if only == 'upper' else caps[1:], C['sleeve'])
        if C.get('cuff') and only != 'upper':
            r = self.fore[-1][1] + .35
            g.shape([strap(lerp(el, wr, .82), lerp(el, wr, 1.02), r + .1, r)], C['cuff'], (wr[0] - r, wr[0] + r), w=.45)

    # ---- the face ----
    face = dict(eye_y=0, eye_phi=23.5, eye_w=12.5, eye_h=1.9, tilt=.3, iris=1.25, iris_c='#4a6b3a',
                lash=.5, lash_c='#2b1a16', brow_y=3.5, brow_c='#7a3a1c', brow_t=.55, brow_arch=.6,
                nose_y=-5.4, nose_out=1.8, mouth_y=-8.4, mouth_w=12.5, lip_c='#c45a58', lip=1.0,
                blush='#ee8a86', lower_lid=False)

    def draw_face(self, v, g, head, eye_y):
        F, C = self.face, self.C
        skin = C['skin']
        s = g.s
        lo, hi = head.span(v)
        # blush
        if F.get('blush'):
            for side in (1, -1):
                pc, y = side * 36, eye_y - 4.2
                pts = [(y + 1.5 * math.sin(t), pc + 9 * math.cos(t)) for t in [i * math.pi / 9 for i in range(18)]]
                g.flat([head.patch(v, pts, need=.2)], F['blush'], .26)
        # nose
        ny = eye_y + F['nose_y']
        if head.facing(v, ny, 0) > -.15:
            br, tip, bs = head.pt(v, ny + 4.6, 0, .1), head.pt(v, ny, 0, F['nose_out']), head.pt(v, ny - 1.5, 0, .15)
            dx = tip[0] - (br[0] + bs[0]) / 2
            if abs(dx) > .55:
                wing = head.pt(v, ny - .4, -3 if dx > 0 else 3, .2)
                mb = lerp(br, tip, .45)
                g.flat([[mb[:2], (tip[0], tip[1] - .2), (tip[0] - dx * .12, tip[1] + .75), bs[:2],
                         (bs[0] - dx * .7, bs[1] - .6), (mb[0] - dx * .5, mb[1])]], g.paint(skin, (lo, hi), .8))
                s.path(smooth_open([(mb[0], mb[1]),
                                    (tip[0], tip[1] - .1), (tip[0] - dx * .2, tip[1] + .8), (bs[0], bs[1])]),
                       None, stroke=g.inks.get(skin, ink(skin)), sw=.5)
            else:
                s.path(smooth_open([(tip[0] - 1.25, tip[1] + .55), (tip[0] - .3, tip[1] + 1.0),
                                    (tip[0] + .9, tip[1] + .75), (tip[0] + 1.3, tip[1] + .2)]),
                       None, stroke=ink(skin, .34), sw=.45, )
                s.ellipse(tip[0] - .3, tip[1] - .45, .45, .5, LIGHT, .5)
        # mouth
        my, W = eye_y + F['mouth_y'], F['mouth_w']
        if F.get('mouth', True) and head.facing(v, my, 0) > .05:
            us = [-1 + i / 6 for i in range(13)]
            smile = F.get('smile', .35)
            mid = [(my + smile * (u * u - .35), W * u) for u in us]
            up = [(my + smile * (u * u - .35) + .8 * F['lip'] * (1 - abs(u) ** 1.6) * (1 - .3 * math.exp(-(u / .22) ** 2)),
                   W * u) for u in us]
            mo = self.P.get('mouth', 0.0) * 1.5
            low = [(my + smile * (u * u - .35) - (1.05 * F['lip'] + mo) * (1 - u * u), W * .8 * u) for u in us]
            if mo > .12:
                gap = [(my + smile * (u * u - .35) - mo * (1 - u * u), W * .74 * u) for u in us]
                g.flat([head.patch(v, mid + gap[::-1], centre=(my, 0))], '#4a1c20')
                mid_low = gap
            else:
                mid_low = mid
            if F['lip'] > 0:
                g.flat([head.patch(v, up + mid[::-1], centre=(my, 0))], mix(F['lip_c'], DARK, .14))
                g.flat([head.patch(v, mid_low + low[::-1], centre=(my, 0))], F['lip_c'])
                hl = [(my - .55 * F['lip'] + .25 * math.sin(t), 2.2 * math.cos(t)) for t in [i * math.pi / 4 for i in range(8)]]
                g.flat([head.patch(v, hl, centre=(my, 0), need=.3)], LIGHT, .4)
            g.lines(head.curves(v, [(y, p * 1.08) for y, p in mid], .16), ink(F['lip_c'], .55), .45)
        # eyes
        for side in (1, -1):
            pc = side * F['eye_phi']
            # seen from the side an eye sits back from the brow: slide the near one round
            turn = -math.sin(v.t + head.yaw) * side
            if turn > 0:
                pc += side * 15 * turn * turn
            if head.facing(v, eye_y, pc) < .08:
                continue
            W, H = F['eye_w'], F['eye_h']
            ts = [i * math.pi / 9 for i in range(18)]

            def edge(t):
                u, sn = math.cos(t), math.sin(t)
                h = H * sn * (1.0 if sn > 0 else .72) * (1 - .22 * abs(u) ** 3)
                return (eye_y + F['tilt'] * u + h, pc + side * W * u)
            white = head.patch(v, [edge(t) for t in ts], .12, centre=(eye_y, pc))
            if not white:
                continue
            if self.P.get('blink'):
                shut = head.patch(v, [edge(t) for t in ts[9:]] + [edge(0)], .16, centre=(eye_y, pc))
                s.path(smooth_open(shut), None, stroke=F['lash_c'], sw=F['lash'] + .1)
            if not self.P.get('blink'):
                g.flat([white], '#fbf4ec')
                ri = cm_deg(head, eye_y, F['iris'])
                gaze = side * -1.2 + F.get('gaze', 0)
                inner = Svg(0, 0)
                gi = Painter(inner)
                iris = head.patch(v, [(eye_y + .1 + F['iris'] * math.sin(t), pc + gaze + ri * math.cos(t)) for t in ts],
                                  .14, centre=(eye_y, pc))
                pupil = head.patch(v, [(eye_y + .1 + F['iris'] * .5 * math.sin(t), pc + gaze + ri * .5 * math.cos(t)) for t in ts],
                                   .16, centre=(eye_y, pc))
                gi.flat([iris], F['iris_c'], stroke=ink(F['iris_c'], .5), w=.3)
                gi.flat([pupil], '#1a1210')
                # the lid's shadow across the top of the eye
                top = [edge(t) for t in ts[:10]]
                gi.flat([head.patch(v, top + [(y - H * .3, p) for y, p in top[::-1]], .15, centre=(eye_y, pc))], DARK, .14)
                s.group(inner, clip=s.clip(path_d([white])))
                hl = head.pt(v, eye_y + .55, pc + gaze - ri * .35, .2)
                if head.facing(v, eye_y, pc) > .3:
                    s.circle(hl[0], hl[1], .36, '#ffffff', .95)
                lid = head.patch(v, [edge(t) for t in ts[:9]], .18, centre=(eye_y, pc))
                if lid:
                    if F['lash'] >= .6:                  # a little wing at the outer corner
                        o, o1 = lid[0], lid[1]
                        lid = [(o[0] + (o[0] - o1[0]) * .9, o[1] - .75)] + lid
                    s.path(smooth_open(lid), None, stroke=F['lash_c'], sw=F['lash'])
                if F.get('lower_lid'):
                    low = head.patch(v, [edge(t) for t in ts[10:]] + [edge(0)], .15, centre=(eye_y, pc))
                    if low:
                        s.path(smooth_open(low), None, .6, stroke=ink(skin, .4), sw=.3)
            # brow
            by = eye_y + F['brow_y']
            us = [-1 + i / 5 for i in range(11)]
            T = F['brow_t']

            def brow(u, k):
                return (by + F['brow_arch'] * (1 - u * u) + .5 * u * F.get('brow_tilt', .5) + k * T * (1 - .55 * (u + 1) / 2),
                        pc + side * (W + 2.2) * (u * 1.0 + .08))
            bp = head.patch(v, [brow(u, 1) for u in us] + [brow(u, 0) for u in us[::-1]], .14, centre=(by, pc), need=.1)
            g.flat([bp], F['brow_c'])

    def ear(self, v, g, head, y, side, parts, base, k=1.0):
        fa = head.facing(v, y, side * 90)
        if fa < -.3:
            return
        p = head.pt(v, y, side * 94, .4)
        skin = self.C['skin']
        w = (1.1 + 1.5 * max(0.0, fa)) * k

        def fn():
            pts = [(p[0] + w * math.cos(t), p[1] + 3.2 * k * math.sin(t) - .4 * math.cos(t)) for t in
                   [i * math.pi / 7 for i in range(14)]]
            g.shape([pts], skin, (p[0] - 3, p[0] + 3), w=.55)
            if fa > .4:
                g.s.path(smooth_open([(p[0] + w * .3, p[1] - 1.9), (p[0] - w * .4, p[1] - .6), (p[0] + w * .1, p[1] + 1.4)]),
                         None, stroke=ink(skin, .4), sw=.4)
        parts.append((base + (.5 if fa > .3 else -.5), fn))

    def glasses(self, v, g, head, y, phi, r, colour, out=1.1):
        rd = cm_deg(head, y, r)
        ts = [i * math.pi / 10 for i in range(20)]
        for side in (1, -1):
            pc = side * phi
            ring = head.patch(v, [(y + r * math.sin(t), pc + rd * math.cos(t)) for t in ts], out, centre=(y, pc), need=.1)
            if ring:
                g.flat([ring], '#ffffff', .2)
                g.s.path(path_d([ring]), None, stroke=colour, sw=.55)
            g.lines(head.curves(v, [(y + .4, side * a) for a in range(int(phi + rd), 92, 6)], out * .8), colour, .5)
        g.lines(head.curves(v, [(y + .6 + .5 * (1 - (a / (phi - rd)) ** 2), a) for a in
                                [-(phi - rd) + i * (phi - rd) / 3 for i in range(7)]], out + .2), colour, .5)

    def wrinkles(self, v, g, head, lines, w=.32, op=.55):
        skin = self.C['skin']
        for ln in lines:
            g.lines(head.curves(v, ln, .14, edge=.12), g.inks.get(skin, ink(skin)), w, op)
