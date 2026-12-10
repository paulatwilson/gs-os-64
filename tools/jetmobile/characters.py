#!/usr/bin/env python3
"""Colin, the milkman: character sheet, drawn in the style of Paul's Nibble.

Thick ink outlines with round ends, flat warm colours with one highlight,
a big head, simple shapes. Limbs are 'tubes': an ink stroke with a slightly
thinner colour stroke on top, so they're always outlined and always join.
"""
import math

INK = "#29283b"
SKIN, SKIN_SH, SKIN_HI = "#f1c394", "#e2a97a", "#ffe2bd"
COAT, COAT_SH = "#f7f2e7", "#ddd3c0"
RED, RED_SH = "#d0453c", "#a8322c"
NAVY, NAVY_SH = "#34406a", "#262f50"
GOLD, GOLD_SH = "#f4c34e", "#c8932a"
SHADE, LENS_HI = "#1e1c2c", "#8ec2e2"
HAIR = "#5b3a26"
SHOE, SOLE = "#fbfaf4", "#d0453c"
MOUTH, TEETH = "#5a1f2c", "#ffffff"
W = 4.5                                   # the ink line

out = []
def add(s): out.append(s)

def P(d, fill, w=W, extra=""):
    add(f'<path d="{d}" fill="{fill}" stroke="{INK}" stroke-width="{w}" stroke-linejoin="round" stroke-linecap="round" {extra}/>')

def line(d, w=W, col=INK, extra=""):
    add(f'<path d="{d}" fill="none" stroke="{col}" stroke-width="{w}" stroke-linejoin="round" stroke-linecap="round" {extra}/>')

def tube(pts, width, fill, ink=W):
    d = "M" + " L".join(f"{x:.1f} {y:.1f}" for x, y in pts)
    if len(pts) == 3:
        (x0, y0), (x1, y1), (x2, y2) = pts
        d = f"M{x0:.1f} {y0:.1f} Q{x1:.1f} {y1:.1f} {x2:.1f} {y2:.1f}"
    line(d, width + 2 * ink)
    line(d, width, fill)

def ell(cx, cy, rx, ry, fill, w=W, extra=""):
    add(f'<ellipse cx="{cx}" cy="{cy}" rx="{rx}" ry="{ry}" fill="{fill}" stroke="{INK}" stroke-width="{w}" {extra}/>')

def group(x, y, s=1.0, flip=False, rot=0):
    sx = -s if flip else s
    add(f'<g transform="translate({x} {y}) rotate({rot}) scale({sx} {s})">')

def end(): add('</g>')

# ---------------------------------------------------------------- hands
def hand(x, y, ang=0, fist=False, s=1.0):
    """A cartoon mitten with a thumb. ang points the fingers (degrees, 0 = down)."""
    group(x, y, s, rot=ang)
    if fist:
        P("M-10 -6 Q-12 10 0 12 Q12 12 11 -2 Q10 -10 0 -10 Q-8 -10 -10 -6 Z", SKIN)
        line("M-4 -2 v6 M2 -2 v6", 2.5)
        P("M-10 -4 Q-16 0 -12 6 Q-8 6 -7 2", SKIN, 3.5)
    else:
        P("M-9 -8 Q-12 12 -2 16 Q10 18 11 4 Q12 -8 2 -10 Q-6 -10 -9 -8 Z", SKIN)
        P("M-9 -4 Q-17 2 -13 9 Q-9 10 -7 5", SKIN, 3.5)
    end()

