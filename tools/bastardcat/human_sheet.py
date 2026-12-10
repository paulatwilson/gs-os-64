#!/usr/bin/env python3
"""Derek, the human: Bastard Cat's character sheet, in the same cartoon
style as Jetmobile's Colin (tools/jetmobile/characters.py, after Paul's Nibble).

    python3 tools/bastardcat/human_sheet.py OUT.svg

Thick ink outlines with round ends, flat warm colours with one shade, a
big head and short legs. Limbs are 'tubes': an ink stroke with a thinner
colour stroke on top, so they're always outlined and always join.

Derek works from home. He has not been fully awake since 2019. Dressing
gown over striped pyjamas, slippers with cat faces on (a present, from
himself), a mug that says WORLD'S BEST CAT DAD, bed hair, stubble, and
bags under his eyes. He loves the cat. He has no idea."""
import sys

INK = "#29283b"
SKIN, SKIN_SH, SKIN_HI = "#f1c394", "#e2a97a", "#ffe2bd"
GOWN, GOWN_SH, GOWN_HI = "#e98559", "#c4643f", "#f6a47c"
PJ, PJ_STRIPE, PJ_SH = "#6a9ad8", "#cfe0f6", "#4f7cba"
SLIP, SLIP_SH = "#f4e1a0", "#d8be6e"
HAIR, HAIR_HI = "#5b3a26", "#7d5638"
MUG, HEART = "#fbfaf4", "#d0453c"
MOUTH, TEETH, TONGUE = "#5a1f2c", "#ffffff", "#d86a7a"
BLUSH = "#f29a8a"
W = 4.5                                   # the ink line

out = []
def add(s): out.append(s)

def P(d, fill, w=W, extra=""):
    add(f'<path d="{d}" fill="{fill}" stroke="{INK}" stroke-width="{w}" stroke-linejoin="round" stroke-linecap="round" {extra}/>')

def line(d, w=W, col=INK, extra=""):
    add(f'<path d="{d}" fill="none" stroke="{col}" stroke-width="{w}" stroke-linejoin="round" stroke-linecap="round" {extra}/>')

def tube(pts, width, fill, ink=W):
    if len(pts) == 3:
        (x0, y0), (x1, y1), (x2, y2) = pts
        d = f"M{x0:.1f} {y0:.1f} Q{x1:.1f} {y1:.1f} {x2:.1f} {y2:.1f}"
    else:
        d = "M" + " L".join(f"{x:.1f} {y:.1f}" for x, y in pts)
    line(d, width + 2 * ink)
    line(d, width, fill)

def stripy(pts, width):
    """A pyjama leg: blue, with pale stripes across it."""
    tube(pts, width, PJ)
    (x0, y0), _, (x2, y2) = pts
    for t in (0.2, 0.45, 0.7, 0.92):
        x, y = x0 + (x2 - x0) * t, y0 + (y2 - y0) * t
        line(f"M{x - width / 2 + 2:.1f} {y:.1f} h{width - 4}", 4, PJ_STRIPE)

def ell(cx, cy, rx, ry, fill, w=W, extra=""):
    add(f'<ellipse cx="{cx}" cy="{cy}" rx="{rx}" ry="{ry}" fill="{fill}" stroke="{INK}" stroke-width="{w}" {extra}/>')

def group(x, y, s=1.0, flip=False, rot=0):
    sx = -s if flip else s
    add(f'<g transform="translate({x} {y}) rotate({rot}) scale({sx} {s})">')

def end(): add('</g>')

def text(x, y, t, size, fill, anchor="middle", font="Archivo Black, Arial Black, sans-serif", weight="normal"):
    add(f'<text x="{x}" y="{y}" font-family="{font}" font-weight="{weight}" font-size="{size}" fill="{fill}" text-anchor="{anchor}">{t}</text>')

