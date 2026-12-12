"""Evelyn Highblossom, on the new rig. Map-mender; the heroine.
Bottle-green belted coat, mustard scarf, tweed skirt, wool tights, stout
boots, a satchel on her left hip. Copper hair with a will of its own."""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))   # svg.py is next door
import math
from svg import Svg, mix
from figure import Form, Painter, capsule, blob, smooth_open, ink, LIGHT, DARK
from person import Person, lerp, cm_deg


class Evelyn(Person):
    name = 'Evelyn Highblossom'
    key = 'evelyn'
    head_y = 156
    hip_y, knee_y, ankle_y = 88, 48, 8
    hip_w, foot_w = 8.0, 5.2
    sh_y, sh_w = 134.2, 13.2
    arm_out, elbow = 6, 18
    upper_arm, fore_arm, hand_len = 26, 23, 8.2
    stride, bob, arm_swing = 60, 2.4, 21
    thigh = [(0, 8.4), (.5, 7.2), (1, 4.9)]
    shin = [(0, 4.9), (.28, 5.4), (.75, 3.6), (1, 3.1)]
    upper = [(0, 4.5), (.5, 3.9), (1, 3.4)]
    fore = [(0, 3.4), (.3, 3.5), (1, 2.7)]
    C = dict(skin='#f6d3bc', hair='#b8501f', hair_hi='#ee9a55', hair_lo='#7a2c14',
             coat='#2f6a50', coat_hi='#3f8565', sleeve='#2f6a50', cuff='#275944', lining='#6a3a2a',
             belt='#6b4322', brass='#e7c066', scarf='#e8a936', scarf2='#c98a22',
             skirt='#96563f', check='#c98a66', check2='#6f3a2b',
             legs='#4c3b3c', boot='#5a3521', boot2='#7b4e31', sole='#24160f',
             satchel='#9a6936', strap='#7a4e27')
    face = dict(Person.face, iris_c='#4f7a43', brow_c='#8a3f1c', lip_c='#cf5f5f')

    def build(self, v, g, P, parts):
        C, s = self.C, g.s
        at = self.body_at(P)
        walk, ph = P['walk'], P['phase'] * 2 * math.pi
        sep = abs(P['legs'][1]['knee'][2] - P['legs'][-1]['knee'][2])
        lead = (P['legs'][1]['knee'][2] + P['legs'][-1]['knee'][2]) / 2
        front = v.c > .3

        self.add_legs(v, g, P, parts, 'boots')
        self.add_arms(v, g, P, parts)

        # ---- skirt: tweed, to the knee ----
        skirt = Form([(104, 11.6, 9.2), (96, 15.6, 12.6), self.hem(P, 84, 17.6, 14.2, 0, 8.6),
                      self.hem(P, 66, 18.6, 15.0, 0, 7.4), self.hem(P, 53, 19.2, 15.4, 0, 6.6)],
                     at=at, yaw=P['yaw_p'])
        coat_sk = Form([(105, 11.9, 9.5), (100, 14.0, 11.2), (92, 17.4, 14.0, -.2),
                        self.hem(P, 82, 19.6, 15.6, -.3, 10.2), self.hem(P, 71, 21.0, 16.6, -.3, 9.2)],
                       at=at, yaw=P['yaw_p'])

        def draw_skirt():
            o = skirt.outline(v)
            g.shape([o], C['skirt'], skirt.span(v))
            for yy in (60, 67, 74):
                g.lines(skirt.curves(v, [(yy, a) for a in range(-180, 181, 6)]), C['check'], .5, .55)
            for a in range(-170, 181, 20):
                g.lines(skirt.curves(v, [(yy, a) for yy in (54, 60, 68, 78)]), C['check2'], .45, .5)
            for a in range(-160, 181, 20):
                g.lines(skirt.curves(v, [(yy, a) for yy in (54, 60, 68, 78)]), C['check'], .35, .4)
            top = skirt.pt(v, 71, 0)[1]
            g.shade([skirt.band(v, 60, 74)], top - 1, top + 9, .42)           # the coat's shadow
            g.lines(skirt.curves(v, [(53.4, a) for a in range(-180, 181, 6)]), ink(C['skirt'], .4), .5, .6)
        parts.append((-50, draw_skirt))

        # ---- coat below the belt: flares, open at the front ----
        def gap(y):
            return .5 + 7 * (105 - y) / 34

        def draw_coat_skirt():
            reg = coat_sk.region(v, 71, 105, gap, lambda y: 360 - gap(y))
            sp = coat_sk.span(v)
            g.shape(reg, C['coat'], sp)
            hem = coat_sk.pt(v, 71, 0)[1]
            g.shade(reg, hem + 1.5, hem - 12, .26)                              # darker towards the hem
            for a in (-48, 48):
                pk = coat_sk.patch(v, [(92, a - 9), (92, a + 9), (89.6, a + 9.5), (89.6, a - 9.5)], .2, need=.15)
                g.flat([pk], mix(C['coat'], DARK, .2), stroke=ink(C['coat']), w=.35)
            # the vent at the back, and the front edges
            g.lines(coat_sk.curves(v, [(y, 180) for y in range(72, 97, 4)]), ink(C['coat'], .5), .5)
        parts.append((-40, draw_coat_skirt))

        # ---- satchel on the left hip ----
        bag = Form([(80.5, 4.2, 8.2), (83, 5.4, 9.6), (97, 5.4, 9.6), (99.5, 4.6, 8.6)],
                   at=(at[0] + 19.5, at[1], at[2] - 1.5), yaw=P['yaw_p'])

        def draw_bag():
            g.shape([bag.outline(v)], C['satchel'], bag.span(v))
            g.shape(bag.region(v, 89, 99.5, -180, 180) + bag.region(v, 89, 99.5, 0, 360), mix(C['satchel'], DARK, .12),
                    bag.span(v), line=False)
            g.lines(bag.curves(v, [(89, a) for a in range(-180, 181, 10)]), ink(C['satchel'], .5), .5)
            bk = bag.patch(v, [(90.5, 82), (90.5, 98), (86.5, 98), (86.5, 82)], .5, need=.2)
            g.flat([bk], C['brass'], stroke=ink(C['brass'], .5), w=.3)
        bd = bag.depth(v)
        parts.append((18 if bd > 2 else -55, draw_bag))

        # ---- the coat's bodice ----
        tat = (at[0], at[1], at[2])
        bod = Form([(101, 11.6, 9.4), (104.5, 10.6, 8.8), (110, 11.8, 9.7, .4), (116, 13.5, 10.8, 1.5),
                    (121.5, 14.0, 11.5, 2.5), (127, 14.0, 10.3, 1.2), (132, 13.6, 9.0, .2), (136, 12.6, 7.9, -.3),
                    (138.6, 10.2, 6.8, -.4), (141.5, 5.8, 5.4, -.2)], at=tat, yaw=P['yaw_t'])

        def strap_f(y):
            return -40 + (137 - y) / 33 * 104

        def strap_b(y):
            return 220 - (137 - y) / 33 * 104

        def draw_bodice():
            sp = bod.span(v)
            g.shape([bod.outline(v)], C['coat'], sp)
            # a soft light on the bust, a shadow under it
            if v.c > -.2:
                hl = bod.patch(v, [(121.5 + 3.2 * math.sin(t), -7 + 26 * math.cos(t)) for t in
                                   [i * math.pi / 8 for i in range(16)]], .1, need=.15)
                g.flat([hl], C['coat_hi'], .45)
                yb = bod.pt(v, 116.5, 0)[1]
                g.shade(bod.region(v, 108, 116.5, -70, 70), yb, yb + 9, .2)
            # the front edge and two rows of brass buttons
            g.lines(bod.curves(v, [(y, 9 - (y - 104) * .08) for y in range(104, 130, 3)]), ink(C['coat'], .5), .5)
            for yy in (109.5, 116, 122.5):
                for a in (-7, 9 + 14):
                    if bod.facing(v, yy, a) > .2:
                        p = bod.pt(v, yy, a, .3)
                        s.circle(p[0], p[1], 1.05, ink(C['brass'], .5))
                        s.circle(p[0] - .12, p[1] - .12, .82, C['brass'])
                        s.circle(p[0] - .35, p[1] - .35, .28, LIGHT, .8)
            # lapels
            for sgn in (1, -1):
                lp = bod.patch(v, [(138, sgn * 16), (137, sgn * 30), (130, sgn * 24), (124.5, sgn * 9), (127, sgn * 7)],
                               .25, need=.12)
                g.flat([lp], C['coat_hi'], stroke=ink(C['coat'], .55), w=.45)
            # satchel strap, front and back
            for fn_ in (strap_f, strap_b):
                g.shape(bod.region(v, 104, 137.5, lambda y: fn_(y) - 4.6, lambda y: fn_(y) + 4.6), C['strap'], sp, w=.5)
            # belt and buckle
            g.shape([bod.band(v, 102.9, 106.1)], C['belt'], sp, w=.5)
            bk = bod.patch(v, [(106.6, -5), (106.6, 5), (102.4, 5), (102.4, -5)], .35, need=.12)
            g.flat([bk], C['brass'], stroke=ink(C['brass'], .5), w=.4)
            bk2 = bod.patch(v, [(105.5, -2.4), (105.5, 2.4), (103.5, 2.4), (103.5, -2.4)], .4, need=.25)
            g.flat([bk2], C['belt'])
            # scarf tail down her left front
            tail = bod.region(v, 111, 138, lambda y: 8 + (138 - y) * .12, lambda y: 25 + (138 - y) * .2)
            g.shape(tail, C['scarf'], sp, w=.5)
            for a in (11, 15.5, 20, 24.5, 29):
                g.lines(bod.curves(v, [(111.6, a), (109.2, a + .6)], .3), C['scarf2'], .55)
            g.lines(bod.curves(v, [(y, 17 + (138 - y) * .16) for y in range(113, 137, 4)], .3), C['scarf2'], .4, .7)
        parts.append((0, draw_bodice))

        # ---- neck and scarf ----
        neck = Form([(134, 4.8, 5.0, -.6), (140, 4.0, 4.3, .2), (146, 4.2, 4.5, .6)], at=at)
        scarf = Form([(134.5, 8.6, 7.8, -.2), (137, 9.3, 8.6, .1), (140.5, 8.6, 8.2, .3), (143, 6.6, 6.6, .4)], at=at,
                     yaw=P['yaw_t'])

        def draw_scarf():
            g.shape([neck.outline(v)], C['skin'], neck.span(v))
            sp = scarf.span(v)
            g.shape([scarf.outline(v)], C['scarf'], sp)
            g.lines(scarf.curves(v, [(139.2 + .5 * math.sin(math.radians(a * 2)), a) for a in range(-180, 181, 8)]),
                    C['scarf2'], .5, .8)
            g.lines(scarf.curves(v, [(136.4 + .4 * math.sin(math.radians(a * 3)), a) for a in range(-180, 181, 8)]),
                    C['scarf2'], .4, .6)
        parts.append((12, draw_scarf))

        # ---- head ----
        hat_ = (at[0] * .7, at[1], at[2])
        head = Form([(140.4, 2.9, 3.7, 4.5), (142, 5.5, 6.3, 3.2), (144.9, 7.6, 8.5, 1.8), (148.4, 8.8, 9.8, .7),
                     (152.8, 9.3, 10.5, .2), (157.8, 9.3, 11.1, .1), (162.9, 8.4, 10.2, -.1), (166.8, 6.1, 7.4, -.2),
                     (168.6, 2.8, 3.5, -.2), (169, .3, .4, -.2)], at=hat_, step=.8)
        EYE = 152.4

        # hair: bounces a beat behind her steps
        bounce = 1.3 * math.sin(2 * ph - 1.2) if walk else 0
        back = (-1.2 - .9 * math.cos(2 * ph - .7)) if walk else 0

        def hs(y, rx, rz, cz):
            w = max(0.0, (150 - y) / 30)
            wave = .7 * math.sin(y * .42)
            return (y + w * bounce, rx + wave, rz + wave * .7, cz + w * back)
        hair = Form([hs(118.5, 6.5, 5.2, -7.2), hs(122, 12.2, 8.6, -6.2), hs(126.5, 14.6, 10.2, -5.4),
                     hs(133, 14.0, 10.6, -4.6), hs(140, 13.9, 11.6, -3.6), (148.5, 12.9, 12.0, -3.0),
                     (154, 12.9, 13.2, -1.6), (160, 12.6, 13.6, -1.0), (165.5, 11.2, 12.4, -.7), (170, 7.8, 8.8, -.5),
                     (172.2, 3.4, 4.0, -.4), (173, .4, .5, -.4)], at=hat_, step=1.0)

        def wl(y):                                  # the face shows from -wr to wl degrees
            if y >= 164.5:
                return 0
            if y >= 157.5:
                return 60 * (1 - ((y - 157.5) / 7) ** 1.7)
            if y >= 144:
                return 60 + (157.5 - y) * .45
            if y >= 139.5:
                return 66 + (144 - y) * 6
            return 93

        def wr(y):
            if y >= 164.5:
                return 0
            if y >= 161.4:
                return -min(13, (164.5 - y) * 9)
            if y >= 154.5:
                return -13 + 73 * (1 - ((y - 154.5) / 6.9) ** 1.4)
            if y >= 144:
                return 60 + (154.5 - y) * .57
            if y >= 139.5:
                return 66 + (144 - y) * 6
            return 93

        hsp = hair.span(v)

        def draw_hair_back():
            g.shape([hair.outline(v)], mix(C['hair'], C['hair_lo'], .75), hsp)
        if v.c > .1:
            parts.append((-10, draw_hair_back))

        def curls(y0):
            out = []
            for a in range(120, 241, 24):
                if hair.facing(v, y0, a) > .02:
                    p = hair.pt(v, y0 + 1.2 * math.sin(a * .11), a, -1.6)
                    out.append(blob(p, 3.0 + .4 * math.sin(a * .07)))
            return out

        def draw_head():
            g.shape([head.outline(v)], C['skin'], head.span(v), k=.8)
            top = head.pt(v, 163, 0)[1]
            g.shade([head.band(v, 155, 165)], top, top + 8, .2, '#7a3a2a')       # the fringe's shadow
            self.draw_face(v, g, head, EYE)
        parts.append((30, draw_head))

        def draw_hair():
            reg = hair.region(v, hair.y0, hair.y1, wl, lambda y: 360 - wr(y), step=.7)
            g.shape(reg + curls(hair.y0 + 2.8), C['hair'], hsp)
            # locks: darker lines flowing down, lighter ones beside them
            for a in range(70, 291, 19):
                g.lines(hair.curves(v, [(y, a + 6 * math.sin(y * .2 + a * .7)) for y in range(int(hair.y0) + 3, 163, 3)]),
                        C['hair_lo'], .5, .5)
            for a in range(79, 291, 38):
                g.lines(hair.curves(v, [(y, a + 6 * math.sin(y * .2 + a * .7 - .5)) for y in range(124, 158, 3)]),
                        C['hair_hi'], .7, .55)
            # the fringe sweeping across from her parting
            for a0, a1, yy in ((-58, 24, 163.6), (-56, 10, 161.6), (-52, -6, 159.4)):
                g.lines(hair.curves(v, [(yy + 3.4 * ((a - a0) / (a1 - a0)) ** 1.5 + .8, a) for a in range(a0, a1 + 1, 5)]),
                        C['hair_lo'], .5, .5)
            # the shine: a soft band round the crown
            g.sheen([hair.band(v, 160, 169)], C['hair_hi'], .5)
        parts.append((31, draw_hair))