# ---------------------------------------------------------------- the head
def head(view="front", mood="smug"):
    """Drawn round (0, 0), the middle of the face. 'front', 'three', 'side', 'back'."""
    if view == "back":
        ell(-50, 4, 10, 14, SKIN); ell(50, 4, 10, 14, SKIN)
        P("M-50 -10 C-50 -50 -28 -62 0 -62 C28 -62 50 -50 50 -10 V8 C50 38 28 58 0 58 C-28 58 -50 38 -50 8 Z", SKIN)
        P("M-48 -6 Q0 8 48 -6 L46 8 Q0 20 -46 8 Z", HAIR, 4)
        line("M-20 40 q20 8 40 0", 3.5, SKIN_SH)
        # the cap's peak, pointing at us, and its badge
        P("M-54 -14 C-56 -62 -26 -74 0 -74 C26 -74 56 -62 54 -14 C30 -22 -30 -22 -54 -14 Z", NAVY)
        P("M-46 -16 Q0 -30 46 -16 Q40 6 0 10 Q-40 6 -46 -16 Z", NAVY_SH)
        P("M-12 -48 h24 v14 h-24 Z", GOLD, 3.5)
        add(f'<text x="0" y="-37" font-family="Archivo Black" font-size="12" fill="{RED}" text-anchor="middle">J</text>')
        ell(0, -74, 5, 4, NAVY, 3.5)
        return
    if view == "side":
        # skull, nose to the right
        P("M-8 2 Q-14 -8 -6 -14 Q2 -12 2 2 Q0 14 -8 2 Z", SKIN)
        P("M-46 -6 C-48 -46 -22 -62 4 -60 C30 -58 46 -42 47 -20 L57 -4 Q58 2 49 4 Q52 12 47 15 Q50 22 45 30 C38 50 22 57 4 57 C-24 57 -45 32 -46 -6 Z", SKIN)
        P("M-22 -10 L-14 -10 L-12 14 L-20 18 Z", HAIR, 3.5)
        P("M-4 -8 Q-16 -10 -16 4 Q-16 18 -4 16 Q2 4 -4 -8 Z", SKIN, 4)
        line("M-6 -2 q-6 4 -2 10", 3)
        P("M-36 34 Q-6 52 30 46 Q14 58 -6 56 Q-28 50 -36 34 Z", SKIN_SH, 0, 'opacity="0.5"')
        # shades: the near lens at the front, the arm back to the ear
        line("M16 -10 L-4 -6", 4)
        P("M12 -24 Q10 0 24 0 L46 -2 Q54 -6 52 -24 Z", SHADE)
        line("M24 -18 l10 -1", 2.5, LENS_HI)
        if mood == "shout":
            line("M14 -32 L44 -28", 5)
            P("M26 24 Q38 20 48 22 Q48 42 34 44 Q24 40 26 24 Z", MOUTH)
            P("M28 24 Q38 21 47 23 L46 28 Q36 26 28 29 Z", TEETH, 2.5)
        else:
            line("M14 -32 Q30 -40 44 -32", 5)
            line("M28 28 Q38 32 46 24", 4)
            add(f'<rect x="38" y="26" width="5" height="4" fill="{GOLD}" stroke="{INK}" stroke-width="1.5"/>')
        # cap, backwards: the peak sticks out behind
        P("M-52 -12 C-54 -58 -22 -74 4 -72 C32 -70 50 -50 46 -16 Q0 -26 -52 -12 Z", NAVY)
        P("M-50 -16 L-90 -8 Q-90 2 -80 2 L-48 -4 Z", NAVY_SH)
        line("M-30 -58 q14 -8 30 -6", 4, "#5a6896")
        ell(2, -72, 5, 3.5, NAVY, 3.5)
        return

    three = view == "three"
    k = 14 if three else 0                           # features slide towards the near side (right)
    # ears
    if not three:
        ell(50, 4, 10, 14, SKIN)
    ell(-50 + (6 if three else 0), 4, 10, 14, SKIN)
    line(f"M{-52 + (6 if three else 0)} -2 q-4 6 0 12", 3)
    # face
    if three:
        P("M-44 -10 C-46 -50 -24 -62 4 -62 C32 -62 52 -48 52 -10 V8 C52 38 30 58 6 58 C-22 58 -44 38 -44 8 Z", SKIN)
    else:
        P("M-50 -10 C-50 -50 -28 -62 0 -62 C28 -62 50 -50 50 -10 V8 C50 38 28 58 0 58 C-28 58 -50 38 -50 8 Z", SKIN)
    # chin shadow and sideburns
    P(f"M{-38 + k} 36 Q{k} 52 {38 + k} 36 Q{24 + k} 58 {k} 58 Q{-24 + k} 58 {-38 + k} 36 Z", SKIN_SH, 0, 'opacity="0.55"')
    P(f"M{-46 + (8 if three else 0)} -14 L{-38 + (8 if three else 0)} -14 L{-38 + (8 if three else 0)} 16 L{-45 + (8 if three else 0)} 20 Z", HAIR, 3.5)
    if not three:
        P("M46 -14 L38 -14 L38 16 L45 20 Z", HAIR, 3.5)
    # brows
    if mood == "shout":
        line(f"M{-38 + k} -38 L{-12 + k} -28 M{12 + k} -28 L{36 + k} -38", 6)
    elif mood == "knackered":
        line(f"M{-36 + k} -30 Q{-24 + k} -24 {-12 + k} -26 M{12 + k} -26 Q{24 + k} -24 {34 + k} -30", 5)
    elif mood == "shock":
        line(f"M{-36 + k} -42 Q{-24 + k} -50 {-12 + k} -44 M{12 + k} -44 Q{24 + k} -50 {36 + k} -42", 5)
    else:
        line(f"M{-36 + k} -30 Q{-24 + k} -34 {-10 + k} -30 M{10 + k} -34 Q{24 + k} -44 {38 + k} -34", 5)
    # shades
    if mood == "shock":
        # popped up on his forehead, eyes wide
        group(k, -40, 1, rot=-6)
        P("M-40 -10 h32 q4 0 4 4 v8 q0 10 -12 10 h-14 q-12 0 -12 -10 v-8 q0 -4 2 -4 Z", SHADE, 4)
        P("M8 -10 h32 q2 0 2 4 v8 q0 10 -12 10 h-14 q-12 0 -12 -10 v-8 q0 -4 4 -4 Z", SHADE, 4)
        end()
        ell(-22 + k, -12, 9, 11, "#ffffff", 3.5); ell(22 + k, -12, 9, 11, "#ffffff", 3.5)
        add(f'<circle cx="{-20 + k}" cy="-10" r="4" fill="{INK}"/><circle cx="{24 + k}" cy="-10" r="4" fill="{INK}"/>')
    else:
        tilt = 8 if mood == "knackered" else 0
        group(k, -12, 1, rot=tilt)
        if three:
            P("M-36 -10 h28 q4 0 4 4 v8 q0 10 -11 10 h-13 q-11 0 -11 -10 v-8 q0 -4 3 -4 Z", SHADE, 4)
            P("M6 -10 h26 q3 0 3 4 v8 q0 10 -10 10 h-11 q-10 0 -10 -10 v-8 q0 -4 2 -4 Z", SHADE, 4)
            line("M-8 -6 h14", 4)
            line("M-36 -6 L-48 -2", 4)
            line("M-28 -6 l10 -2 M14 -6 l8 -2", 2.5, LENS_HI)
        else:
            P("M-44 -10 h34 q4 0 4 4 v8 q0 10 -12 10 h-16 q-12 0 -12 -10 v-8 q0 -4 2 -4 Z", SHADE, 4)
            P("M10 -10 h34 q2 0 2 4 v8 q0 10 -12 10 h-16 q-12 0 -12 -10 v-8 q0 -4 4 -4 Z", SHADE, 4)
            line("M-6 -6 h12", 4)
            line("M-44 -6 L-52 -2 M44 -6 L52 -2", 4)
            line("M-36 -6 l12 -2 M18 -6 l12 -2", 2.5, LENS_HI)
        end()
    # nose
    line(f"M{2 + k} 4 Q{10 + k} 12 {1 + k} 15", 4)
    # mouth
    if mood == "shout":
        P(f"M{-22 + k} 24 Q{k} 18 {24 + k} 24 Q{22 + k} 50 {k} 50 Q{-20 + k} 50 {-22 + k} 24 Z", MOUTH)
        P(f"M{-20 + k} 24 Q{k} 19 {22 + k} 24 L{21 + k} 30 Q{k} 26 {-19 + k} 30 Z", TEETH, 2.5)
        add(f'<rect x="{5 + k}" y="23" width="6" height="6" fill="{GOLD}" stroke="{INK}" stroke-width="1.5"/>')
        P(f"M{-10 + k} 46 Q{k} 38 {10 + k} 46 Q{k} 50 {-10 + k} 46 Z", "#d86a7a", 2.5)
    elif mood == "knackered":
        P(f"M{-14 + k} 30 Q{k} 24 {16 + k} 30 Q{12 + k} 42 {k} 42 Q{-12 + k} 42 {-14 + k} 30 Z", MOUTH)
        P(f"M{-2 + k} 34 Q{8 + k} 34 {8 + k} 46 Q{2 + k} 50 {-2 + k} 44 Z", "#d86a7a", 3)
        for sx, sy in ((-58, -30), (60, -40), (64, -18)):
            P(f"M{sx} {sy} q5 8 0 11 q-5 -3 0 -11 Z", "#9fd8ff", 2.5)
    elif mood == "shock":
        P(f"M{-8 + k} 26 Q{k} 22 {8 + k} 26 Q{10 + k} 42 {k} 42 Q{-10 + k} 42 {-8 + k} 26 Z", MOUTH)
    else:
        P(f"M{-20 + k} 25 Q{2 + k} 38 {26 + k} 20 Q{24 + k} 34 {6 + k} 38 Q{-12 + k} 38 {-20 + k} 25 Z", MOUTH)
        P(f"M{-17 + k} 26 Q{2 + k} 35 {23 + k} 22 L{22 + k} 27 Q{2 + k} 37 {-15 + k} 30 Z", TEETH, 2.5)
        add(f'<rect x="{8 + k}" y="27" width="6" height="6" fill="{GOLD}" stroke="{INK}" stroke-width="1.5"/>')
        line(f"M{29 + k} 15 q5 5 1 10", 3.5)
    # cap on backwards: from the front, the strap's gap shows
    if three:
        P("M-48 -14 C-50 -62 -22 -74 6 -74 C34 -74 58 -60 54 -14 C30 -22 -26 -22 -48 -14 Z", NAVY)
        P("M-46 -18 L-74 -12 Q-76 -4 -66 -4 L-44 -10 Z", NAVY_SH)
        P("M12 -18 Q22 -34 32 -18 Z", HAIR, 3.5)
        line("M12 -24 h20", 3, "#8a94b8")
        line("M-24 -60 q16 -10 34 -8", 4, "#5a6896")
        ell(6, -74, 5, 4, NAVY, 3.5)
    else:
        P("M-54 -14 C-56 -62 -26 -74 0 -74 C26 -74 56 -62 54 -14 C30 -22 -30 -22 -54 -14 Z", NAVY)
        P("M-12 -18 Q0 -36 12 -18 Z", HAIR, 3.5)
        line("M-12 -24 h24", 3, "#8a94b8")
        line("M-34 -58 q18 -10 40 -8", 4, "#5a6896")
        ell(0, -74, 5, 4, NAVY, 3.5)