# ---------------------------------------------------------------- small things
def hand(x, y, ang=0, fist=False, s=1.0):
    group(x, y, s, rot=ang)
    if fist:
        P("M-10 -6 Q-12 10 0 12 Q12 12 11 -2 Q10 -10 0 -10 Q-8 -10 -10 -6 Z", SKIN)
        line("M-4 -2 v6 M2 -2 v6", 2.5)
    else:
        P("M-9 -8 Q-12 12 -2 16 Q10 18 11 4 Q12 -8 2 -10 Q-6 -10 -9 -8 Z", SKIN)
        P("M-9 -4 Q-17 2 -13 9 Q-9 10 -7 5", SKIN, 3.5)
    end()

def mug(x, y, s=1.0, rot=0, steam=True):
    """WORLD'S BEST CAT DAD, steaming. Held by its handle on the left."""
    group(x, y, s, rot=rot)
    P("M-14 -16 Q-20 -16 -20 -6 Q-20 4 -12 4", "none", 4.5)
    P("M-12 -22 h30 v30 q0 6 -6 6 h-18 q-6 0 -6 -6 Z", MUG)
    P("M3 -10 q-4 -5 -7 -1 q-3 4 7 9 q10 -5 7 -9 q-3 -4 -7 1 Z", HEART, 2)
    line("M-8 -18 h22", 2, "#d9d2c4")
    if steam:
        for dx in (-2, 8):
            line(f"M{dx} -28 q-5 -6 0 -12 q5 -6 0 -12", 3, "#b9b4cc", 'opacity="0.8"')
    end()

def slipper(x, y, flip=False, s=1.0):
    """A cat-face slipper: ears, whiskers, a little pink nose."""
    group(x, y, s, flip)
    P("M-16 0 Q-20 -18 -4 -22 L12 -22 Q34 -18 36 -6 Q38 0 32 0 Z", SLIP)
    P("M14 -22 l2 -9 l6 7 Z M24 -19 l5 -8 l3 9 Z", SLIP, 3)
    line("M-16 -4 H35", 4, SLIP_SH)
    add(f'<circle cx="20" cy="-14" r="1.8" fill="{INK}"/><circle cx="29" cy="-12" r="1.8" fill="{INK}"/>')
    P("M33 -9 l3 1 l-2 2 Z", HEART, 1.5)
    line("M30 -6 l8 -1 M30 -4 l8 2", 1.5)
    end()

def stubble(k, w=34, top=34):
    P(f"M{-w + k} {top} Q{k} {top + 30} {w + k} {top} Q{w - 6 + k} {top + 26} {k} {top + 28} Q{-w + 6 + k} {top + 26} {-w + k} {top} Z",
      SKIN_SH, 0, 'opacity="0.55"')
    for i in range(14):
        sx = -w + 8 + (i * 37) % (2 * w - 14) + k
        sy = top + 8 + (i * 13) % 16
        add(f'<circle cx="{sx}" cy="{sy}" r="1.3" fill="{HAIR}" opacity="0.7"/>')

# ---------------------------------------------------------------- the head
def eye(x, y, mood, side=1):
    """One eye at (x, y). side: -1 the left eye, 1 the right."""
    if mood == "melt":                                   # happy shut arcs
        line(f"M{x - 10} {y + 2} Q{x} {y - 9} {x + 10} {y + 2}", 4.5)
        return
    if mood == "asleep":
        line(f"M{x - 10} {y} Q{x} {y + 6} {x + 10} {y}", 4.5)
        return
    ry = 12 if mood == "shout" else 11
    ell(x, y, 11, ry, "#ffffff", 4)
    px, py = x + 2, y + 2
    if mood == "suspicious":
        px = x + 5
    add(f'<circle cx="{px}" cy="{py}" r="{5 if mood == "shout" else 4.5}" fill="{INK}"/>')
    add(f'<circle cx="{px - 1.5}" cy="{py - 1.8}" r="1.4" fill="#ffffff"/>')
    # the eyelid: heavy, always. Half shut when dozy; the left one lower when suspicious.
    lid = {"dozy": 2, "suspicious": 4 if side < 0 else -4, "shout": -9}.get(mood, 0)
    if lid > -9:
        P(f"M{x - 12} {y + lid} Q{x - 12} {y - 13} {x} {y - 13} Q{x + 12} {y - 13} {x + 12} {y + lid} Q{x} {y + lid - 3} {x - 12} {y + lid} Z", SKIN, 4)
    # the bags under it
    line(f"M{x - 9} {y + 14} Q{x} {y + 19} {x + 9} {y + 14}", 3, SKIN_SH)

