"""Mrs Pettigrew, postmistress. Stamps, string, onions, and biscuits for
anyone with sixpence. Looks at you over her glasses.
A flowered pinny over a plum cardigan, a long charcoal skirt, thick
stockings, black lace-ups; grey hair in a bun with a pencil through it."""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))   # svg.py is next door
import math
from svg import mix
from figure import Form, blob, smooth_open, path_d, ink, LIGHT, DARK
from person import Person, lerp, cm_deg


class Pettigrew(Person):
    name = 'Mrs Pettigrew'
    key = 'pettigrew'
    head_y = 138
    hip_y, knee_y, ankle_y = 70, 39, 7
    hip_w, foot_w = 9.5, 7.2
    sh_y, sh_w = 114.5, 13.4
    upper_arm, fore_arm, hand_len = 22, 19.5, 7.4
    stride, bob, arm_swing = 36, 1.5, 12
    sway, twist, arm_out, elbow, toe_out = 2.6, 5, 9, 30, 15
    heel, ball, toe = 4.5, 8.0, 12.5
    foot_r = .88
    walk_drop, lift = 1.0, 6.0
    thigh = [(0, 9.5), (.5, 8.0), (1, 5.6)]
    shin = [(0, 5.6), (.3, 5.9), (.8, 4.0), (1, 3.6)]
    upper = [(0, 5.3), (.5, 5.0), (1, 4.4)]
    fore = [(0, 4.4), (.3, 4.4), (1, 3.3)]
    palm = [(0, 2.4), (.45, 3.1), (1, 2.0)]
    C = dict(skin='#f3cdb6', hair='#cfccd0', hair_lo='#8e8996', hair_hi='#f6f3f4',
             cardi='#7d4a78', sleeve='#7d4a78', cuff='#653b62', blouse='#f5eddd',
             pinny='#86b8ae', pinny2='#5e948a', flower='#e9788c', flower2='#f5d66e', leaf='#4f8a5c',
             skirt='#4b4654', legs='#b58f6f', boot='#2c262b', boot2='#40363c', sole='#151113',
             brass='#e7c066', frame='#7a6640', pencil='#e9b93a')
    face = dict(Person.face, eye_phi=22, eye_w=9.6, eye_h=1.35, tilt=.1, iris=1.0, iris_c='#5d8199', lash=.38,
                brow_y=3.6, brow_c='#a39da6', brow_t=.5, brow_arch=1.0, brow_tilt=-.3, nose_y=-4.6, nose_out=2.3,
                mouth_y=-8.0, mouth_w=10.5, lip_c='#c4756e', lip=.6, blush='#ea7f78', lower_lid=True, smile=.55,
                gaze=0)

    def flowers(self, v, g, form, y0, y1, lim, seed=0):
        s, C = g.s, self.C
        row = 0
        y = y0 + 2.5
        while y < y1 - 1.5:
            off = (row % 2) * 9 + seed * 5
            a = -lim + 5 + off % 18
            while a < lim - 4:
                yy = y + 1.1 * math.sin(a * .9 + row)
                if form.y0 < yy < form.y1 and form.facing(v, yy, a) > .28:
                    p = form.pt(v, yy, a, .15)
                    k = .55 + .45 * form.facing(v, yy, a)
                    s.ellipse(p[0] + .9 * k, p[1] + .9, .7 * k, .45, C['leaf'], .9)
                    s.ellipse(p[0], p[1], 1.05 * k, 1.05, C['flower'])
                    s.ellipse(p[0], p[1], .42 * k, .42, C['flower2'])
                a += 18
            y += 6.2
            row += 1

    def build(self, v, g, P, parts):
        C, s = self.C, g.s
        at = self.body_at(P)
        walk, ph = P['walk'], P['phase'] * 2 * math.pi
        self.add_legs(v, g, P, parts, 'stockings')
        self.add_arms(v, g, P, parts)

        # ---- skirt, and the pinny's lower half over it ----
        skirt = Form([(86, 17.0, 15.0, 2.0), (76, 20.0, 17.4, 1.5), self.hem(P, 60, 21.6, 18.6, 1.0, 8.4),
                      self.hem(P, 44, 21.8, 18.8, .5, 7.4), self.hem(P, 31, 21.4, 18.4, .3, 6.8)], at=at, yaw=P['yaw_p'])

        def lim(y):
            return 60 * min(1.0, max(0.0, (y - 37) / 7)) ** .5

        def draw_skirt():
            sp = skirt.span(v)
            g.shape([skirt.outline(v)], C['skirt'], sp)
            for a in range(-170, 181, 24):
                g.lines(skirt.curves(v, [(y, a) for y in (32, 44, 58, 72)]), mix(C['skirt'], DARK, .3), .5, .6)
            pin = skirt.region(v, 37, 86, lambda y: -lim(y), lim)
            g.shape(pin, C['pinny'], sp, w=.5)
            self.flowers(v, g, skirt, 39, 85, 54)
            # the pocket, with a roll of stamps peeping out
            pk = skirt.patch(v, [(72, 16), (72, 40), (61, 41), (60, 28), (61, 15)], .25, need=.15)
            if pk:
                roll = skirt.patch(v, [(75.5, 22), (75.5, 30), (71.5, 30), (71.5, 22)], .2, need=.15)
                g.flat([roll], '#f3ead4', stroke=ink('#d9c9a0', .5), w=.3)
                g.flat([pk], mix(C['pinny'], LIGHT, .18), stroke=C['pinny2'], w=.5)
            g.lines(skirt.curves(v, [(y, lim(y) - 2.5) for y in range(39, 86, 3)]), C['pinny2'], .45, .8)
            g.lines(skirt.curves(v, [(y, -lim(y) + 2.5) for y in range(39, 86, 3)]), C['pinny2'], .45, .8)
            # apron strings hanging down behind
            for a in (171, 189):
                g.shape(skirt.region(v, 66, 86, a - 3, a + 3), C['pinny'], sp, w=.4)
            top = skirt.pt(v, 85, 0)[1]
            g.shade([skirt.band(v, 74, 86)], top, top + 9, .25)
        parts.append((-50, draw_skirt))

        # ---- cardigan, blouse, the pinny's bib ----
        bod = Form([(82, 17.6, 15.6, 2.4), (90, 18.4, 16.8, 3.4), (98, 18.0, 16.6, 4.0), (105, 17.2, 15.6, 3.6),
                    (111, 15.8, 12.6, 1.6), (116, 14.2, 10.0, .2), (119.5, 10.5, 7.6, -.2), (122.5, 6.4, 5.8, 0)],
                   at=at, yaw=P['yaw_t'])

        def draw_bodice():
            sp = bod.span(v)
            g.shape([bod.outline(v)], C['cardi'], sp)
            # ribbing at the cardigan's edges
            for sgn in (1, -1):
                g.lines(bod.curves(v, [(y, sgn * (50 + (y - 84) * .1)) for y in range(84, 119, 3)]), C['cuff'], .7)
            g.shape(bod.region(v, 107, 122.5, lambda y: -(4 + (y - 107) * 1.9), lambda y: 4 + (y - 107) * 1.9),
                    C['blouse'], sp, w=.45)
            bib = bod.region(v, 82, 109.5, -40, 40)
            g.shape(bib, C['pinny'], sp, w=.5)
            for sgn in (1, -1):
                g.shape(bod.region(v, 109, 121.5, lambda y: sgn * 30 - 4.5 - (y - 109) * .5 * sgn,
                                   lambda y: sgn * 30 + 4.5 - (y - 109) * .5 * sgn), C['pinny'], sp, w=.45)
                # the straps cross at the back
                g.shape(bod.region(v, 86, 121.5, lambda y: 180 + sgn * (4 + (y - 86) * .75) - 4,
                                   lambda y: 180 + sgn * (4 + (y - 86) * .75) + 4), C['pinny'], sp, w=.45)
            self.flowers(v, g, bod, 87, 109, 36, 1)
            g.lines(bod.curves(v, [(108.3, a) for a in range(-38, 39, 6)]), C['pinny2'], .45, .8)
            # the waist tie, and its bow behind
            g.shape([bod.band(v, 83.2, 86.6)], C['pinny2'], sp, w=.45)
            for sgn in (1, -1):
                bow = bod.patch(v, [(85, 180), (89.5, 180 + sgn * 10), (90, 180 + sgn * 22), (84, 180 + sgn * 24),
                                    (81, 180 + sgn * 12)], 1.2, need=.1)
                g.flat([bow], C['pinny'], stroke=C['pinny2'], w=.5)
            knot = bod.patch(v, [(87, 175), (87, 185), (83, 185), (83, 175)], 1.6, need=.2)
            g.flat([knot], C['pinny2'])
            # collar and brooch
            for sgn in (1, -1):
                col = bod.patch(v, [(122.3, sgn * 4), (122.6, sgn * 40), (119.2, sgn * 38), (116.6, sgn * 20),
                                    (118, sgn * 5)], .35, need=.12)
                g.flat([col], C['blouse'], stroke=ink(C['blouse'], .35), w=.4)
            if bod.facing(v, 117.6, 0) > .2:
                p = bod.pt(v, 117.6, 0, .5)
                s.ellipse(p[0], p[1], 1.5, 1.8, C['brass'])
                s.ellipse(p[0], p[1], 1.0, 1.3, '#f0c9c0')
            # a soft shadow under her bust
            yb = bod.pt(v, 97, 0)[1]
            g.shade(bod.region(v, 86.6, 97, -40, 40), yb - 1, yb + 8, .16)
        parts.append((0, draw_bodice))

        neck = Form([(119, 5.6, 5.6, 0), (123, 5.2, 5.4, .4), (127, 5.4, 5.6, .8)], at=at)
        parts.append((11, lambda: g.shape([neck.outline(v)], C['skin'], neck.span(v))))

        # ---- head ----
        hat_ = (at[0] * .7, at[1], at[2] + .5)
        head = Form([(123.2, 4.4, 5.4, 2.8), (124.6, 7.3, 8.0, 2.0), (127, 9.0, 9.6, 1.2), (130.5, 9.8, 10.4, .7),
                     (134.5, 10.0, 10.8, .4), (139.5, 9.8, 10.9, .1), (144, 8.7, 9.9, 0), (147.4, 6.2, 7.2, -.1),
                     (149, 2.8, 3.3, -.1), (149.4, .3, .4, -.1)], at=hat_, step=.8)
        EYE = 136.4
        hair = Form([(129.5, 8.6, 8.2, -3.4), (133, 10.7, 10.7, -1.5), (139, 11.0, 11.8, -.6), (144.5, 10.0, 11.1, -.4),
                     (148.5, 7.4, 8.5, -.3), (150.7, 3.3, 3.9, -.3), (151.3, .4, .5, -.3)], at=hat_, step=.8)
        bun = Form([(144.8, .5, .5, -9.6), (145.8, 3.4, 3.4, -9.6), (148.2, 5.1, 5.1, -9.6), (150.8, 5.2, 5.2, -9.6),
                    (153.2, 3.9, 3.9, -9.6), (154.6, 1.4, 1.4, -9.6), (155, .3, .3, -9.6)], at=hat_, step=.7)

        def w(y):
            if y >= 146.4:
                return 0
            if y >= 141.5:
                return 70 * (1 - ((y - 141.5) / 4.9) ** 2)
            if y >= 134.2:
                return 70 + (141.5 - y) * 1.1
            return 78 + (134.2 - y) * 11

        def draw_bun():
            g.shape([bun.outline(v)], C['hair'], bun.span(v))
            for a in range(0, 360, 45):
                g.lines(bun.curves(v, [(y, a + (y - 146) * 9) for y in (146.5, 148.5, 150.5, 152.5, 154)]),
                        C['hair_lo'], .45, .6)
            a0, a1 = v.p(hat_[0] + 5.5, hat_[1] + 147.5, hat_[2] - 7), v.p(hat_[0] - 9, hat_[1] + 156, hat_[2] - 13)
            s.line(a0[0], a0[1], a1[0], a1[1], ink(C['pencil'], .5), 1.5)
            s.line(a0[0], a0[1], a1[0], a1[1], C['pencil'], .95)
            t = lerp(a0, a1, .93)
            s.line(t[0], t[1], a1[0], a1[1], '#e58a8a', 1.0)
        parts.append((28.5 if v.c > .2 else 32, draw_bun))

        def draw_head():
            g.shape([head.outline(v)], C['skin'], head.span(v), k=.8)
            top = head.pt(v, 145, 0)[1]
            g.shade([head.band(v, 139, 147)], top, top + 6, .14, '#7a4a4a')
            self.wrinkles(v, g, head, [
                [(EYE - 3.2, sg * 11), (EYE - 5.6, sg * 15), (EYE - 8.4, sg * 16.5)] for sg in (1, -1)] + [
                [(EYE + .9, sg * 35), (EYE + .1, sg * 40)] for sg in (1, -1)] + [
                [(EYE - .9, sg * 35.5), (EYE - 1.9, sg * 40)] for sg in (1, -1)] + [
                [(125.9 + .8 * (a / 40) ** 2, a) for a in range(-40, 41, 10)]])
            self.draw_face(v, g, head, EYE)
            self.glasses(v, g, head, EYE - 1.5, 22, 2.9, C['frame'])
        parts.append((30, draw_head))
        for side in (1, -1):
            self.ear(v, g, head, EYE - .6, side, parts, 30)

        def draw_hair():
            reg = hair.region(v, hair.y0, hair.y1, w, lambda y: 360 - w(y), step=.6)
            g.shape(reg, C['hair'], hair.span(v))
            # set waves, brushed back to the bun
            for yy in (136.5, 140.5, 144.2, 147.4):
                for sg in (1, -1):
                    g.lines(hair.curves(v, [(yy + .7 * math.sin(math.radians(a * 5)) + (a / 180) * 2.2, sg * a)
                                            for a in range(int(w(yy)) + 5, 181, 6)]), C['hair_lo'], .45, .6)
            g.sheen([hair.band(v, 142.5, 149)], C['hair_hi'], .55)
        parts.append((31, draw_hair))