# ---------------------------------------------------------------- the body
def chain(x, y, w=16, drop=36):
    line(f"M{x - w} {y} Q{x} {y + drop * 1.2} {x + w} {y}", 7)
    line(f"M{x - w} {y} Q{x} {y + drop * 1.2} {x + w} {y}", 4, GOLD, 'stroke-dasharray="4 2"')
    bx, by = x, y + drop * .62
    P(f"M{bx - 6} {by + 14} V{by + 4} Q{bx - 6} {by} {bx - 3} {by - 2} V{by - 6} H{bx + 3} V{by - 2} Q{bx + 6} {by} {bx + 6} {by + 4} V{by + 14} Z", GOLD, 3)
    line(f"M{bx - 2} {by + 4} v8", 2, "#fff3c0")

def shoe(x, y, flip=False, s=1.0):
    group(x, y, s, flip)
    P("M-14 0 Q-18 -16 -4 -20 L10 -20 Q30 -16 34 -6 Q36 0 30 0 Z", SHOE)
    line("M-14 -4 H33", 4, SOLE)
    line("M2 -18 q4 6 14 6", 3, RED)
    end()

def body(view="front", arms="hang"):
    """Feet at (0, 0). Returns where the head goes."""
    if view in ("front", "back"):
        # legs and shoes
        tube([(-18, -92), (-20, -50), (-22, -20)], 28, NAVY)
        tube([(18, -92), (20, -50), (22, -20)], 28, NAVY)
        shoe(-24, 0, flip=True); shoe(24, 0)
        # neck
        P("M-12 -206 h24 v20 h-24 Z", SKIN_SH, 4)
        # arms behind the coat edge, hanging
        for sgn in (-1, 1):
            tube([(sgn * 44, -180), (sgn * 62, -140), (sgn * 60, -106)], 26, COAT)
            tube([(sgn * 61, -114), (sgn * 60, -104)], 27, RED)
            hand(sgn * 60, -94, ang=sgn * -4)
        # the coat
        P("M-46 -188 Q-62 -150 -60 -84 Q-30 -74 0 -76 Q30 -74 60 -84 Q62 -150 46 -188 Q24 -198 0 -198 Q-24 -198 -46 -188 Z", COAT)
        P("M30 -194 Q50 -150 54 -86 Q58 -84 60 -84 Q62 -150 46 -188 Z", COAT_SH, 0)
        if view == "front":
            P("M-18 -196 L0 -168 L18 -196 Z", NAVY)
            P("M-18 -196 L0 -168 L-28 -182 Z", COAT, 4)
            P("M18 -196 L0 -168 L28 -182 Z", COAT, 4)
            line("M-18 -196 L-27 -183 M18 -196 L27 -183", 3, RED)
            line("M0 -168 V-80", 3.5)
            for y in (-150, -126, -102):
                ell(-7, y, 3.8, 3.8, COAT_SH, 2.5)
            P("M18 -150 h22 v14 h-22 Z", RED, 3)
            add(f'<text x="29" y="-139.5" font-family="Archivo Black" font-size="9" fill="{COAT}" text-anchor="middle">J-1</text>')
            line("M-46 -110 h18 M28 -110 h18", 3)
            chain(0, -196, 15, 34)
            return (0, -252)
        else:
            line("M0 -194 V-82", 3.5, COAT_SH)
            P("M-20 -196 Q0 -186 20 -196 L22 -188 Q0 -176 -22 -188 Z", COAT, 4)
            P("M-44 -130 h88 v30 h-88 Z", RED, 3.5)
            add(f'<text x="0" y="-110" font-family="Archivo Black" font-size="11.5" fill="{COAT}" text-anchor="middle">JETMOBILE</text>')
            return (0, -252)
    if view == "three":
        tube([(-14, -92), (-18, -50), (-20, -20)], 28, NAVY_SH)
        shoe(-18, 0, s=.95)
        tube([(16, -92), (20, -50), (24, -20)], 28, NAVY)
        shoe(26, 0)
        P("M-6 -206 h22 v20 h-22 Z", SKIN_SH, 4)
        # far arm
        tube([(-34, -180), (-48, -140), (-46, -106)], 24, COAT_SH)
        tube([(-47, -114), (-46, -104)], 25, RED_SH)
        hand(-46, -94, s=.95)
        P("M-36 -188 Q-50 -150 -48 -84 Q-16 -74 14 -76 Q44 -74 58 -86 Q60 -150 46 -188 Q24 -198 4 -198 Q-20 -198 -36 -188 Z", COAT)
        P("M34 -194 Q52 -150 54 -88 Q58 -86 58 -86 Q60 -150 46 -188 Z", COAT_SH, 0)
        P("M-6 -196 L10 -168 L26 -196 Z", NAVY)
        P("M-6 -196 L10 -168 L-14 -182 Z", COAT, 4)
        P("M26 -196 L10 -168 L34 -182 Z", COAT, 4)
        line("M-6 -196 L-14 -183 M26 -196 L34 -183", 3, RED)
        line("M10 -168 V-80", 3.5)
        for y in (-150, -126, -102):
            ell(3, y, 3.6, 3.8, COAT_SH, 2.5)
        P("M24 -150 h20 v14 h-20 Z", RED, 3)
        add(f'<text x="34" y="-139.5" font-family="Archivo Black" font-size="8.5" fill="{COAT}" text-anchor="middle">J-1</text>')
        chain(10, -196, 14, 32)
        # near arm
        tube([(48, -180), (64, -140), (62, -106)], 26, COAT)
        tube([(63, -114), (62, -104)], 27, RED)
        hand(62, -94)
        return (6, -252)
    if view == "side":
        tube([(-4, -92), (-8, -50), (-10, -20)], 28, NAVY_SH)
        shoe(-12, 0, s=.95)
        tube([(4, -92), (8, -50), (10, -20)], 28, NAVY)
        shoe(10, 0)
        P("M-12 -206 h20 v20 h-20 Z", SKIN_SH, 4)
        P("M-30 -188 Q-40 -140 -38 -84 Q0 -76 34 -84 Q36 -140 30 -178 Q20 -196 -4 -198 Q-22 -197 -30 -188 Z", COAT)
        P("M-30 -188 Q-40 -140 -38 -84 Q-30 -82 -24 -81 Q-28 -140 -18 -194 Q-26 -193 -30 -188 Z", COAT_SH, 0)
        line("M30 -178 Q36 -140 34 -84", 3.5)
        for y in (-150, -126, -102):
            ell(30, y, 3, 3.8, COAT_SH, 2.5)
        P("M14 -198 L26 -176 L30 -186 Z", COAT, 4)
        line("M14 -198 L28 -184", 3, RED)
        chain(20, -194, 9, 28)
        tube([(0, -180), (6, -140), (14, -108)], 26, COAT)
        tube([(12, -116), (15, -106)], 27, RED)
        hand(16, -96, ang=-14)
        return (2, -252)