def brows(k, mood):
    if mood == "shout":
        line(f"M{-36 + k} -40 L{-10 + k} -28 M{10 + k} -28 L{36 + k} -40", 6, HAIR)
    elif mood == "suspicious":
        line(f"M{-34 + k} -26 L{-10 + k} -24 M{10 + k} -40 Q{24 + k} -48 {36 + k} -38", 6, HAIR)
    elif mood == "melt":
        line(f"M{-34 + k} -36 Q{-22 + k} -42 {-10 + k} -36 M{10 + k} -36 Q{22 + k} -42 {34 + k} -36", 5, HAIR)
    else:
        line(f"M{-34 + k} -30 Q{-22 + k} -32 {-10 + k} -28 M{10 + k} -28 Q{22 + k} -32 {34 + k} -30", 5, HAIR)

def mouth(k, mood):
    if mood == "shout":
        P(f"M{-24 + k} 28 Q{k} 20 {24 + k} 28 Q{22 + k} 56 {k} 56 Q{-22 + k} 56 {-24 + k} 28 Z", MOUTH)
        P(f"M{-22 + k} 28 Q{k} 22 {22 + k} 28 L{21 + k} 33 Q{k} 28 {-21 + k} 33 Z", TEETH, 2.5)
        P(f"M{-11 + k} 51 Q{k} 42 {11 + k} 51 Q{k} 56 {-11 + k} 51 Z", TONGUE, 2.5)
    elif mood == "suspicious":
        line(f"M{-6 + k} 36 Q{4 + k} 32 {14 + k} 36", 4.5)
        line(f"M{16 + k} 34 q4 2 4 6", 3)
    elif mood == "melt":
        P(f"M{-20 + k} 28 Q{k} 52 {20 + k} 28 Q{k} 36 {-20 + k} 28 Z", MOUTH)
        P(f"M{-8 + k} 38 Q{k} 46 {8 + k} 38 Q{k} 40 {-8 + k} 38 Z", TONGUE, 2)
        ell(-32 + k, 18, 9, 5, BLUSH, 0, 'opacity="0.8"')
        ell(32 + k, 18, 9, 5, BLUSH, 0, 'opacity="0.8"')
    elif mood == "asleep":
        ell(4 + k, 36, 7, 8, MOUTH, 4)
    else:                                                   # dozy: a wobbly nothing
        line(f"M{-14 + k} 36 Q{-6 + k} 32 {2 + k} 36 Q{10 + k} 40 {16 + k} 34", 4.5)

