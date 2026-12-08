"""evelyn.py: Evelyn Highblossom's walk cycles, as SVG frames.

Each frame is 48 by 72 units, her feet on the line y = 70 at x = 24 (the
game puts that point on the ground). Three looks: side (facing right; the
game flips it for left), front (walking towards us) and back. Six walking
frames each and a standing one. Everything is worked out from a few
joint angles per frame, so the cycle is smooth and the hair and skirt
move a beat behind her steps.
"""
import math
from svg import Svg, limb, smooth_d, f

W, H = 48, 72
GROUND = 70

C = dict(
    skin='#f4d6c0', skin2='#e3b49a', blush='#ee8f8c', lips='#c25a55', eye='#3b2a24', white='#fbf3ea',
    hair='#a9471f', hair2='#c9622c', hair3='#e58b4a', hair0='#7a2f16',
    coat='#2f5d48', coat2='#234737', coat3='#40765b', lining='#6a3a2a',
    belt='#5a3920', buckle='#e0bb62', scarf='#e3a53a', scarf2='#b9822a', scarf3='#f2c766',
    skirt='#8b4f3b', skirt2='#6e3c2d', check='#b06e52',
    tights='#4a3a37', tights2='#3a2c2a', boot='#45291b', boot2='#6c4430', sole='#2a1910',
    satchel='#8d5f35', satchel2='#6b4526', strap='#6a4426',
)


def walk_phase(i, n=6):
    return 2 * math.pi * i / n


