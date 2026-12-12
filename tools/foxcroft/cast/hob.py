"""A Chimney-Hob. One lives up every chimney in Little Foxcroft, and
they see everything that goes up in smoke.
Knee-high, soot-furred, ember-eyed. A chimney pot for a hat, still
smoking; a tail that ends in a flue brush."""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))   # svg.py is next door
import math
from svg import mix
from figure import Form, blob, strap, capsule, smooth_open, path_d, ink, LIGHT, DARK
from person import Person, lerp, cm_deg


class Hob(Person):
    name = 'A Chimney-Hob'
    key = 'hob'
    head_y = 50
    head_h = 30
    shadow = .75
    turn_half = 33
    tall = 190
    show = 2.3                          # drawn this much bigger on the sheets
    hip_y, knee_y, ankle_y = 17, 10, 3
    hip_w, foot_w = 5.6, 6.6
    sh_y, sh_w = 30.5, 10.6
    upper_arm, fore_arm, hand_len = 9.5, 9.5, 4.2
    stride, bob, arm_swing = 15, 2.2, 40
    sway, twist, arm_out, elbow, toe_out = 1.4, 12, 16, 30, 24
    heel, ball, toe = 2.6, 4.6, 8.6
    walk_drop, lift = 2.6, 16
    stance = .56
    C = dict(soot='#3b3538', soot_hi='#6a5e5c', belly='#5b4f4d', foot='#2a2527', pad='#7a6a62',
             ember='#ff9a2e', ember_hi='#ffe680', ember_lo='#c8421c', pot='#b9593b', pot_lo='#8a3c28',
             smoke='#cfc8c0', brush='#2a2426', bristle='#8a7a70', tooth='#fff4dc', ear='#8a5a52')

    def leg(self, v, g, L, side, kind):
        C = self.C
        hip, knee, ank = (v.p(*L[k]) for k in ('hip', 'knee', 'ankle'))
        ft = L['foot']
        heel, toe = v.p(*ft(-self.heel + 2.4, -.6)), v.p(*ft(self.toe - 2.6, -.3))
        g.limb([(hip, knee, [(0, 2.3), (1, 1.7)]), (knee, ank, [(0, 1.7), (1, 1.5)])], C['soot'])
        pad0, pad1 = v.p(*ft(-self.heel + 1.4, -2.1)), v.p(*ft(self.toe - 1.4, -2.1))
        g.limb([(pad0, pad1, [(0, 1.5), (1, 1.5)])], C['pad'])
        g.shape([capsule(heel, toe, [(0, 2.5), (.6, 3.1), (1, 2.9)])], C['foot'], (ank[0] - 4, ank[0] + 4))
        for dx in (-1.9, 0, 1.9):                         # three stubby toes
            t = v.p(*[a + b for a, b in zip(ft(self.toe - .6, -.9), (dx, 0, 0))])
            g.s.circle(t[0], t[1], 1.25, C['foot'], stroke=ink(C['foot']), sw=.4)

    def arm(self, v, g, A, side, only=None):
        C = self.C
        sh, el, wr, tip = (v.p(*A[k]) for k in ('sh', 'el', 'wr', 'tip'))
        g.limb([(sh, el, [(0, 2.2), (1, 1.6)]), (el, wr, [(0, 1.6), (1, 1.4)])], C['soot'])
        polys = [blob(lerp(wr, tip, .45), 2.4)]
        for da in (-.75, 0, .75):
            dx, dy = tip[0] - wr[0], tip[1] - wr[1]
            c, s_ = math.cos(da), math.sin(da)
            e = (wr[0] + (dx * c - dy * s_) * 1.25, wr[1] + (dx * s_ + dy * c) * 1.25)
            polys.append(capsule(lerp(wr, tip, .5), e, [(0, 1.1), (1, .8)]))
        g.shape(polys, C['soot'], (wr[0] - 3, wr[0] + 3), w=.45)

    def build(self, v, g, P, parts):
        C, s = self.C, g.s
        at = self.body_at(P)
        walk, ph = P['walk'], P['phase'] * 2 * math.pi
        self.add_legs(v, g, P, parts, 'hob')
        self.add_arms(v, g, P, parts, 20, -60)

        def fur(form, rows, out=3.4, half=1.7):
            """Tufts of fur along both edges of a form, as seen from here."""
            t = []
            for i, yy in enumerate(rows):
                for e in (0, -180):
                    a = form.phi0(v, yy) + e
                    p0, p1 = form.pt(v, yy + half, a, -1.2), form.pt(v, yy - half, a, -1.2)
                    tip = form.pt(v, yy - half * (1.2 + .5 * (i % 2)), a, out + .8 * (i % 3))
                    t.append([p0[:2], tip[:2], p1[:2]])
            return t

        # ---- the tail and its flue brush ----
        wag = 5 * math.sin(ph * 2 + .6) if walk else 2
        t0 = (at[0], at[1] + 17, at[2] - 9)
        t1 = (at[0] + wag * .5, at[1] + 19, at[2] - 20)
        t2 = (at[0] + wag, at[1] + 34, at[2] - 24)

        def draw_tail():
            pts = []
            for i in range(9):
                u = i / 8
                pts.append(v.p(*[(1 - u) ** 2 * a + 2 * u * (1 - u) * b + u * u * c for a, b, c in zip(t0, t1, t2)]))
            for a, b in zip(pts, pts[1:]):
                s.line(a[0], a[1], b[0], b[1], ink(C['soot']), 2.6)
            for a, b in zip(pts, pts[1:]):
                s.line(a[0], a[1], b[0], b[1], C['soot'], 1.6)
            e = pts[-1]
            star = []
            for i in range(26):
                a = 2 * math.pi * i / 26
                r = 6.6 if i % 2 == 0 else 3.9
                star.append((e[0] + r * math.cos(a), e[1] + r * math.sin(a) - 1.5))
            g.shape([star], C['brush'], (e[0] - 7, e[0] + 7), w=.45)
            for i in range(0, 26, 2):
                a = 2 * math.pi * i / 26 + .12
                s.line(e[0] + 1.5 * math.cos(a), e[1] - 1.5 + 1.5 * math.sin(a), e[0] + 5.6 * math.cos(a),
                       e[1] - 1.5 + 5.6 * math.sin(a), C['bristle'], .4, .8)
        parts.append((-120 if v.c > .1 else 40, draw_tail))

        # ---- body ----
        body = Form([(12.5, 6.6, 6.2, 0), (17, 11.2, 10.4, .5), (24, 12.6, 11.6, 1.0), (31, 10.8, 10.0, .6),
                     (37, 8.0, 7.6, .4)], at=at, yaw=P['yaw_t'] * .5, step=1.0)

        def draw_body():
            sp = body.span(v)
            g.shape([body.outline(v)] + fur(body, (16, 20, 24, 28)), C['soot'], sp)
            bl = body.region(v, 15, 31.5, lambda y: -(40 - abs(y - 23) * 2.2), lambda y: 40 - abs(y - 23) * 2.2, step=.8)
            g.flat(bl, C['belly'], .9)
            for yy in (19, 23, 27):
                g.lines(body.curves(v, [(yy + .7, -14), (yy - .5, -9), (yy + .7, -4)], .2), C['soot'], .45, .8)
                g.lines(body.curves(v, [(yy - 1.3, 5), (yy - 2.5, 10), (yy - 1.3, 15)], .2), C['soot'], .45, .8)
        parts.append((0, draw_body))

        # ---- head, ears, hat ----
        nod = 1.0 * math.sin(ph * 2) if walk else 0
        hat_ = (at[0] * .8, at[1] + nod, at[2])
        head = Form([(33, 7.0, 6.6, 1.0), (37, 12.4, 11.0, 1.2), (44, 15.0, 13.0, 1.4), (51, 14.4, 12.8, 1.2),
                     (57, 11.0, 10.0, .8), (60.5, 6.0, 5.6, .4), (62, .5, .5, .4)], at=hat_, step=1.0)

        for side in (1, -1):
            e0 = v.p(hat_[0] + side * 11.5, hat_[1] + 54, hat_[2] - 1)
            flop = (2.0 * math.sin(ph * 2 - .8)) if walk else 0
            e1 = v.p(hat_[0] + side * 24, hat_[1] + 68 + flop, hat_[2] - 4)

            def draw_ear(e0=e0, e1=e1):
                g.shape([capsule(e0, e1, [(0, 4.2), (.45, 3.4), (1, .5)])], C['soot'], (e0[0] - 5, e0[0] + 5))
                i0, i1 = lerp(e0, e1, .12), lerp(e0, e1, .78)
                g.flat([capsule(i0, i1, [(0, 2.0), (.5, 1.7), (1, .3)])], C['ear'], .85)
            parts.append((29 if e0[2] < 4 else 30.5, draw_ear))

        def draw_head():
            sp = head.span(v)
            g.shape([head.outline(v)] + fur(head, (37, 41, 45, 49, 53), 3.8, 1.9), C['soot'], sp)
            # the glow of his own eyes on his cheeks
            for side in (1, -1):
                ck = head.patch(v, [(41.5 + 2.6 * math.sin(t), side * 36 + 13 * math.cos(t)) for t in
                                    [i * math.pi / 8 for i in range(16)]], need=.2)
                g.flat([ck], C['ember'], .2)
            # the grin, and one tooth
            if head.facing(v, 39.5, 0) > .05:
                grin = [(40.8 - 2.6 * (1 - (a / 24) ** 2), a) for a in range(-24, 25, 4)]
                mo = P.get('mouth', 0.0) * 3.2
                if mo > .3:
                    low = [(40.8 - (2.6 + mo) * (1 - (a / 24) ** 2), a * .9) for a in range(-24, 25, 4)]
                    g.flat([head.patch(v, grin + low[::-1], .2, centre=(39.5, 0))], '#7a1c14', stroke='#140f10', w=.5)
                g.lines(head.curves(v, grin, .2), '#140f10', .9)
                tooth = head.patch(v, [(39.3, 5), (39.5, 10), (37.0, 7.6)], .25, need=.25)
                g.flat([tooth], C['tooth'], stroke='#140f10', w=.3)
            if head.facing(v, 43.6, 0) > .2:
                n = head.pt(v, 43.6, 0, .6)
                s.ellipse(n[0], n[1], 1.25, .95, C['ember_lo'])
                s.circle(n[0] - .3, n[1] - .3, .35, C['ember_hi'], .8)
            for side in (1, -1):
                pc, ey, r = side * 27, 48.4, 4.5
                if head.facing(v, ey, pc) < .08:
                    continue
                rd = cm_deg(head, ey, r)
                ts = [i * math.pi / 12 for i in range(24)]
                eye = head.patch(v, [(ey + r * math.sin(t), pc + rd * math.cos(t)) for t in ts], .25, centre=(ey, pc))
                if not eye:
                    continue
                if P.get('blink'):
                    g.flat([eye], C['soot'])
                    g.lines(head.curves(v, [(ey - 1.2 * (1 - (k / 4) ** 2), pc + rd * k / 4) for k in range(-4, 5)], .3), '#140f10', .9)
                    continue
                s.path(path_d([eye]), s.radial([(0, C['ember_hi']), (.5, C['ember']), (1, C['ember_lo'])], .45, .42, .6),
                       stroke='#140f10', sw=.9)
                pu = head.patch(v, [(ey + r * .52 * math.sin(t), pc - side * 1.5 + rd * .2 * math.cos(t)) for t in ts], .3,
                                centre=(ey, pc))
                g.flat([pu], '#1a1012')
                h = head.pt(v, ey + r * .45, pc - side * 1.5 - rd * .35, .4)
                if head.facing(v, ey, pc) > .3:
                    s.circle(h[0], h[1], .8, '#ffffff', .9)
                # heavy brows of fur
                br = head.patch(v, [(ey + r + 1.9, pc - side * rd * 1.1), (ey + r + 2.6 + side * 0, pc + side * rd * .2),
                                    (ey + r + .2, pc + side * rd * 1.25), (ey + r - .2, pc + side * rd * .2),
                                    (ey + r + .6, pc - side * rd * 1.0)], .5, centre=(ey + r, pc), need=.1)
                g.flat([br], C['soot_hi'], stroke=ink(C['soot']), w=.35)
        parts.append((30, draw_head))

        pot = Form([(58.6, 6.6, 6.6, .4), (60.4, 5.6, 5.6, .4), (70.5, 4.7, 4.7, .4), (71.6, 5.6, 5.6, .4),
                    (73.4, 5.6, 5.6, .4)], at=hat_, shear=(.1, -.04), pivot=58, step=.9)

        def draw_pot():
            sp = pot.span(v)
            g.shape([pot.outline(v)], C['pot'], sp)
            g.shape([pot.band(v, 58.6, 60.6)], C['pot_lo'], sp, w=.4)
            g.shape([pot.band(v, 71.4, 73.4)], mix(C['pot'], LIGHT, .12), sp, w=.4)
            g.lines(pot.curves(v, [(65.5, a) for a in range(-180, 181, 12)]), C['pot_lo'], .45, .8)
            g.flat([pot.ring(v, 73.4, -1.1)], '#1a1214')
            # smoke
            for i in range(4):
                u = ((P['phase'] * 2 + i * .25) % 1) if walk else (i * .25 + .1)
                c = v.p(hat_[0] + 1.2 + 4.4 * math.sin(u * 5 + i) * u + .1 * 16, hat_[1] + 75 + u * 17, hat_[2])
                s.circle(c[0], c[1], 1.6 + 3.0 * u, C['smoke'], .55 * (1 - u))
        parts.append((32, draw_pot))