def head(view="front", mood="dozy"):
    """Drawn round (0, 0), the middle of the face. 'front', 'three', 'side', 'back'."""
    if view == "back":
        ell(-50, 6, 10, 14, SKIN); ell(50, 6, 10, 14, SKIN)
        P("M-48 -20 C-48 -56 -24 -66 0 -66 C24 -66 48 -56 48 -20 V10 C50 40 28 60 0 60 C-28 60 -50 40 -48 10 Z", SKIN)
        P("M-50 30 C-56 -40 -36 -70 0 -70 C36 -70 56 -40 50 30 Q30 18 0 22 Q-30 18 -50 30 Z", HAIR)
        P("M-30 -66 L-40 -88 L-18 -74 L-8 -98 L6 -74 L22 -94 L26 -70 L46 -80 Q40 -60 30 -60 Z", HAIR)
        P("M4 -20 q-10 -6 -4 -14 q10 -2 10 8 q0 8 -6 6 Z", "none", 3.5)          # the crown's whorl
        line("M-34 -40 q14 -10 30 -8", 4, HAIR_HI)
        return
    if view == "side":
        # facing right: a skull, a big nose, a sagging chin
        ell(-8, 4, 11, 14, SKIN)
        P("M-46 -14 C-48 -52 -20 -66 6 -64 C32 -62 46 -44 46 -20 Q48 -10 50 -6 Q72 2 66 18 Q62 26 50 22 "
          "Q54 32 48 40 C40 56 20 62 0 60 C-26 58 -46 32 -46 -14 Z", SKIN)
        P("M58 0 Q72 4 66 18 Q60 24 50 20", SKIN, 0)
        add(f'<circle cx="62" cy="6" r="3" fill="{SKIN_HI}"/>')
        line("M-10 -2 q-6 4 -2 10", 3)
        P("M-20 40 Q10 62 44 40 Q38 58 14 60 Q-12 58 -20 40 Z", SKIN_SH, 0, 'opacity="0.55"')
        for i in range(8):
            add(f'<circle cx="{4 + i * 5}" cy="{48 + (i % 3) * 3}" r="1.3" fill="{HAIR}" opacity="0.7"/>')
        # the eye, side on
        if mood == "shout":
            ell(30, -10, 8, 11, "#ffffff", 4)
            add(f'<circle cx="34" cy="-8" r="4" fill="{INK}"/>')
            line("M16 -30 L42 -22", 6, HAIR)
            P("M38 30 Q50 24 56 30 Q56 50 44 50 Q36 46 38 30 Z", MOUTH)
        else:
            ell(30, -10, 8, 10, "#ffffff", 4)
            add(f'<circle cx="34" cy="-8" r="3.6" fill="{INK}"/>')
            P("M21 -10 Q22 -22 30 -22 Q38 -22 39 -10 Q30 -12 21 -10 Z", SKIN, 4)
            line("M24 6 q6 4 12 0", 3, SKIN_SH)
            line("M18 -28 Q30 -34 42 -28", 5, HAIR)
            line("M38 36 Q46 34 52 38", 4.5)
        # bed hair, sticking up and back
        P("M-48 -10 C-56 -50 -30 -70 4 -68 C30 -66 44 -52 42 -38 Q24 -44 8 -38 Q-10 -30 -26 -30 Q-40 -26 -48 -10 Z", HAIR)
        P("M-30 -60 L-60 -76 L-36 -52 Z M-10 -66 L-22 -96 L4 -68 Z M12 -66 L22 -92 L28 -62 Z", HAIR)
        line("M-30 -50 q14 -10 30 -8", 4, HAIR_HI)
        return

    three = view == "three"
    k = 12 if three else 0
    if not three:
        ell(50, 6, 10, 14, SKIN)
    ell(-50 + (6 if three else 0), 6, 10, 14, SKIN)
    line(f"M{-52 + (6 if three else 0)} 0 q-4 6 0 12", 3)
    if three:
        P("M-42 -20 C-42 -56 -20 -66 4 -66 C30 -66 52 -56 52 -20 V10 C54 40 32 60 6 60 C-22 60 -44 40 -42 10 Z", SKIN)
    else:
        P("M-48 -20 C-48 -56 -24 -66 0 -66 C24 -66 48 -56 48 -20 V10 C50 40 28 60 0 60 C-28 60 -50 40 -48 10 Z", SKIN)
    stubble(k)
    brows(k, mood)
    eye(-20 + k, -8, mood, -1)
    eye(20 + k, -8, mood, 1)
    # the nose: big and round, a little pink at the end
    ell(4 + k, 12, 11, 10, SKIN)
    add(f'<circle cx="{1 + k}" cy="{8}" r="3" fill="{SKIN_HI}"/>')
    ell(8 + k, 16, 4, 2.5, BLUSH, 0, 'opacity="0.6"')
    mouth(k, mood)
    # bed hair: tufts every which way, a cowlick at the back
    if three:
        P("M-46 -14 C-54 -52 -26 -72 6 -72 C38 -72 58 -52 54 -14 Q46 -40 28 -42 Q12 -34 -2 -42 Q-26 -42 -46 -14 Z", HAIR)
        P("M-30 -60 L-46 -88 L-16 -70 L-6 -98 L10 -72 L28 -96 L32 -68 L56 -78 Q50 -58 40 -58 Z", HAIR)
        line("M-26 -54 q16 -10 34 -8", 4, HAIR_HI)
    else:
        P("M-52 -14 C-60 -52 -32 -72 0 -72 C32 -72 60 -52 52 -14 Q44 -40 24 -42 Q8 -34 -6 -42 Q-28 -42 -52 -14 Z", HAIR)
        P("M-36 -60 L-52 -86 L-22 -70 L-10 -98 L4 -72 L22 -96 L26 -68 L50 -80 Q44 -58 34 -58 Z", HAIR)
        line("M-30 -54 q16 -10 34 -8", 4, HAIR_HI)
    if mood == "melt":
        for hx, hy, s in ((-70, -60, 0.9), (66, -76, 1.1)):
            group(hx, hy, s)
            P("M0 -4 C-8 -14 -16 -2 0 8 C16 -2 8 -14 0 -4 Z", HEART, 3)
            end()