def figure(x, y, view, mood="smug", s=1.0):
    group(x, y, s)
    hx, hy = body(view)
    group(hx, hy)
    head(view, mood)
    end()
    end()

# ---------------------------------------------------------------- poses
def pose_basket(x, y, s=1.0):
    """Walking up the garden path, the basket heavy in one hand."""
    group(x, y, s)
    # back leg, striding back
    tube([(-6, -92), (-22, -54), (-34, -22)], 28, NAVY_SH)
    group(-36, 0, .95, rot=8); P("M-14 0 Q-18 -16 -4 -20 L10 -20 Q30 -16 34 -6 Q36 0 30 0 Z", SHOE); line("M-14 -4 H33", 4, SOLE); end()
    tube([(6, -92), (20, -56), (24, -22)], 28, NAVY)
    shoe(26, 0)
    P("M-10 -206 h20 v20 h-20 Z", SKIN_SH, 4)
    # far arm swinging forward
    tube([(-4, -182), (12, -150), (30, -132)], 24, COAT_SH)
    hand(36, -126, ang=-70, s=.95)
    # coat, leaning against the weight
    group(0, -84, rot=-5)
    P("M-30 -104 Q-40 -56 -38 0 Q0 8 34 0 Q36 -56 30 -94 Q20 -112 -4 -114 Q-22 -113 -30 -104 Z", COAT)
    P("M-30 -104 Q-40 -56 -38 0 Q-30 2 -24 3 Q-28 -56 -18 -110 Q-26 -109 -30 -104 Z", COAT_SH, 0)
    line("M30 -94 Q36 -56 34 0", 3.5)
    for yy in (-66, -42, -18):
        ell(30, yy, 3, 3.8, COAT_SH, 2.5)
    chain(20, -110, 9, 28)
    end()
    # the basket, hanging from the near hand
    group(-22, -70)
    P("M-30 -14 L30 -14 L24 24 L-24 24 Z", "#b07a3e")
    for xx in (-18, -6, 6, 18):
        line(f"M{xx} -12 L{xx * .8} 22", 2.5, "#7a5228")
    line("M-27 0 H27 M-25 12 H25", 2.5, "#7a5228")
    for i, bx in enumerate((-16, 0, 16)):
        P(f"M{bx - 7} -12 V-30 Q{bx - 7} -36 {bx - 3} -39 V-46 H{bx + 3} V-39 Q{bx + 7} -36 {bx + 7} -30 V-12 Z", "#ffffff", 3.5)
        P(f"M{bx - 4} -51 h8 v6 h-8 Z", GOLD if i == 2 else "#c8ccd4", 3)
    line("M-26 -14 Q-4 -70 26 -14", 5)
    end()
    # near arm, pulled straight down by it
    tube([(-8, -180), (-14, -140), (-20, -112)], 26, COAT)
    tube([(-19, -118), (-21, -108)], 27, RED)
    hand(-22, -104, fist=True)
    group(6, -258, rot=-4)
    head("side", "knackered")
    end()
    for sx, sy in ((-60, -300), (-74, -270)):
        P(f"M{sx} {sy} q6 9 0 13 q-6 -4 0 -13 Z", "#9fd8ff", 2.5)
    end()