# ---------------------------------------------------------------- side view
def side(i, walking=True):
    s = Svg(W, H)
    p = walk_phase(i) if walking else 0
    amp = 1.0 if walking else 0.0
    swing = 33 * math.sin(p) * amp            # near leg's angle, degrees forward
    bob = -1.1 * (1 - abs(math.sin(p))) * amp  # highest as the legs pass
    hip = (24.0, 45.5 + bob)

    def leg(angle, bend, shade):
        a = math.radians(angle)
        knee = (hip[0] + math.sin(a) * 10.5, hip[1] + math.cos(a) * 10.5)
        b = math.radians(angle - bend)
        ankle = (knee[0] + math.sin(b) * 11.5, knee[1] + math.cos(b) * 11.5)
        # feet stay on the ground: lift the whole leg so the lower foot touches
        return knee, ankle

    # Each leg's angle and knee bend: the leg swinging forward bends.
    legs = []
    for k, sign in ((0, 1), (1, -1)):
        ang = swing * sign
        ph = p + (0 if sign == 1 else math.pi)
        bend = (38 * max(0.0, math.cos(ph)) ** 1.5 + 3) * amp
        legs.append((ang, bend, k))
    # ground the lowest ankle
    ankles = []
    for ang, bend, k in legs:
        kn, an = leg(ang, bend, k)
        ankles.append(an[1])
    lift = (GROUND - 3.2) - max(ankles)
    hip = (hip[0], hip[1] + lift)
    sh = (24.6, 23.2 + bob + lift)            # shoulder

    def draw_leg(ang, bend, far):
        kn, an = leg(ang, bend, 0)
        kn = (kn[0], kn[1] + lift); an = (an[0], an[1] + lift)
        col = C['tights2'] if far else C['tights']
        s.poly(limb(hip, kn, 4.4, 3.4), col)
        s.circle(*kn, 1.7, col)
        s.poly(limb(kn, an, 3.4, 2.5), col)
        # the boot: sits along the ground, toe forward (to the right)
        toe_lift = max(0.0, (GROUND - 1 - an[1] - 2.2)) * 0.6
        bc = C['boot'] if not far else '#382115'
        s.path(f'M{f(an[0]-1.9)},{f(an[1]-2.4)} L{f(an[0]+1.6)},{f(an[1]-2.4)} '
               f'Q{f(an[0]+2.6)},{f(an[1]+.2)} {f(an[0]+4.6)},{f(an[1]+1.1-toe_lift)} '
               f'Q{f(an[0]+5.6)},{f(an[1]+2.6-toe_lift)} {f(an[0]+4.2)},{f(an[1]+3.1-toe_lift)} '
               f'L{f(an[0]-2.2)},{f(an[1]+3.1)} Q{f(an[0]-2.8)},{f(an[1])} {f(an[0]-1.9)},{f(an[1]-2.4)} Z', bc)
        s.path(f'M{f(an[0]-2.2)},{f(an[1]+2.4)} L{f(an[0]+4.4)},{f(an[1]+2.4-toe_lift)} '
               f'L{f(an[0]+4.2)},{f(an[1]+3.2-toe_lift)} L{f(an[0]-2.2)},{f(an[1]+3.2)} Z', C['sole'])
        if not far:
            s.line(an[0] - 1.2, an[1] - 1.6, an[0] + 1.0, an[1] - 1.6, C['boot2'], .6)

    def arm(angle, far):
        a = math.radians(angle)
        elbow = (sh[0] + math.sin(a) * 8.2, sh[1] + math.cos(a) * 8.2)
        b = math.radians(angle + 14 + abs(angle) * .35)
        hand = (elbow[0] + math.sin(b) * 7.6, elbow[1] + math.cos(b) * 7.6)
        col = C['coat2'] if far else C['coat']
        s.poly(limb(sh, elbow, 4.0, 3.4), col)
        s.circle(*elbow, 1.7, col)
        s.poly(limb(elbow, hand, 3.4, 3.0), col)
        cuff = (elbow[0] + (hand[0] - elbow[0]) * .86, elbow[1] + (hand[1] - elbow[1]) * .86)
        s.poly(limb(cuff, hand, 3.3, 3.2), C['coat3'] if not far else C['coat2'])
        s.circle(hand[0] + math.sin(b) * 1.1, hand[1] + math.cos(b) * 1.1, 1.45, C['skin2'] if far else C['skin'])

    # hair behind (lags the step a little: sways back and bounces)
    hb = 0.8 * math.sin(2 * p - 1.1) * amp
    hx = -0.7 - 0.5 * math.cos(2 * p - 0.8) * amp
    head = (25.6, 14.6 + bob + lift)
    hx0, hy0 = head[0] + hx, head[1] + hb * .5
    back = [(hx0 - 6.2, hy0 - 3), (hx0 - 7.4, hy0 + 3.2), (hx0 - 8.2 + hb * .3, hy0 + 8.6 + hb),
            (hx0 - 6.0, hy0 + 12.6 + hb), (hx0 - 3.4, hy0 + 11.0 + hb * .8), (hx0 - 1.2, hy0 + 12.8 + hb),
            (hx0 + .6, hy0 + 9.0 + hb * .6), (hx0 + 2.4, hy0 + 2), (hx0 + 4.5, hy0 - 4.5), (hx0 - .8, hy0 - 7.4)]
    s.smooth(back, C['hair0'])

    far_leg = legs[1] if True else None
    # far arm and far leg first
    draw_leg(legs[1][0], legs[1][1], True)
    draw_leg(legs[0][0], legs[0][1], False)
    arm(-swing * .85 * (1 if walking else 0) + (0 if walking else 2), True)

    # skirt (A-line, sways)
    sway = 1.3 * math.sin(p - .6) * amp
    wy = 38.6 + bob + lift
    skirt = f'M20.4,{f(wy)} L28.4,{f(wy)} Q{f(30.4+sway*.4)},{f(wy+7)} {f(31.4+sway)},{f(wy+13.4)} ' \
            f'Q{f(24.4+sway*.5)},{f(wy+15.2)} {f(16.8+sway)},{f(wy+13.2)} Q{f(18.2+sway*.3)},{f(wy+7)} 20.4,{f(wy)} Z'
    s.path(skirt, C['skirt'])
    for k in range(3):
        yy = wy + 5 + k * 3.4
        s.line(18.2 + sway * .3 * k / 2, yy, 30.6 + sway * .6 * k / 2, yy + .2, C['check'], .45, .7)
    s.line(25, wy + 1, 25 + sway * .4, wy + 14, C['skirt2'], .6, .7)

    # satchel on the far hip (behind the coat skirt)
    s.path(smooth_d([(17.2, wy - 1), (21.2, wy - 1.4), (21.6, wy + 5.5), (17.0, wy + 6)]), C['satchel2'])

    # coat: fitted bodice, belted, a short flared peplum over the hips
    cy = sh[1]
    bodice = [(20.6, cy - 1.0), (27.2, cy - 1.6), (29.2, cy + 3.4), (28.6, cy + 9.6), (27.6, wy - .3),
              (21.2, wy - .3), (20.0, cy + 9.2), (19.6, cy + 3.2)]
    s.smooth(bodice, C['coat'])
    s.path(f'M{f(20.0)},{f(cy+2)} Q{f(21.8)},{f(cy+8)} {f(21.4)},{f(wy-1)}', None, stroke=C['coat2'], sw=.7)
    # bust line: a soft curve and a highlight, so her figure reads in a coat
    s.path(f'M{f(27.4)},{f(cy+2.2)} Q{f(30.0)},{f(cy+5.8)} {f(28.2)},{f(cy+9.2)}', None, stroke=C['coat2'], sw=.8)
    s.ellipse(27.4, cy + 5.2, 1.6, 2.4, C['coat3'], .5)
    s.path(f'M20.6,{f(wy)} L28.2,{f(wy)} Q{f(29.6+sway*.3)},{f(wy+3)} {f(30.2+sway*.4)},{f(wy+5.4)} '
           f'Q{f(24.4)},{f(wy+6.6)} {f(18.6+sway*.4)},{f(wy+5.2)} Q{f(19.4)},{f(wy+3)} 20.6,{f(wy)} Z', C['coat'])
    s.path(f'M{f(22.6)},{f(wy+1)} L{f(21.4 + sway*.3)},{f(wy+6.2)}', None, stroke=C['coat2'], sw=.6)
    s.rect(20.2, wy - 1.4, 8.6, 2.0, C['belt'], rx=.6)
    s.rect(26.4, wy - 1.6, 1.9, 2.4, C['buckle'], rx=.3)
    # strap across her
    s.line(26.6, cy - .8, 20.4, wy - 1.2, C['strap'], 1.0)
    # scarf
    s.path(smooth_d([(22.0, cy - 3.4), (27.6, cy - 3.6), (28.6, cy - .6), (25.4, cy + 1.2), (21.6, cy + .2)]), C['scarf'])
    tail = [(22.4, cy), (24.0, cy + .2), (23.2 + hx * .4, cy + 7.2 + hb * .3), (21.4 + hx * .5, cy + 6.6 + hb * .3)]
    s.smooth(tail, C['scarf2'])
    s.line(23.0, cy - 2.6, 27.0, cy - 2.8, C['scarf3'], .5, .8)

    # neck and head
    s.poly(limb((25.4, head[1] + 4.4), (25.0, cy - 2.6), 3.2, 3.4), C['skin2'])
    s.ellipse(head[0], head[1], 5.0, 5.6, C['skin'])
    # face in profile: nose, lips, chin
    hxr = head[0] + 4.7
    s.path(f'M{f(hxr-.4)},{f(head[1]-.8)} Q{f(hxr+1.3)},{f(head[1]+1.2)} {f(hxr+.1)},{f(head[1]+1.9)} '
           f'L{f(hxr-1)},{f(head[1]+1.9)} Z', C['skin'])
    s.circle(hxr - .6, head[1] + 3.3, .55, C['lips'])
    s.ellipse(head[0] + 2.2, head[1] + 1.6, 1.4, 1.0, C['blush'], .45)
    s.ellipse(head[0] + 2.6, head[1] - .6, .62, .82, C['eye'])
    s.line(head[0] + 2.0, head[1] - 1.5, head[0] + 3.5, head[1] - 1.3, C['eye'], .45)
    s.line(head[0] + 1.6, head[1] - 2.6, head[0] + 3.6, head[1] - 2.7, C['hair0'], .55)

    # hair over the head: crown, fringe swept to the front, loose waves
    crown = [(hx0 - 5.8, hy0 - 1.4), (hx0 - 4.6, hy0 - 6.0), (hx0, hy0 - 7.6), (hx0 + 4.6, hy0 - 5.6),
             (hx0 + 6.0, hy0 - 2.2), (hx0 + 4.2, hy0 - 2.9), (hx0 + 1.8, hy0 - 2.0), (hx0 - .6, hy0 - .2),
             (hx0 - 1.6, hy0 + 3.4), (hx0 - 4.4, hy0 + 5.8)]
    s.smooth(crown, C['hair'])
    wave = [(hx0 - 1.8, hy0 + 1.2), (hx0 - .2, hy0 + 5.4 + hb * .5), (hx0 - 1.0, hy0 + 9.6 + hb),
            (hx0 - 3.2, hy0 + 10.6 + hb), (hx0 - 3.6, hy0 + 6.0 + hb * .6)]
    s.smooth(wave, C['hair2'])
    s.path(f'M{f(hx0-3.6)},{f(hy0-5.2)} Q{f(hx0+1)},{f(hy0-7.4)} {f(hx0+4.4)},{f(hy0-3.6)}', None, stroke=C['hair3'], sw=.8)
    s.path(f'M{f(hx0-5.8)},{f(hy0+1)} Q{f(hx0-6.8)},{f(hy0+6)} {f(hx0-4.8+hb*.3)},{f(hy0+10+hb)}', None, stroke=C['hair2'], sw=.7)
    s.path(f'M{f(hx0-1.4)},{f(hy0+4)} Q{f(hx0-.4)},{f(hy0+7)} {f(hx0-2.0)},{f(hy0+9.4+hb)}', None, stroke=C['hair3'], sw=.5)

    # near arm last, swinging opposite the near leg
    arm(-(-swing) * .85 if walking else -2, False)
    return s