# ---------------------------------------------------------------- the body
def gown(lean=0):
    """The dressing gown, shoulders at -196, hem at -70: (0, 0) is the feet."""
    P("M-48 -186 Q-64 -140 -64 -72 Q-32 -62 0 -64 Q32 -62 64 -72 Q64 -140 48 -186 Q24 -198 0 -198 Q-24 -198 -48 -186 Z", GOWN)
    P("M30 -192 Q54 -140 56 -74 Q62 -72 64 -72 Q64 -140 48 -186 Z", GOWN_SH, 0)

def body(view="front", arms="hang", holding=True):
    """Feet at (0, 0). Returns where the head goes."""
    if view in ("front", "back"):
        stripy([(-20, -90), (-21, -56), (-22, -24)], 28)
        stripy([(20, -90), (21, -56), (22, -24)], 28)
        slipper(-24, 0, flip=True); slipper(24, 0)
        P("M-12 -210 h24 v20 h-24 Z", SKIN_SH, 4)
        for sgn in (-1, 1):
            if view == "front" and sgn > 0 and holding:
                continue                                       # the mug arm comes later, in front
            tube([(sgn * 46, -180), (sgn * 64, -140), (sgn * 62, -106)], 28, GOWN)
            line(f"M{sgn * 52} -110 l{sgn * 22} 0", 6, GOWN_HI)
            hand(sgn * 62, -94, ang=sgn * -4)
        gown()
        if view == "front":
            # the lapels open on stripy pyjamas
            P("M-20 -196 L0 -132 L20 -196 Z", PJ)
            for y in (-186, -172, -158, -144):
                w = (y + 200) * 0.3
                line(f"M{-w * 0.7:.1f} {y} h{w * 1.4:.1f}", 3, PJ_STRIPE)
            P("M-20 -196 L0 -132 L-14 -96 L-30 -184 Z", GOWN_HI, 4)
            P("M20 -196 L0 -132 L14 -96 L30 -184 Z", GOWN, 4)
            # the belt: a knot and two dangling ends
            P("M-62 -120 Q0 -110 62 -120 L62 -108 Q0 -98 -62 -108 Z", GOWN_SH, 3.5)
            P("M-8 -118 h16 v12 h-16 Z", GOWN_SH, 3.5)
            P("M-4 -106 L-14 -74 L-4 -72 L2 -104 Z", GOWN_SH, 3.5)
            P("M4 -106 L10 -80 L18 -82 L8 -106 Z", GOWN_SH, 3.5)
            P("M-50 -100 h18 v16 h-18 Z", GOWN_SH, 3)                     # a pocket, with a tissue
            P("M-46 -100 q4 -10 10 -2 Z", "#ffffff", 2.5)
            if holding:
                tube([(46, -180), (62, -150), (42, -128)], 28, GOWN)
                line("M50 -132 l-14 6", 6, GOWN_HI)
                hand(34, -124, ang=70)
                mug(30, -136, 1.0)
            return (0, -258)
        line("M0 -194 V-74", 3.5, GOWN_SH)
        P("M-62 -120 Q0 -110 62 -120 L62 -108 Q0 -98 -62 -108 Z", GOWN_SH, 3.5)
        P("M-22 -198 Q0 -186 22 -198 L24 -188 Q0 -174 -24 -188 Z", GOWN, 4)
        return (0, -258)
    if view == "three":
        stripy([(-14, -90), (-18, -56), (-20, -24)], 28)
        slipper(-18, 0, s=.95)
        stripy([(16, -90), (20, -56), (24, -24)], 28)
        slipper(26, 0)
        P("M-6 -210 h22 v20 h-22 Z", SKIN_SH, 4)
        tube([(-36, -180), (-50, -140), (-48, -106)], 26, GOWN_SH)
        hand(-48, -94, s=.95)
        P("M-38 -186 Q-54 -140 -54 -72 Q-20 -62 12 -64 Q44 -62 62 -74 Q62 -140 48 -186 Q24 -198 4 -198 Q-22 -198 -38 -186 Z", GOWN)
        P("M34 -192 Q54 -140 56 -76 Q62 -74 62 -74 Q62 -140 48 -186 Z", GOWN_SH, 0)
        P("M-6 -196 L12 -132 L28 -196 Z", PJ)
        for y in (-186, -172, -158, -144):
            w = (y + 200) * 0.3
            line(f"M{12 - w * 0.7:.1f} {y} h{w * 1.4:.1f}", 3, PJ_STRIPE)
        P("M-6 -196 L12 -132 L0 -96 L-16 -184 Z", GOWN_HI, 4)
        P("M28 -196 L12 -132 L24 -96 L36 -184 Z", GOWN, 4)
        P("M-52 -120 Q6 -110 62 -122 L62 -110 Q6 -98 -52 -108 Z", GOWN_SH, 3.5)
        P("M6 -118 h16 v12 h-16 Z", GOWN_SH, 3.5)
        P("M10 -106 L2 -74 L12 -72 L16 -104 Z", GOWN_SH, 3.5)
        tube([(50, -180), (66, -150), (46, -128)], 28, GOWN)
        hand(38, -124, ang=70)
        mug(36, -136, 1.0)
        return (6, -258)
    if view == "side":
        stripy([(-4, -90), (-8, -56), (-10, -24)], 28)
        slipper(-12, 0, s=.95)
        stripy([(4, -90), (8, -56), (10, -24)], 28)
        slipper(10, 0)
        P("M-12 -210 h20 v20 h-20 Z", SKIN_SH, 4)
        P("M-32 -186 Q-44 -140 -42 -72 Q0 -64 40 -72 Q44 -130 36 -176 Q24 -198 -2 -198 Q-24 -197 -32 -186 Z", GOWN)
        P("M-32 -186 Q-44 -140 -42 -72 Q-34 -70 -28 -69 Q-32 -140 -20 -194 Q-28 -193 -32 -186 Z", GOWN_SH, 0)
        # a little tummy
        P("M30 -150 Q48 -126 38 -96 Q34 -110 30 -150 Z", GOWN, 3.5)
        P("M-42 -118 Q0 -110 44 -116 L44 -104 Q0 -98 -42 -106 Z", GOWN_SH, 3.5)
        P("M36 -112 L46 -82 L52 -86 L42 -112 Z", GOWN_SH, 3)
        tube([(2, -180), (24, -150), (40, -132)], 26, GOWN)
        hand(48, -128, ang=-60)
        mug(54, -138, 1.0)
        return (2, -258)