def pose_swing(x, y, s=1.0):
    """The crate swing."""
    group(x, y, s)
    # motion lines
    for r, op in ((150, .25), (130, .4), (112, .55)):
        line(f"M{-10} {-80} A{r} {r} 0 0 1 {r + 30} {-230}", 6, "#9fd8ff", f'opacity="{op}"')
    tube([(-10, -92), (-34, -56), (-52, -22)], 28, NAVY_SH)
    group(-56, 0, .95, rot=10); P("M-14 0 Q-18 -16 -4 -20 L10 -20 Q30 -16 34 -6 Q36 0 30 0 Z", SHOE); line("M-14 -4 H33", 4, SOLE); end()
    tube([(10, -92), (32, -60), (40, -22)], 28, NAVY)
    shoe(44, 0)
    P("M-6 -206 h20 v20 h-20 Z", SKIN_SH, 4)
    tube([(-4, -180), (-24, -150), (-30, -120)], 24, COAT_SH)
    hand(-30, -110, fist=True, s=.95)
    group(0, -84, rot=8)
    P("M-30 -104 Q-40 -56 -38 0 Q0 8 34 0 Q36 -56 30 -94 Q20 -112 -4 -114 Q-22 -113 -30 -104 Z", COAT)
    P("M-30 -104 Q-40 -56 -38 0 Q-30 2 -24 3 Q-28 -56 -18 -110 Q-26 -109 -30 -104 Z", COAT_SH, 0)
    line("M30 -94 Q36 -56 34 0", 3.5)
    for yy in (-66, -42, -18):
        ell(30, yy, 3, 3.8, COAT_SH, 2.5)
    chain(20, -110, 9, 28)
    end()
    # the crate, swung up and forward
    group(150, -232, rot=-24)
    P("M-36 -26 h72 v50 h-72 Z", "#3f6b80")
    P("M-36 -26 h72 v10 h-72 Z", "#5687a0", 3.5)
    line("M-12 -16 v40 M12 -16 v40", 3.5)
    P("M-14 -4 h28 v8 h-28 Z", "#22343e", 3)
    for i, bx in enumerate((-24, -8, 8, 24)):
        P(f"M{bx - 6} -26 V-40 Q{bx - 6} -46 {bx - 3} -48 V-54 H{bx + 3} V-48 Q{bx + 6} -46 {bx + 6} -40 V-26 Z", "#ffffff", 3)
        P(f"M{bx - 4} -59 h8 v6 h-8 Z", GOLD if i == 2 else "#c8ccd4", 2.5)
    end()
    tube([(12, -184), (60, -196), (102, -212)], 26, COAT)
    tube([(96, -209), (104, -213)], 27, RED)
    hand(110, -216, ang=-110, fist=True)
    group(14, -252, rot=8)
    head("side", "shout")
    end()
    end()

