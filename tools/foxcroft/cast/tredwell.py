"""Mr J. Tredwell, Cobbler and Bootmender. Tall, thin and stooped, with a
walrus moustache and the best-kept boots in Little Foxcroft.
Collarless shirt with the sleeves rolled, a plum waistcoat with a satin
back, a long leather apron, corduroys, oxblood boots, a tape measure
round his neck and an awl or two in the bib pocket."""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))   # svg.py is next door
import math
from svg import mix
from figure import Form, blob, strap, capsule, smooth_open, ink, LIGHT, DARK
from person import Person, lerp, cm_deg


class Tredwell(Person):
    name = 'Mr Tredwell'
    key = 'tredwell'
    head_y = 169
    tall = 196
    hip_y, knee_y, ankle_y = 97, 52, 9
    hip_w, foot_w = 8.2, 6.6
    sh_y, sh_w = 142.5, 15.6
    upper_arm, fore_arm, hand_len = 31, 28, 10
    stride, bob, arm_swing = 68, 3.0, 24
    elbow, arm_out, lean, twist, sway, toe_out = 20, 5, .11, 8, 1.6, 12
    heel, ball, toe = 5.5, 11.0, 17.5
    foot_r = 1.12
    walk_drop, lift = 2.4, 8.5
    thigh = [(0, 8.3), (.5, 6.6), (1, 5.3)]
    shin = [(0, 5.3), (.3, 5.2), (1, 4.6)]
    upper = [(0, 4.9), (.5, 4.5), (1, 4.2)]
    fore = [(0, 3.5), (.3, 3.6), (1, 2.8)]
    palm = [(0, 2.7), (.45, 3.5), (1, 2.3)]
    C = dict(skin='#eec3a4', hair='#e9e5dd', hair_lo='#9c96a0', hair_hi='#ffffff',
             shirt='#ebe2cd', stripe='#8fa0b4', sleeve='#ebe2cd', waist='#553848', satin='#a89678',
             apron='#b47c42', apron2='#8a5a2c', legs='#6c6548', boot='#7d2a22', sole='#1e1210',
             tape='#f0cf4a', steel='#c9ced6', wood='#a8703a', brass='#e7c066')
    face = dict(Person.face, eye_phi=22, eye_w=9.2, eye_h=1.2, tilt=-.12, iris=.95, iris_c='#5c4833', lash=.36,
                brow_y=2.9, brow_c='#b9b2ae', brow_t=1.05, brow_arch=.35, brow_tilt=-.8, nose_y=-5.6, nose_out=3.0,
                mouth=False, lip=0, blush=None, lower_lid=True, gaze=0)

    def arm(self, v, g, A, side, only=None):
        C = self.C
        sh, el, wr = (v.p(*A[k]) for k in ('sh', 'el', 'wr'))
        if only != 'upper':
            self.hand(v, g, A, side)
            g.limb([(lerp(sh, el, .9), el, [(0, 3.6), (1, 3.5)]), (el, wr, self.fore)], C['skin'])
        if only == 'fore':
            return
        g.limb([(sh, lerp(sh, el, .88), self.upper)], C['shirt'])
        r0 = lerp(sh, el, .76)
        g.shape([strap(r0, lerp(sh, el, .95), 4.6, 4.5)], mix(C['shirt'], DARK, .08), (el[0] - 5, el[0] + 5), w=.45)

    def build(self, v, g, P, parts):
        C, s = self.C, g.s
        at = self.body_at(P)
        walk, ph = P['walk'], P['phase'] * 2 * math.pi
        L = self.lean
        self.add_legs(v, g, P, parts, 'trousers')
        self.add_arms(v, g, P, parts)

        seat = Form([(84, 13.4, 10.4), (92, 14.6, 11.0), (99, 14.2, 10.8)], at=at, yaw=P['yaw_p'])
        parts.append((-45, lambda: g.shape([seat.outline(v)], C['legs'], seat.span(v))))

        # ---- the leather apron below the waist ----
        ap = Form([(105, 14.8, 11.5, .3), (92, 15.6, 12.5, .5), self.hem(P, 76, 16.2, 12.9, .5, 7.6),
                   self.hem(P, 62, 16.6, 13.1, .5, 7.0), self.hem(P, 51, 16.8, 13.2, .5, 6.6)], at=at, yaw=P['yaw_p'])

        def lim(y):
            return 80 * min(1.0, max(0.0, (y - 51) / 6)) ** .5

        def draw_apron():
            sp = ap.span(v)
            reg = ap.region(v, 51, 105, lambda y: -lim(y), lim)
            g.shape(reg, C['apron'], sp)
            for sgn in (1, -1):
                g.lines(ap.curves(v, [(y, sgn * (lim(y) - 4)) for y in range(54, 104, 4)]), C['apron2'], .4, .8)
            # years of polish
            for yy, a, r in ((70, -22, 5), (84, 26, 4), (60, 14, 3.4)):
                st = ap.patch(v, [(yy + r * .8 * math.sin(t), a + cm_deg(ap, yy, r) * math.cos(t)) for t in
                                  [i * math.pi / 7 for i in range(14)]], .1, need=.2)
                g.flat([st], C['apron2'], .35)
            top = ap.pt(v, 104, 0)[1]
            g.shade(reg, top, top + 10, .2)
        parts.append((-40, draw_apron))

        # ---- shirt, waistcoat, the apron's bib ----
        bod = Form([(95, 14.4, 10.8), (103, 13.8, 10.8, .6), (116, 14.6, 10.6, .2), (128, 16.0, 10.0, -.3),
                    (137, 16.6, 9.4, -.6), (143.5, 14.6, 8.4, -.6), (147.5, 10.2, 7.0, -.4), (151, 5.8, 5.5, 0)],
                   at=at, yaw=P['yaw_t'], shear=(0, L), pivot=self.hip_y)

        def draw_bodice():
            sp = bod.span(v)
            g.shape([bod.outline(v)], C['shirt'], sp)
            for a in range(-175, 181, 14):
                g.lines(bod.curves(v, [(y, a) for y in (139, 143, 147, 150)]), C['stripe'], .35, .7)
            g.shape([bod.band(v, 95, 140)], C['waist'], sp)
            for sgn in (1, -1):
                g.shape(bod.region(v, 139, 149.5, lambda y: sgn * 27 - 13 + (y - 139) * .4, lambda y: sgn * 27 + 13 - (y - 139) * .4),
                        C['waist'], sp, w=.4)
                g.shape(bod.region(v, 139, 149.5, lambda y: 180 + sgn * 27 - 13 + (y - 139) * .4,
                                   lambda y: 180 + sgn * 27 + 13 - (y - 139) * .4), C['waist'], sp, w=.4)
            # the satin back, and its little buckled strap
            g.shape(bod.region(v, 97, 141, 108, 252), C['satin'], sp, w=.45)
            g.shape(bod.region(v, 108, 111, 150, 210), C['waist'], sp, w=.35)
            bk = bod.patch(v, [(111.6, 176), (111.6, 184), (107.4, 184), (107.4, 176)], .4, need=.2)
            g.flat([bk], C['brass'], stroke=ink(C['brass'], .5), w=.3)
            # tape measure round his neck
            for sgn in (1, -1):
                tp = bod.region(v, 110 + sgn * 3, 148, lambda y: sgn * 43 - 3.2, lambda y: sgn * 43 + 3.2)
                g.shape(tp, C['tape'], sp, w=.4)
                for yy in range(114, 147, 3):
                    g.lines(bod.curves(v, [(yy, sgn * 43 - 3), (yy, sgn * 43 - .5)], .3), ink(C['tape'], .6), .3)
            # the bib
            bib = bod.region(v, 103, 137.5, lambda y: -(38 - (y - 103) * .12), lambda y: 38 - (y - 103) * .12)
            g.shape(bib, C['apron'], sp)
            for sgn in (1, -1):
                g.shape(bod.region(v, 137, 150, lambda y: sgn * (30 - (y - 137) * .9) - 3, lambda y: sgn * (30 - (y - 137) * .9) + 3),
                        C['apron2'], sp, w=.4)
            pk = bod.patch(v, [(127, -15), (127, 15), (117.5, 14), (117.5, -14)], .3, need=.15)
            if pk:
                for a, col, hgt in ((-8, C['wood'], 5.5), (-1, C['wood'], 4.2), (6, C['steel'], 6.2)):
                    if bod.facing(v, 128, a) > .2:
                        b0, b1 = bod.pt(v, 126.5, a, .5), bod.pt(v, 127 + hgt, a - 1, .7)
                        s.line(b0[0], b0[1], b1[0], b1[1], ink(col, .5), 2.0)
                        s.line(b0[0], b0[1], b1[0], b1[1], col, 1.3)
                g.flat([pk], mix(C['apron'], DARK, .12), stroke=C['apron2'], w=.5)
            g.lines(bod.curves(v, [(136.2, a) for a in range(-32, 33, 4)]), C['apron2'], .4, .8)
            # the apron's waist tie
            g.shape([bod.band(v, 102.2, 104.6)], C['apron2'], sp, w=.4)
            kn = bod.patch(v, [(105.5, 174), (105.5, 186), (98, 188), (99, 180), (98, 172)], .8, need=.15)
            g.flat([kn], C['apron2'], stroke=ink(C['apron2'], .5), w=.35)
            # shirt band at the neck, one brass stud
            g.shape([bod.band(v, 147.2, 151)], C['shirt'], sp, w=.45)
            if bod.facing(v, 148.4, 0) > .2:
                p = bod.pt(v, 148.4, 0, .3)
                s.circle(p[0], p[1], .7, C['brass'])
        parts.append((0, draw_bodice))

        hz = L * (150 - self.hip_y) + 2.2
        hat_ = (at[0] * .7, at[1], at[2] + hz)
        neck = Form([(146, 4.8, 5.0, -3.2), (152, 4.4, 4.7, -1.2), (157, 4.6, 4.9, 0)], at=hat_)
        parts.append((11, lambda: g.shape([neck.outline(v)], C['skin'], neck.span(v))))

        # ---- head: long, bald on top ----
        head = Form([(151.3, 2.8, 3.6, 4.4), (153, 5.2, 6.2, 3.2), (156.5, 7.1, 8.3, 1.7), (161, 8.0, 9.5, .7),
                     (166, 8.4, 10.3, .2), (171.5, 8.4, 10.6, 0), (175.5, 7.3, 9.3, -.2), (178, 4.8, 6.0, -.3),
                     (179.2, 1.8, 2.2, -.3), (179.5, .3, .3, -.3)], at=hat_, step=.8, scale=1.13, about=151.3)
        EYE = 165.6
        hair = Form([(158.5, 8.3, 9.0, -1.8), (162, 9.4, 11.0, -1.0), (167, 9.7, 11.7, -.6), (171.5, 9.2, 11.2, -.5)],
                    at=hat_, step=.8, scale=1.13, about=151.3)

        def draw_head():
            g.shape([head.outline(v)], C['skin'], head.span(v), k=.85)
            g.sheen([head.band(v, 172.5, 178.5)], LIGHT, .35)                   # a well-polished head
            self.wrinkles(v, g, head, [
                [(EYE + 7.4 + .5 * math.cos(math.radians(a * 2.2)), a) for a in range(-30, 31, 6)],
                [(EYE + 9.6 + .5 * math.cos(math.radians(a * 2.2)), a) for a in range(-24, 25, 6)]] + [
                [(EYE - 2.6, sg * 12), (EYE - 3.1, sg * 22), (EYE - 2.6, sg * 30)] for sg in (1, -1)] + [
                [(EYE + .6, sg * 34), (EYE - .2, sg * 40)] for sg in (1, -1)])
            self.draw_face(v, g, head, EYE)
            # the moustache
            y0 = EYE - 7.0
            us = [-1 + i / 6 for i in range(13)]
            def mid(u):
                return y0 - 1.0 - 2.9 * abs(u) ** 1.7

            def thick(u):
                return 2.3 * (1 - abs(u) ** 2.4) + .2
            top = [(mid(u) + thick(u) / 2, 30 * u) for u in us]
            low = [(mid(u) - thick(u) / 2 + .5 * math.exp(-(u / .12) ** 2), 30 * u) for u in us]
            ms = head.patch(v, top + low[::-1], 1.1, centre=(y0 - 1.5, 0), need=-.1)
            tip = head.pt(v, y0 - 1.6, 0, 1.7)
            dx = tip[0] - head.pt(v, y0 - 1.6, 0, 0)[0]
            extra = [blob((tip[0] - dx * .2, tip[1] + .2), 2.1)] if abs(dx) > .6 and head.facing(v, y0, 0) > -.3 else []
            if ms or extra:
                g.shape([ms] + extra if ms else extra, C['hair'], (tip[0] - 9, tip[0] + 9), k=.6, w=.45)
                for u in (-.62, -.3, .3, .62):
                    g.lines(head.curves(v, [(mid(u * .8) + thick(u) * .35, 30 * u * .8), (mid(u) - thick(u) * .3, 30 * u)], 1.3), C['hair_lo'], .35, .7)
        parts.append((30, draw_head))
        for side in (1, -1):
            self.ear(v, g, head, EYE - 1.0, side, parts, 30, 1.25)

        def w(y):
            return 100 + (171.5 - y) * .8

        def draw_hair():
            reg = hair.region(v, hair.y0, 171.2, w, lambda y: 360 - w(y), step=.8)
            tufts = []
            for a in range(60, 301, 20):
                for yy, r, o in ((171.0, 1.7, .1), (160.2, 1.7, .1)):
                    if hair.facing(v, yy, a) > -.05 and 104 < a < 256:
                        tufts.append(blob(hair.pt(v, yy + .7 * math.sin(a), a, o), r + .4 * math.sin(a * .3)))
            g.shape(reg + tufts, C['hair'], hair.span(v))
            for a in range(80, 281, 16):
                g.lines(hair.curves(v, [(y, a + 4 * math.sin(y * .5 + a)) for y in (160.5, 163.5, 166.5, 169.5)]),
                        C['hair_lo'], .4, .55)
        parts.append((31, draw_hair))