def figure(x, y, view, mood="dozy", s=1.0):
    group(x, y, s)
    hx, hy = body(view)
    group(hx, hy)
    head(view, mood)
    end()
    end()

# ---------------------------------------------------------------- the cat, for the poses
def cat(x, y, s=1.0, rot=0, mood="smug"):
    """Our cat, very black, very much not sorry: dangling from Derek's hands."""
    CAT, RIM, EYE = "#222238", "#9494c5", "#c3f2cb"
    group(x, y, s, rot=rot)
    tube([(0, 40), (8, 80), (-4, 110)], 10, CAT)                    # the tail, hanging
    P("M-22 -10 Q-30 40 -14 62 Q0 70 14 62 Q30 40 22 -10 Z", CAT)  # the long, limp body
    line("M-14 0 Q-20 30 -12 52", 3, RIM, 'opacity="0.7"')
    for sx in (-12, 12):                                            # back legs, dangling
        tube([(sx, 56), (sx * 1.2, 76), (sx * 1.1, 92)], 10, CAT)
    P("M-34 -50 L-38 -76 L-16 -60 Z M34 -50 L38 -76 L16 -60 Z", CAT)  # ears
    P("M-31 -56 L-33 -68 L-21 -60 Z M31 -56 L33 -68 L21 -60 Z", "#484361", 0)
    ell(0, -34, 36, 30, CAT)
    line("M-24 -52 q12 -10 30 -6", 3, RIM, 'opacity="0.8"')
    if mood == "smug":                                               # half shut, utterly unbothered
        for ex in (-14, 14):
            ell(ex, -36, 8, 7, EYE, 2.5)
            add(f'<ellipse cx="{ex + 1}" cy="-35" rx="2" ry="5" fill="{INK}"/>')
            P(f"M{ex - 9} -36 Q{ex} -48 {ex + 9} -36 Q{ex} -40 {ex - 9} -36 Z", CAT, 2.5)
    else:                                                            # innocent: huge, shining
        for ex in (-14, 14):
            ell(ex, -36, 10, 11, EYE, 2.5)
            add(f'<circle cx="{ex + 1}" cy="-34" r="7" fill="{INK}"/><circle cx="{ex - 3}" cy="-39" r="3" fill="#ffffff"/>')
    P("M-3 -24 h6 l-3 4 Z", "#f98ba9", 1.5)
    line("M-6 -16 q6 4 12 0", 2.5, RIM)
    line("M10 -22 l26 -4 M10 -18 l26 4 M-10 -22 l-26 -4 M-10 -18 l-26 4", 1.5, RIM)
    end()