def pose_carry(x, y, s=1.0):
    """Carrying a full crate in both arms, leaning back under it."""
    group(x, y, s)
    tube([(-6, -92), (-20, -56), (-30, -22)], 28, NAVY_SH)
    group(-32, 0, .95, rot=6); P("M-14 0 Q-18 -16 -4 -20 L10 -20 Q30 -16 34 -6 Q36 0 30 0 Z", SHOE); line("M-14 -4 H33", 4, SOLE); end()
    tube([(6, -92), (18, -56), (22, -22)], 28, NAVY)
    shoe(24, 0)
    P("M-10 -206 h20 v20 h-20 Z", SKIN_SH, 4)
    tube([(-4, -182), (14, -160), (40, -152)], 24, COAT_SH)                                # far arm, round the crate
    group(0, -84, rot=-6)
    P("M-30 -104 Q-40 -56 -38 0 Q0 8 34 0 Q36 -56 30 -94 Q20 -112 -4 -114 Q-22 -113 -30 -104 Z", COAT)
    P("M-30 -104 Q-40 -56 -38 0 Q-30 2 -24 3 Q-28 -56 -18 -110 Q-26 -109 -30 -104 Z", COAT_SH, 0)
    line("M30 -94 Q36 -56 34 0", 3.5)
    chain(20, -110, 9, 28)
    end()
    # the crate, held against his chest
    group(62, -150)
    for i, bx in enumerate((-24, -8, 8, 24)):
        P(f"M{bx - 6} -26 V-40 Q{bx - 6} -46 {bx - 3} -48 V-54 H{bx + 3} V-48 Q{bx + 6} -46 {bx + 6} -40 V-26 Z", "#ffffff", 3)
        P(f"M{bx - 4} -59 h8 v6 h-8 Z", GOLD if i == 1 else "#c8ccd4", 2.5)
    P("M-36 -26 h72 v50 h-72 Z", "#3f6b80")
    P("M-36 -26 h72 v10 h-72 Z", "#5687a0", 3.5)
    line("M-12 -16 v40 M12 -16 v40", 3.5)
    P("M-14 -4 h28 v8 h-28 Z", "#22343e", 3)
    end()
    tube([(-6, -180), (8, -150), (30, -140)], 26, COAT)                                    # near arm, under it
    tube([(24, -142), (32, -139)], 27, RED)
    hand(38, -136, ang=-80)
    group(4, -256, rot=-8)
    head("side", "knackered")
    end()
    end()