# ---------------------------------------------------------------- front and back
def front(i, walking=True, back=False):
    s = Svg(W, H)
    p = walk_phase(i) if walking else 0
    amp = 1.0 if walking else 0.0
    bob = -1.0 * (1 - abs(math.sin(p))) * amp
    sway = 0.7 * math.sin(p) * amp             # hips and shoulders rock a touch
    hb = 0.9 * math.sin(2 * p - 1.1) * amp
    cx = 24
    sh_y = 23.6 + bob
    wy = 38.8 + bob

    def leg(side_, k):
        ph = p + (0 if k == 0 else math.pi)
        up = max(0.0, math.sin(ph)) * 3.0 * amp      # the swinging leg's foot lifts and comes closer
        x = cx + side_ * 2.5 + sway * .4
        hipp = (x, wy + 6)
        ankle = (x + side_ * .3, GROUND - 3 - up)
        knee = (x + side_ * .2 - side_ * up * .2, (hipp[1] + ankle[1]) / 2 - up * .2)
        col = C['tights'] if (k == 0) != back else C['tights2']
        s.poly(limb(hipp, knee, 4.2, 3.3), col)
        s.poly(limb(knee, ankle, 3.3, 2.6), col)
        bw = 3.4 + (0 if back else up * .25)
        s.path(smooth_d([(ankle[0] - bw / 2, ankle[1] - 2.4), (ankle[0] + bw / 2, ankle[1] - 2.4),
                         (ankle[0] + bw / 2 + .3, ankle[1] + 2.6), (ankle[0] - bw / 2 - .3, ankle[1] + 2.6)]), C['boot'])
        s.rect(ankle[0] - bw / 2 - .3, ankle[1] + 2.0, bw + .6, 1.0, C['sole'])

    def arm(side_, k):
        ph = p + (math.pi if k == 0 else 0)
        swing = math.sin(ph) * amp
        sh = (cx + side_ * 5.6 - sway * .3, sh_y + 1.2)
        elbow = (sh[0] + side_ * 1.4, sh[1] + 8.0 - abs(swing) * .4)
        hand = (elbow[0] + side_ * .4, elbow[1] + 7.2 - swing * 2.4 * (-1 if back else 1))
        col = C['coat']
        s.poly(limb(sh, elbow, 3.8, 3.2), col)
        s.circle(*elbow, 1.6, col)
        s.poly(limb(elbow, hand, 3.2, 3.0), col)
        s.poly(limb((elbow[0] + (hand[0] - elbow[0]) * .85, elbow[1] + (hand[1] - elbow[1]) * .85), hand, 3.2, 3.1), C['coat3'])
        s.circle(hand[0], hand[1] + 1.2, 1.45, C['skin'])

    head = (cx + sway * .2, 14.8 + bob)
    hx0, hy0 = head[0], head[1] + hb * .4
    # hair behind the head: falls to the shoulders in waves, bouncing
    backhair = [(hx0 - 6.2, hy0 - 2), (hx0 - 7.4, hy0 + 4), (hx0 - 7.8, hy0 + 9 + hb), (hx0 - 5.4, hy0 + 11.6 + hb),
                (hx0 - 2, hy0 + 10.2 + hb * .7), (hx0 + 2, hy0 + 10.2 + hb * .7), (hx0 + 5.4, hy0 + 11.6 + hb),
                (hx0 + 7.8, hy0 + 9 + hb), (hx0 + 7.4, hy0 + 4), (hx0 + 6.2, hy0 - 2), (hx0, hy0 - 7.6)]
    if not back:
        s.smooth(backhair, C['hair0'])

    leg(-1, 1 if not back else 0)
    leg(1, 0 if not back else 1)

    # skirt
    skirt = [(cx - 4.6, wy), (cx + 4.6, wy), (cx + 7.2 + sway * .5, wy + 13.4), (cx, wy + 14.6), (cx - 7.2 + sway * .5, wy + 13.4)]
    s.smooth(skirt, C['skirt'])
    for k in range(3):
        yy = wy + 5 + k * 3.2
        s.line(cx - 5.4 - k * .5 + sway * .3, yy, cx + 5.4 + k * .5 + sway * .3, yy, C['check'], .45, .7)
    for k in (-2.5, 0, 2.5):
        s.line(cx + k, wy + 1, cx + k * 1.4 + sway * .4, wy + 14, C['check'], .4, .5)

    arm(-1, 0)
    arm(1, 1)

    # coat: shoulders, a fitted waist, the peplum flaring over the hips
    cy = sh_y
    body = [(cx - 6.6 - sway * .3, cy - .4), (cx + 6.6 - sway * .3, cy - .4), (cx + 6.2, cy + 6), (cx + 4.4, wy - .4),
            (cx - 4.4, wy - .4), (cx - 6.2, cy + 6)]
    s.smooth(body, C['coat'], t=.35) if False else s.path(smooth_d(body, True, .35), C['coat'])
    pep = [(cx - 4.8, wy + .2), (cx + 4.8, wy + .2), (cx + 7.2 + sway * .3, wy + 5.6), (cx, wy + 6.6), (cx - 7.2 + sway * .3, wy + 5.6)]
    s.smooth(pep, C['coat'])
    if not back:
        # lapels and the curve of her figure
        s.path(f'M{f(cx-3.2)},{f(cy)} L{f(cx)},{f(cy+6.4)} L{f(cx+3.2)},{f(cy)}', None, stroke=C['coat2'], sw=.8)
        s.path(f'M{f(cx-5.2)},{f(cy+4.6)} Q{f(cx-2.6)},{f(cy+8.6)} {f(cx-.6)},{f(cy+7.0)}', None, stroke=C['coat2'], sw=.6)
        s.path(f'M{f(cx+5.2)},{f(cy+4.6)} Q{f(cx+2.6)},{f(cy+8.6)} {f(cx+.6)},{f(cy+7.0)}', None, stroke=C['coat2'], sw=.6)
        s.ellipse(cx - 3.0, cy + 5.4, 1.4, 1.8, C['coat3'], .45)
        s.ellipse(cx + 3.0, cy + 5.4, 1.4, 1.8, C['coat3'], .45)
        for by in (cy + 9.4, cy + 12.6):
            s.circle(cx, by, .5, C['buckle'])
        s.line(cx + 5.4, cy - .2, cx - 4.0, wy - 1.0, C['strap'], 1.0)
    else:
        s.line(cx, cy + 1, cx, wy - 1, C['coat2'], .7)
        s.path(f'M{f(cx-5.0)},{f(cy+3)} Q{f(cx)},{f(cy+5)} {f(cx+5.0)},{f(cy+3)}', None, stroke=C['coat2'], sw=.6)
        s.line(cx - 5.4, cy - .2, cx + 4.0, wy - 1.0, C['strap'], 1.0)
        s.path(smooth_d([(cx + 3.4, wy - 2), (cx + 7.4, wy - 2.2), (cx + 7.6, wy + 4.4), (cx + 3.2, wy + 4.6)]), C['satchel'])
        s.line(cx + 3.6, wy - .4, cx + 7.4, wy - .6, C['satchel2'], .7)
    s.rect(cx - 4.6, wy - 1.4, 9.2, 2.0, C['belt'], rx=.6)
    if not back:
        s.rect(cx - 1.0, wy - 1.6, 2.0, 2.4, C['buckle'], rx=.3)
    # scarf
    s.path(smooth_d([(cx - 4.4, cy - 3.0), (cx + 4.4, cy - 3.0), (cx + 4.6, cy + .2), (cx, cy + 1.6), (cx - 4.6, cy + .2)]), C['scarf'])
    if not back:
        s.smooth([(cx + 1.0, cy), (cx + 3.0, cy + .4), (cx + 3.2 - hb * .2, cy + 7.6), (cx + 1.2 - hb * .2, cy + 7.2)], C['scarf2'])
        s.line(cx - 3, cy - 2.2, cx + 3, cy - 2.2, C['scarf3'], .5, .8)
    # neck and head
    s.rect(head[0] - 1.6, head[1] + 3.6, 3.2, 3.4, C['skin2'])
    if back:
        hair = [(hx0 - 5.2, hy0 - 3), (hx0 - 5.6, hy0 + 2.5), (hx0 - 6.8, hy0 + 7 + hb), (hx0 - 6.4, hy0 + 10.6 + hb),
                (hx0 - 3.6, hy0 + 11.8 + hb), (hx0 - 1.2, hy0 + 10.4 + hb * .7), (hx0 + 1.4, hy0 + 11.8 + hb),
                (hx0 + 4.2, hy0 + 10.8 + hb), (hx0 + 6.6, hy0 + 10.2 + hb), (hx0 + 6.8, hy0 + 7 + hb),
                (hx0 + 5.6, hy0 + 2.5), (hx0 + 5.2, hy0 - 3), (hx0, hy0 - 7.4)]
        s.smooth(hair, C['hair'])
        for k in (-3.6, -1, 1.6, 4.2):
            s.path(f'M{f(hx0+k*.6)},{f(hy0-6)} Q{f(hx0+k*1.2)},{f(hy0+3)} {f(hx0+k*1.1+hb*.2)},{f(hy0+10+hb)}', None, stroke=C['hair2'], sw=.7)
        s.path(f'M{f(hx0-4)},{f(hy0-4.6)} Q{f(hx0)},{f(hy0-7.2)} {f(hx0+4)},{f(hy0-4.6)}', None, stroke=C['hair3'], sw=.7)
        return s
    s.ellipse(head[0], head[1], 5.0, 5.7, C['skin'])
    # face
    for side_ in (-1, 1):
        ex = head[0] + side_ * 2.0
        s.ellipse(ex, head[1] - .2, .95, 1.05, C['white'])
        s.ellipse(ex + .1 * side_, head[1] - .1, .62, .85, C['eye'])
        s.circle(ex + .3, head[1] - .45, .2, '#ffffff')
        s.line(ex - side_ * .9, head[1] - 1.1, ex + side_ * 1.2, head[1] - 1.3, C['eye'], .45)
        s.path(f'M{f(ex-1.2)},{f(head[1]-2.4)} Q{f(ex)},{f(head[1]-3.1)} {f(ex+1.2)},{f(head[1]-2.4)}', None, stroke=C['hair0'], sw=.5)
        s.ellipse(head[0] + side_ * 2.9, head[1] + 1.8, 1.2, .8, C['blush'], .45)
    s.path(f'M{f(head[0]-.2)},{f(head[1]+.4)} Q{f(head[0]+.5)},{f(head[1]+1.6)} {f(head[0]-.3)},{f(head[1]+1.9)}', None, stroke=C['skin2'], sw=.45)
    s.path(f'M{f(head[0]-1.3)},{f(head[1]+3.1)} Q{f(head[0])},{f(head[1]+4.0)} {f(head[0]+1.3)},{f(head[1]+3.1)}', C['lips'])
    # hair over the head: a side parting, the fringe swept across, curls framing the face
    top = [(hx0 - 5.6, hy0 + 1), (hx0 - 6.0, hy0 - 3.6), (hx0 - 2.4, hy0 - 7.2), (hx0 + 2.6, hy0 - 7.4), (hx0 + 6.0, hy0 - 4),
           (hx0 + 5.8, hy0 + 1.4), (hx0 + 4.4, hy0 - 2.2), (hx0 + 1.4, hy0 - 3.4), (hx0 - 2.2, hy0 - 2.4), (hx0 - 4.4, hy0 - .4)]
    s.smooth(top, C['hair'])
    for side_ in (-1, 1):
        curl = [(hx0 + side_ * 5.0, hy0 - 1), (hx0 + side_ * 6.6, hy0 + 3), (hx0 + side_ * 6.8, hy0 + 8 + hb),
                (hx0 + side_ * 5.2, hy0 + 11.2 + hb), (hx0 + side_ * 4.2, hy0 + 7 + hb * .5), (hx0 + side_ * 4.6, hy0 + 2)]
        s.smooth(curl, C['hair2'])
        s.path(f'M{f(hx0+side_*5.4)},{f(hy0+1)} Q{f(hx0+side_*6.4)},{f(hy0+6)} {f(hx0+side_*5.0)},{f(hy0+10+hb)}', None, stroke=C['hair3'], sw=.5)
    s.path(f'M{f(hx0-3.8)},{f(hy0-5.4)} Q{f(hx0+1.4)},{f(hy0-7.4)} {f(hx0+4.6)},{f(hy0-3.4)}', None, stroke=C['hair3'], sw=.7)
    return s


def frames():
    """name -> Svg, for every frame the game uses."""
    out = {}
    for i in range(6):
        out[f'evelyn-side-{i+1}'] = side(i)
        out[f'evelyn-front-{i+1}'] = front(i)
        out[f'evelyn-back-{i+1}'] = front(i, back=True)
    out['evelyn-side-0'] = side(0, False)
    out['evelyn-front-0'] = front(0, False)
    out['evelyn-back-0'] = front(0, False, back=True)
    return out


if __name__ == '__main__':
    import os, sys
    out = sys.argv[1] if len(sys.argv) > 1 else 'disk/foxcroft/pictures'
    os.makedirs(out, exist_ok=True)
    for name, s in frames().items():
        s.save(os.path.join(out, name + '.svg'))
    print(len(frames()), 'frames')