# ---------------------------------------------------------------- poses
def pose_carry(x, y, s=1.0):
    """BAD CAT: the cat held out at arm's length, off to the bathroom."""
    group(x, y, s)
    stripy([(-10, -90), (-26, -56), (-36, -24)], 28)
    slipper(-40, 0, flip=True, s=.95)
    stripy([(10, -90), (22, -56), (26, -24)], 28)
    slipper(28, 0)
    P("M-12 -210 h24 v20 h-24 Z", SKIN_SH, 4)
    gown()
    P("M-20 -196 L0 -132 L20 -196 Z", PJ)
    P("M-20 -196 L0 -132 L-14 -96 L-30 -184 Z", GOWN_HI, 4)
    P("M20 -196 L0 -132 L14 -96 L30 -184 Z", GOWN, 4)
    P("M-62 -120 Q0 -110 62 -120 L62 -108 Q0 -98 -62 -108 Z", GOWN_SH, 3.5)
    # the left arm reaches across his chest; the right goes straight out:
    # the cat held up by the scruff, as far away as both arms allow
    tube([(-46, -180), (20, -150), (112, -168)], 26, GOWN_SH)
    group(0, -258)
    head("three", "shout")
    end()
    tube([(46, -184), (84, -196), (118, -196)], 28, GOWN)
    cat(124, -122, .72)
    hand(120, -196, ang=-90, fist=True)
    hand(116, -168, ang=-90, fist=True)
    text(40, -360, "BAD CAT!", 30, HEART)
    end()

