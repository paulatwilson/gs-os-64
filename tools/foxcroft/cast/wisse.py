"""The Wisse. Keeper of the Salt-House and of the ledger where the names
of things are written down. Gone, the Old Oak says, and her teacup
humming on the table.
Tall, spare and very upright. An ink-blue gown to the ground, a long
sleeveless robe of undyed linen with a rust border worked with names,
white hair drawn back into a plait to her waist, the ledger held to
her chest, keys at her belt."""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))   # svg.py is next door
import math
from svg import mix
from figure import Form, blob, strap, capsule, smooth_open, path_d, ink, LIGHT, DARK
from person import Person, lerp, cm_deg


class Wisse(Person):
    name = 'The Wisse'
    key = 'wisse'
    head_y = 167
    tall = 192
    hip_y, knee_y, ankle_y = 94, 51, 8
    hip_w, foot_w = 7.6, 5.4
    sh_y, sh_w = 142.5, 13.6
    upper_arm, fore_arm, hand_len = 29, 26, 9
    stride, bob, arm_swing = 42, .8, 8
    sway, twist, arm_out, elbow, toe_out = .5, 3, 5, 12, 6
    walk_drop, lift = .8, 4.5
    upper = [(0, 4.6), (.5, 4.0), (1, 3.5)]
    fore = [(0, 3.5), (.4, 3.4), (1, 2.6)]
    palm = [(0, 2.2), (.45, 2.8), (1, 1.7)]
    C = dict(skin='#ecd3c2', hair='#efeae2', hair_lo='#a9a2b0', hair_hi='#ffffff',
             gown='#2f3a63', gown_hi='#4a5a8c', sleeve='#2f3a63', cuff='#b9a26a',
             robe='#dcd5c3', robe_lo='#b8ae98', trim='#a9482f', trim_hi='#e9c9a0', cord='#cdb37a',
             legs='#2a2f45', boot='#3a2a2a', boot2='#4a3838', sole='#17100f',
             book='#6e2a2a', book_hi='#8f3d35', page='#efe4c8', brass='#e3bd62', salt='#dfeef2')
    face = dict(Person.face, eye_phi=22.5, eye_w=10.8, eye_h=1.35, tilt=.35, iris=1.05, iris_c='#8aa1ad', lash=.42,
                lash_c='#4a4048', brow_y=3.3, brow_c='#a59c98', brow_t=.45, brow_arch=.75, brow_tilt=.4,
                nose_y=-5.7, nose_out=2.5, mouth_y=-9.0, mouth_w=12, lip_c='#b8716c', lip=.55, blush=None,
                lower_lid=True, smile=.12, gaze=0)

    def pose(self, phase=None, act=None):
        P = super().pose(phase, act)
        A = P['arms'][1]                                  # her left arm holds the ledger to her chest
        sh = A['sh']
        el = (sh[0] + 3.0, sh[1] - 26.5, sh[2] + 4.0)
        wr = (el[0] - 14.5, el[1] + 5.0, el[2] + 13.0)
        tip = (wr[0] - 7.5, wr[1] + 1.8, wr[2] + .4)
        A.update(el=el, wr=wr, tip=tip)
        return P

    def build(self, v, g, P, parts):
        C, s = self.C, g.s
        at = self.body_at(P)
        walk, ph = P['walk'], P['phase'] * 2 * math.pi
        yaw = P['yaw_t'] * .5
        self.add_legs(v, g, P, parts, 'stockings')
        self.add_arms(v, g, P, parts)

        # ---- the gown ----
        gown = Form([(150.8, 5.0, 5.2, .2), (147.5, 5.6, 5.6, 0), (145, 10.8, 7.0, -.3), (140, 13.6, 8.6, -.2),
                     (131, 13.2, 9.9, .8), (120, 11.8, 9.1, .3), (110, 11.4, 8.9, 0), (98, 14.4, 11.4, 0),
                     self.hem(P, 70, 16.2, 13.2, 0, 6.6), self.hem(P, 40, 18.2, 15.0, 0, 6.6),
                     self.hem(P, 14, 20.4, 16.8, 0, 6.2), self.hem(P, 5, 21.4, 17.6, 0, 6.0)], at=at, yaw=yaw)

        def draw_gown():
            sp = gown.span(v)
            g.shape([gown.outline(v)], C['gown'], sp)
            for a in range(-165, 181, 30):
                g.lines(gown.curves(v, [(y, a + 2 * math.sin(y * .1 + a)) for y in range(7, 96, 8)]), mix(C['gown'], DARK, .35), .5, .6)
            for a in range(-150, 181, 30):
                g.lines(gown.curves(v, [(y, a + 2 * math.sin(y * .1 + a)) for y in range(7, 80, 8)]), C['gown_hi'], .45, .35)
            g.shape([gown.band(v, 148.4, 150.8)], C['cuff'], sp, w=.4)
            g.shape([gown.band(v, 108.4, 110.6)], C['cord'], sp, w=.4)
            # keys and a little bag of salt at her belt
            if gown.facing(v, 104, 8) > .15:
                k0 = gown.pt(v, 108.5, 8, .4)
                for i, (dx, ln) in enumerate(((-1.6, 13), (.2, 16), (1.9, 11.5))):
                    s.line(k0[0], k0[1], k0[0] + dx, k0[1] + ln, ink(C['brass'], .5), 1.3)
                    s.line(k0[0], k0[1], k0[0] + dx, k0[1] + ln, C['brass'], .75)
                    s.circle(k0[0] + dx, k0[1] + ln, 1.3, C['brass'], stroke=ink(C['brass'], .5), sw=.35)
                s.circle(k0[0], k0[1] + 1.2, 2.0, None, stroke=C['brass'], sw=.6)
            # pendant: a crystal of salt
            if gown.facing(v, 139, 0) > .2:
                p = gown.pt(v, 138.6, 0, .4)
                g.lines(gown.curves(v, [(146.5, -24), (141, -9), (138.8, 0), (141, 9), (146.5, 24)], .3), C['cord'], .35)
                g.flat([[(p[0], p[1] - 2.0), (p[0] + 1.3, p[1]), (p[0], p[1] + 2.2), (p[0] - 1.3, p[1])]], C['salt'],
                       stroke=ink(C['salt'], .45), w=.35)
        parts.append((-2, draw_gown))

        # ---- the robe over it: sleeveless, open down the front ----
        robe = Form([(147, 8.2, 6.9, -.4), (144, 13.6, 8.6, -.5), (138, 15.4, 10.0, -.3), (128, 15.2, 11.4, .4),
                     (112, 14.2, 11.0, 0), (98, 16.4, 13.2, 0), self.hem(P, 70, 18.4, 15.2, 0, 8.6),
                     self.hem(P, 40, 20.2, 17.0, 0, 8.6), self.hem(P, 13, 22.2, 18.6, 0, 8.2)], at=at, yaw=yaw)

        def gap(y):
            if y > 112:
                return 13 + (y - 112) * .42
            return 13 + (112 - y) * .05

        def draw_robe():
            sp = robe.span(v)
            reg = robe.region(v, 13, 147, gap, lambda y: 360 - gap(y))
            g.shape(reg, C['robe'], sp)
            for a in range(40, 330, 26):
                g.lines(robe.curves(v, [(y, a + 2.5 * math.sin(y * .09 + a)) for y in range(20, 126, 8)]), C['robe_lo'], .5, .7)
            # the border, front edges and hem, and the names stitched into it
            for sgn in (1, -1):
                g.shape(robe.region(v, 13, 147, lambda y: sgn * (gap(y) + 4) - 4, lambda y: sgn * (gap(y) + 4) + 4),
                        C['trim'], sp, w=.4)
                for yy in range(24, 144, 7):
                    a = sgn * (gap(yy) + 4)
                    if robe.facing(v, yy, a) > .25:
                        p = robe.pt(v, yy, a, .25)
                        k = yy % 3
                        if k == 0:
                            s.circle(p[0], p[1], .8, None, stroke=C['trim_hi'], sw=.4)
                        elif k == 1:
                            s.line(p[0] - .9, p[1] - .9, p[0] + .9, p[1] + .9, C['trim_hi'], .4)
                            s.line(p[0] + .9, p[1] - .9, p[0] - .9, p[1] + .9, C['trim_hi'], .4)
                        else:
                            s.line(p[0], p[1] - 1.1, p[0], p[1] + 1.1, C['trim_hi'], .4)
                            s.line(p[0] - .9, p[1] - .2, p[0] + .9, p[1] - .2, C['trim_hi'], .4)
            g.shape(robe.region(v, 13, 20, lambda y: gap(y) + 8, lambda y: 352 - gap(y)), C['trim'], sp, w=.4)
            g.lines(robe.curves(v, [(16.5 + .9 * math.sin(math.radians(a * 12)), a) for a in range(24, 337, 3)], .25),
                    C['trim_hi'], .4)
            hem = robe.pt(v, 13, 180 if v.c < 0 else 60)[1]
            g.shade(reg, hem + 2, hem - 30, .16)
        parts.append((0, draw_robe))

        # ---- the ledger ----
        A = P['arms'][1]
        cxb, cyb, czb = A['wr'][0] + 1.5, A['wr'][1] - 2.5, 13.2 + at[2]
        hw, hh, th = 9.5, 12.5, 2.3

        def corner(i, j, k):
            return v.p(cxb + i * hw, cyb + j * hh, czb + k * th)

        def draw_book():
            pts = [corner(i, j, k)[:2] for i in (-1, 1) for j in (-1, 1) for k in (-1, 1)]
            # the pages: the hull of the block
            def hull(ps):
                ps = sorted(set(ps))
                def cross(o, a, b):
                    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
                lo, up = [], []
                for p in ps:
                    while len(lo) >= 2 and cross(lo[-2], lo[-1], p) <= 0:
                        lo.pop()
                    lo.append(p)
                for p in reversed(ps):
                    while len(up) >= 2 and cross(up[-2], up[-1], p) <= 0:
                        up.pop()
                    up.append(p)
                return lo[:-1] + up[:-1]
            g.shape([hull(pts)], C['page'], line=True, w=.45)
            k = 1 if v.c > 0 else -1
            cover = [corner(-1, -1, k)[:2], corner(1, -1, k)[:2], corner(1, 1, k)[:2], corner(-1, 1, k)[:2]]
            g.shape([cover], C['book'], w=.45)
            if v.s < -.1:                                 # the spine is by her right hand
                sp_ = [corner(-1, -1, -1)[:2], corner(-1, -1, 1)[:2], corner(-1, 1, 1)[:2], corner(-1, 1, -1)[:2]]
                g.shape([sp_], C['book_hi'], w=.45)
            if v.c > .25:
                for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    c0 = v.p(cxb + i * hw, cyb + j * hh, czb + th)
                    c1 = v.p(cxb + i * (hw - 3.4), cyb + j * hh, czb + th)
                    c2 = v.p(cxb + i * hw, cyb + j * (hh - 3.4), czb + th)
                    g.flat([[c0[:2], c1[:2], c2[:2]]], C['brass'])
                m = v.p(cxb, cyb + .5, czb + th)
                s.ellipse(m[0], m[1], 3.3 * abs(v.c), 3.3, None, stroke=C['brass'], sw=.5)
                s.line(m[0], m[1] - 3.3, m[0], m[1] + 3.3, C['brass'], .45)
                s.line(m[0] - 2.3 * abs(v.c), m[1] - 1.2, m[0] + 2.3 * abs(v.c), m[1] - 1.2, C['brass'], .45)
        parts.append((19 if v.c > -.25 else -5, draw_book))

        # ---- head ----
        hat_ = (at[0] * .7, at[1], at[2] + .4)
        head = Form([(151.4, 2.6, 3.4, 4.3), (153, 4.9, 5.9, 3.1), (156, 6.9, 8.0, 1.6), (160, 8.0, 9.2, .7),
                     (165, 8.5, 10.1, .2), (170, 8.4, 10.5, 0), (174.3, 7.3, 9.2, -.2), (176.8, 4.8, 6.0, -.3),
                     (177.8, 1.8, 2.2, -.3), (178, .3, .3, -.3)], at=hat_, step=.8, scale=1.06, about=151.4)
        EYE = 164.4
        hair = Form([(150, 5.4, 5.0, -6.6), (154, 9.0, 8.6, -4.0), (159, 10.2, 10.6, -2.2), (165, 10.2, 11.6, -1.0),
                     (171, 9.8, 11.6, -.6), (175.5, 8.0, 9.6, -.4), (178.6, 4.2, 5.0, -.3), (179.6, .4, .5, -.3)],
                    at=hat_, step=.8, scale=1.06, about=151.4)

        def w(y):
            if y >= 174.6:
                return 0
            if y >= 168:
                return 66 * (1 - ((y - 168) / 6.6) ** 2.2)
            if y >= 158:
                return 66 + (168 - y) * 1.3
            return 79 + (158 - y) * 6

        # the plait down her back
        sw_ = (1.6 * math.sin(ph - 1.0)) if walk else 0

        def draw_plait():
            polys, n = [], 10
            for i in range(n):
                t = i / (n - 1)
                yy = 153 - 50 * t
                p = v.p(hat_[0] + sw_ * t * t + (1.5 if i % 2 else -1.5), hat_[1] + yy, hat_[2] - 11.5 - 2.6 * math.sin(t * 2.6))
                r = 3.6 - 1.1 * t
                polys.append([(p[0] + r * 1.05 * math.cos(a), p[1] + r * 1.45 * math.sin(a)) for a in
                              [k * math.pi / 7 for k in range(14)]])
            xs = [x for p in polys for x, y in p]
            g.shape(polys[::-1], C['hair'], (min(xs), max(xs)), w=.5)
            for p in polys:
                cxp = sum(x for x, y in p) / len(p)
                cyp = sum(y for x, y in p) / len(p)
                s.line(cxp - 1.6, cyp - 1.6, cxp + 1.6, cyp + 1.2, C['hair_lo'], .35, .7)
            e = v.p(hat_[0] + sw_, hat_[1] + 101.5, hat_[2] - 12.2)
            g.shape([[(e[0] - 2.2, e[1] - 1.4), (e[0] + 2.2, e[1] - 1.4), (e[0] + 2.0, e[1] + 1.2), (e[0] - 2.0, e[1] + 1.2)]],
                    C['trim'], w=.4)
            g.shape([[(e[0] - 1.8, e[1] + 1.2), (e[0] + 1.8, e[1] + 1.2), (e[0] + 2.6, e[1] + 6.5), (e[0], e[1] + 5.4),
                      (e[0] - 2.6, e[1] + 6.5)]], C['hair'], w=.45)
        parts.append((-12 if v.c > .15 else 16, draw_plait))

        def draw_head():
            g.shape([head.outline(v)], C['skin'], head.span(v), k=.8)
            self.wrinkles(v, g, head, [
                [(EYE - 3.4, sg * 11), (EYE - 6.2, sg * 14.5), (EYE - 8.6, sg * 15.5)] for sg in (1, -1)] + [
                [(EYE + .8, sg * 36), (EYE, sg * 41)] for sg in (1, -1)] + [
                [(EYE - 1.0, sg * 36.5), (EYE - 2.0, sg * 41)] for sg in (1, -1)] + [
                [(EYE + 7.6, a) for a in range(-22, 23, 11)]], op=.4)
            self.draw_face(v, g, head, EYE)
        parts.append((30, draw_head))

        def draw_hair():
            reg = hair.region(v, hair.y0, hair.y1, w, lambda y: 360 - w(y), step=.6)
            g.shape(reg, C['hair'], hair.span(v))
            for sg in (1, -1):
                for a0 in (8, 30, 52, 76, 104, 136, 166):
                    g.lines(hair.curves(v, [(177.5 - (a0 * .06) - t * (22 if a0 > 70 else 9 + a0 * .16),
                                             sg * (a0 + t * (86 - a0 * .5) * (1 if a0 < 100 else .3)))
                                            for t in [i / 7 for i in range(8)]]), C['hair_lo'], .4, .6)
            g.lines(hair.curves(v, [(y, 0) for y in (174.8, 176.4, 178, 179.2)]), C['hair_lo'], .45, .7)
            g.sheen([hair.band(v, 169, 177.5)], C['hair_hi'], .6)
        parts.append((31, draw_hair))