# ---------------------------------------------------------------- the sheet
def sheet():
    add('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1600 1000" width="1600" height="1000">')
    add('<rect width="1600" height="1000" fill="#f3ead6"/>')
    for x in range(0, 1600, 40):
        add(f'<line x1="{x}" y1="0" x2="{x}" y2="1000" stroke="#e4d8bd" stroke-width="1"/>')
    for y in range(0, 1000, 40):
        add(f'<line x1="0" y1="{y}" x2="1600" y2="{y}" stroke="#e4d8bd" stroke-width="1"/>')
    add('<rect x="0" y="0" width="1600" height="74" fill="#29283b"/>')
    add('<text x="40" y="50" font-family="Archivo Black" font-size="34" fill="#f4c34e">COLIN</text>')
    add('<text x="178" y="50" font-family="Archivo Black" font-size="20" fill="#f7f2e7">THE MILKMAN  ·  JETMOBILE CHARACTER SHEET  ·  DRAFT 1</text>')
    add('<text x="1560" y="48" font-family="Courier New, monospace" font-weight="bold" font-size="16" fill="#8ec2e2" text-anchor="end">IN THE STYLE OF NIBBLE</text>')
    # turnaround, with head-height lines
    add('<text x="40" y="112" font-family="Archivo Black" font-size="18" fill="#29283b">TURNAROUND</text>')
    base = 520
    for i in range(0, 4):
        y = base - i * 112
        add(f'<line x1="40" y1="{y}" x2="980" y2="{y}" stroke="#c9b48c" stroke-width="1.5" stroke-dasharray="6 6"/>')
        add(f'<text x="44" y="{y - 6}" font-family="Courier New, monospace" font-size="13" fill="#a8946c">{i}</text>')
    for x, view, label in ((180, "front", "FRONT"), (420, "three", "THREE-QUARTER"), (650, "side", "SIDE"), (870, "back", "BACK")):
        add(f'<ellipse cx="{x}" cy="{base}" rx="70" ry="10" fill="#29283b" opacity="0.12"/>')
        figure(x, base, view, s=1.0)
        add(f'<text x="{x}" y="{base + 40}" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">{label}</text>')
    # expressions
    add('<text x="1030" y="112" font-family="Archivo Black" font-size="18" fill="#29283b">EXPRESSIONS</text>')
    for i, (mood, label) in enumerate((("smug", "SMUG (DEFAULT)"), ("shout", "“BEEARCH!”"), ("knackered", "KNACKERED"), ("shock", "SLIPPED!"))):
        cx = 1130 + (i % 2) * 250
        cy = 220 + (i // 2) * 210
        add(f'<circle cx="{cx}" cy="{cy}" r="92" fill="#e9dcbf"/>')
        group(cx, cy, 1.05)
        head("three", mood)
        end()
        add(f'<text x="{cx}" y="{cy + 112}" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">{label}</text>')
    # poses
    add('<text x="40" y="608" font-family="Archivo Black" font-size="18" fill="#29283b">POSES</text>')
    add('<ellipse cx="230" cy="950" rx="90" ry="10" fill="#29283b" opacity="0.12"/>')
    pose_basket(230, 950, .95)
    add('<text x="230" y="985" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">THE DOORSTEP RUN</text>')
    add('<ellipse cx="560" cy="950" rx="110" ry="10" fill="#29283b" opacity="0.12"/>')
    pose_swing(540, 950, .95)
    add('<text x="560" y="985" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">CRATE SWING!</text>')
    # palette
    add('<text x="1030" y="608" font-family="Archivo Black" font-size="18" fill="#29283b">COLOURS</text>')
    sw = [(INK, "INK"), (SKIN, "SKIN"), (COAT, "COAT"), (RED, "TRIM"), (NAVY, "NAVY"), (GOLD, "GOLD"), (SHADE, "SHADES"), (HAIR, "HAIR")]
    for i, (c, n) in enumerate(sw):
        x = 1030 + (i % 4) * 135
        y = 630 + (i // 4) * 80
        add(f'<rect x="{x}" y="{y}" width="46" height="46" rx="8" fill="{c}" stroke="{INK}" stroke-width="3"/>')
        add(f'<text x="{x + 54}" y="{y + 20}" font-family="Courier New, monospace" font-weight="bold" font-size="12" fill="#29283b">{n}</text>')
        add(f'<text x="{x + 54}" y="{y + 36}" font-family="Courier New, monospace" font-size="12" fill="#6a5a44">{c}</text>')
    notes = ["About 3 heads tall. Big head, short legs.",
             "Cap on backwards: the strap's gap shows at the front.",
             "Shades always on, unless he's slipped.",
             "Gold chain with a little gold milk bottle.",
             "One gold tooth. JETMOBILE on his back.",
             "Ink lines 4.5 wide, round ends. Flat colours."]
    for i, n in enumerate(notes):
        add(f'<text x="1030" y="{820 + i * 24}" font-family="Courier New, monospace" font-weight="bold" font-size="15" fill="#29283b">· {n}</text>')
    add('</svg>')

if __name__ == "__main__":
    sheet()
    open("colin-sheet.svg", "w").write("\n".join(out))