def pose_call(x, y, s=1.0):
    """On an important call, at the standing desk: a headset, a cat on the keyboard."""
    group(x, y, s)
    # the desk, the laptop on it, the cat sat on the laptop
    P("M70 -150 h170 v14 h-170 Z", "#c99a6a")
    line("M90 -136 v136 M222 -136 v136", 8, "#7a5634")
    P("M120 -154 l70 0 l-4 -6 l-62 0 Z", "#b9b6d2", 3.5)
    P("M190 -154 l16 -60 l-7 0 l-18 60 Z", "#d9d6ea", 3.5)
    cat(150, -196, .52, mood="innocent")
    group(0, 0)
    hx, hy = body("three")
    group(hx, hy)
    head("three", "melt")
    line("M-50 -20 C-56 -84 56 -88 58 -20", 6)                     # the headset
    ell(-46, -2, 8, 12, "#3a3a52", 3.5)
    line("M-46 10 Q-38 42 -6 42", 4)
    ell(-4, 42, 4, 4, "#3a3a52", 3)
    end()
    end()
    text(100, -370, "“SORRY, THE CAT...”", 20, INK)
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
    text(40, 50, "DEREK", 34, "#e98559", "start")
    text(196, 50, "THE HUMAN  ·  BASTARD CAT CHARACTER SHEET  ·  DRAFT 1", 20, "#f7f2e7", "start")
    text(1560, 48, "IN THE STYLE OF NIBBLE", 16, "#8ec2e2", "end", "Courier New, monospace", "bold")
    text(40, 112, "TURNAROUND", 18, INK, "start")
    base = 540
    for i in range(0, 4):
        y = base - i * 112
        add(f'<line x1="40" y1="{y}" x2="980" y2="{y}" stroke="#c9b48c" stroke-width="1.5" stroke-dasharray="6 6"/>')
        text(44, y - 6, str(i), 13, "#a8946c", "start", "Courier New, monospace")
    for x, view, label in ((180, "front", "FRONT"), (420, "three", "THREE-QUARTER"), (660, "side", "SIDE"), (880, "back", "BACK")):
        add(f'<ellipse cx="{x}" cy="{base}" rx="72" ry="10" fill="{INK}" opacity="0.12"/>')
        figure(x, base, view, s=0.95)
        text(x, base + 36, label, 15, INK)
    text(1030, 112, "EXPRESSIONS", 18, INK, "start")
    for i, (mood, label) in enumerate((("dozy", "DOZY (DEFAULT)"), ("suspicious", "“HMM?”"), ("shout", "“BAD CAT!”"), ("melt", "“NOT YOU, SWEETIE”"))):
        cx = 1130 + (i % 2) * 250
        cy = 222 + (i // 2) * 214
        add(f'<circle cx="{cx}" cy="{cy}" r="94" fill="#e9dcbf"/>')
        group(cx, cy + 8, 0.95)
        head("three", mood)
        end()
        text(cx, cy + 116, label, 15, INK)
    text(40, 628, "POSES", 18, INK, "start")
    add(f'<ellipse cx="220" cy="950" rx="100" ry="10" fill="{INK}" opacity="0.12"/>')
    pose_carry(200, 950, .82)
    text(230, 985, "OFF TO THE BATHROOM", 15, INK)
    add(f'<ellipse cx="620" cy="950" rx="160" ry="10" fill="{INK}" opacity="0.12"/>')
    pose_call(520, 950, .82)
    text(620, 985, "THE IMPORTANT CALL", 15, INK)
    text(1030, 628, "COLOURS", 18, INK, "start")
    sw = [(INK, "INK"), (SKIN, "SKIN"), (GOWN, "GOWN"), (GOWN_SH, "GOWN SHADE"), (PJ, "PYJAMAS"), (PJ_STRIPE, "STRIPE"), (SLIP, "SLIPPERS"), (HAIR, "HAIR")]
    for i, (c, n) in enumerate(sw):
        x = 1030 + (i % 4) * 135
        y = 650 + (i // 4) * 80
        add(f'<rect x="{x}" y="{y}" width="46" height="46" rx="8" fill="{c}" stroke="{INK}" stroke-width="3"/>')
        text(x + 54, y + 20, n, 12, INK, "start", "Courier New, monospace", "bold")
        text(x + 54, y + 36, c, 12, "#6a5a44", "start", "Courier New, monospace")
    notes = ["About 3 heads tall. Big head, short legs.",
             "Bed hair, always. Stubble. Bags under the eyes.",
             "Dressing gown over striped pyjamas.",
             "Cat-face slippers. A mug: WORLD'S BEST CAT DAD.",
             "He loves the cat. He has no idea.",
             "Ink lines 4.5 wide, round ends. Flat colours."]
    for i, n in enumerate(notes):
        text(1030, 836 + i * 24, "· " + n, 15, INK, "start", "Courier New, monospace", "bold")
    add('</svg>')

if __name__ == "__main__":
    sheet()
    open(sys.argv[1] if len(sys.argv) > 1 else "derek-sheet.svg", "w").write("\n".join(out))
