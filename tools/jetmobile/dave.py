#!/usr/bin/env python3
"""Dave, the dairy boss: character sheet, in the same style as Colin.

Stocky and proud. A tweed flat cap, a walrus moustache, rosy cheeks, dairy
dungarees over a striped shirt, sleeves rolled up, green wellies. A pencil
behind his ear and a clipboard of orders. He built the Jetmobile in his shed.
"""
import math
from characters import (INK, W, add, out, P, line, tube, ell, group, end, hand, GOLD)
import characters as colin

SKIN, SKIN_SH, CHEEK = "#f2b48e", "#dc9670", "#e9847a"
TWEED, TWEED_SH, TWEED_LN = "#8f6c48", "#6e5234", "#b08a5e"
TASH, TASH_SH = "#e4ded4", "#b8b0a2"
DUNG, DUNG_SH = "#5d84a2", "#456680"
SHIRT, STRIPE = "#f7f2e7", "#c9463c"
WELLY, WELLY_SH = "#3f6e3c", "#2c512a"
WOOD, PAPER = "#b07a3e", "#fbf8ef"
STEEL = "#b4bacb"

colin.SKIN = SKIN


def welly(x, y, flip=False, s=1.0):
    group(x, y, s, flip)
    P("M-14 0 V-44 H12 V-18 Q30 -16 34 -6 Q36 0 30 0 Z", WELLY)
    line("M-14 -38 H12", 4, WELLY_SH)
    line("M-14 -4 H33", 4, WELLY_SH)
    end()


def clipboard(x, y, rot=0, s=1.0):
    group(x, y, s, rot=rot)
    P("M-26 -34 h52 v68 h-52 Z", WOOD)
    P("M-21 -26 h42 v56 h-42 Z", PAPER, 3.5)
    P("M-10 -38 h20 v10 h-20 Z", STEEL, 3.5)
    add('<text x="0" y="-14" font-family="Archivo Black" font-size="7" fill="#29283b" text-anchor="middle">ORDERS</text>')
    for i, yy in enumerate((-4, 6, 16, 26)):
        line(f"M-15 {yy} h{18 + (i * 7) % 12}", 2.5, "#8a94b8")
        line(f"M12 {yy - 3} l3 3 l5 -6", 2.5, "#3f9a4a")
    end()


def spanner(x, y, rot=0, s=1.0):
    group(x, y, s, rot=rot)
    P("M-4 0 V-50 h8 V0 Z", STEEL, 3.5)
    P("M-12 -50 Q-14 -66 -4 -70 V-60 H4 V-70 Q14 -66 12 -50 Q0 -42 -12 -50 Z", STEEL, 3.5)
    P("M-10 0 Q-12 14 0 16 Q12 14 10 0 Q0 -6 -10 0 Z", STEEL, 3.5)
    end()


def pencil(x, y, rot=0):
    group(x, y, 1, rot=rot)
    P("M-3 -16 h6 v26 l-3 6 l-3 -6 Z", "#f4c34e", 3)
    P("M-3 -20 h6 v5 h-6 Z", "#e88a9a", 2.5)
    end()


# ---------------------------------------------------------------- the head
def cap(view):
    if view == "side":
        P("M-48 -16 Q-54 -58 -6 -64 Q40 -66 50 -34 L52 -26 Q0 -30 -48 -16 Z", TWEED)
        P("M40 -30 Q60 -30 74 -22 Q74 -14 64 -14 Q48 -18 36 -20 Z", TWEED_SH)
        line("M-36 -50 Q4 -64 40 -44 M-40 -32 Q0 -46 44 -32", 2.5, TWEED_LN)
        line("M-10 -62 L-20 -20 M14 -62 L8 -26", 2.5, TWEED_LN)
        return
    if view == "back":
        P("M-56 -16 Q-60 -62 0 -66 Q60 -62 56 -16 Q0 -28 -56 -16 Z", TWEED)
        line("M-44 -46 Q0 -60 44 -46 M-50 -28 Q0 -40 50 -28 M-16 -64 L-22 -20 M16 -64 L22 -20", 2.5, TWEED_LN)
        return
    k = 10 if view == "three" else 0
    P(f"M{-56 + k * .6} -18 Q{-60 + k} -64 {k} -68 Q{60 + k} -64 {58 + k} -24 Q{k} -34 {-56 + k * .6} -18 Z", TWEED)
    line(f"M{-44 + k} -48 Q{k} -62 {46 + k} -48 M{-50 + k} -32 Q{k} -44 {52 + k} -34", 2.5, TWEED_LN)
    line(f"M{-14 + k} -66 L{-20 + k} -24 M{18 + k} -66 L{22 + k} -26", 2.5, TWEED_LN)
    P(f"M{-52 + k} -24 Q{k} -38 {60 + k} -28 Q{68 + k} -16 {56 + k} -10 Q{k} -22 {-50 + k} -12 Q{-58 + k} -16 {-52 + k} -24 Z", TWEED_SH)
    ell(k, -68, 5, 3.5, TWEED_SH, 3.5)


def head(view="front", mood="proud"):
    if view == "back":
        ell(-50, 4, 10, 14, SKIN); ell(50, 4, 10, 14, SKIN)
        P("M-50 -10 C-50 -50 -28 -62 0 -62 C28 -62 50 -50 50 -10 V10 C50 40 28 58 0 58 C-28 58 -50 40 -50 10 Z", SKIN)
        P("M-50 -14 Q-56 14 -42 22 Q-36 8 -38 -12 Z", TASH, 3.5)
        P("M50 -14 Q56 14 42 22 Q36 8 38 -12 Z", TASH, 3.5)
        P("M-44 6 Q0 26 44 6 Q42 30 0 34 Q-42 30 -44 6 Z", TASH, 3.5)
        line("M-18 40 q18 8 36 0", 3.5, SKIN_SH)
        cap("back")
        return
    if view == "side":
        P("M-46 -8 C-48 -46 -22 -60 4 -58 C30 -56 44 -42 46 -18 L46 4 Q66 6 64 20 Q60 28 46 26 L44 34 C36 52 20 58 4 58 C-24 58 -44 32 -46 -8 Z", SKIN)
        P("M-6 -8 Q-18 -10 -18 4 Q-18 18 -6 16 Q0 4 -6 -8 Z", SKIN, 4)
        line("M-8 -2 q-6 4 -2 10", 3)
        P("M-30 -16 Q-40 8 -26 18 Q-18 6 -20 -14 Z", TASH, 3.5)
        ell(30, 16, 10, 8, CHEEK, 0, 'opacity="0.6"')
        P("M46 22 Q68 22 70 34 Q66 44 54 38 Q46 44 38 36 Q40 26 46 22 Z", TASH)
        line("M50 30 q8 2 14 0", 2.5, TASH_SH)
        if mood == "shout":
            P("M40 44 Q54 42 58 50 Q52 60 42 56 Z", "#5a1f2c", 3.5)
            line("M20 -28 L46 -20", 7, TASH_SH)
            line("M20 -28 L46 -20", 4, TASH)
        else:
            line("M42 46 Q50 48 56 44", 3.5)
            line("M20 -26 Q34 -36 48 -26", 7, TASH_SH)
            line("M20 -26 Q34 -36 48 -26", 4, TASH)
        add(f'<circle cx="34" cy="-8" r="4" fill="{INK}"/>')
        pencil(-10, -14, rot=70)
        cap("side")
        return

    three = view == "three"
    k = 12 if three else 0
    if not three:
        ell(50, 4, 10, 14, SKIN)
    ell(-50 + (6 if three else 0), 4, 10, 14, SKIN)
    line(f"M{-52 + (6 if three else 0)} -2 q-4 6 0 12", 3)
    if three:
        P("M-44 -8 C-46 -48 -24 -60 4 -60 C32 -60 54 -48 54 -8 V12 C54 42 32 58 6 58 C-22 58 -44 42 -44 12 Z", SKIN)
    else:
        P("M-50 -8 C-50 -48 -28 -60 0 -60 C28 -60 50 -48 50 -8 V12 C50 42 28 58 0 58 C-28 58 -50 42 -50 12 Z", SKIN)
    # grey hair at the sides, under the cap
    P(f"M{-48 + (8 if three else 0)} -16 Q{-54 + (8 if three else 0)} 6 {-42 + (8 if three else 0)} 16 Q{-36 + (8 if three else 0)} 2 {-38 + (8 if three else 0)} -14 Z", TASH, 3.5)
    if not three:
        P("M48 -16 Q54 6 42 16 Q36 2 38 -14 Z", TASH, 3.5)
    else:
        pencil(56, -8, rot=-20)
    # cheeks
    ell(-26 + k, 18, 11, 8, CHEEK, 0, 'opacity="0.6"')
    ell(26 + k, 18, 11, 8, CHEEK, 0, 'opacity="0.6"')
    # eyes and brows
    if mood == "worried":
        add(f'<circle cx="{-18 + k}" cy="-4" r="4.5" fill="{INK}"/><circle cx="{18 + k}" cy="-4" r="4.5" fill="{INK}"/>')
        for d in (-1, 1):
            line(f"M{d * 34 + k} -16 Q{d * 22 + k} -26 {d * 8 + k} -22", 9, TASH_SH)
            line(f"M{d * 34 + k} -16 Q{d * 22 + k} -26 {d * 8 + k} -22", 6, TASH)
        for sx, sy in ((-62, -30), (66, -36)):
            P(f"M{sx} {sy} q5 8 0 11 q-5 -3 0 -11 Z", "#9fd8ff", 2.5)
    elif mood == "shout":
        line(f"M{-24 + k} -6 l10 3 M{24 + k} -6 l-10 3", 4)
        for d in (-1, 1):
            line(f"M{d * 36 + k} -24 L{d * 8 + k} -12", 9, TASH_SH)
            line(f"M{d * 36 + k} -24 L{d * 8 + k} -12", 6, TASH)
        for sx in (-58, 64):
            line(f"M{sx} -70 q-8 -10 0 -20 q8 -10 0 -20", 4, "#c8c0d8")
    elif mood == "laugh":
        line(f"M{-26 + k} -4 Q{-18 + k} -12 {-10 + k} -4 M{10 + k} -4 Q{18 + k} -12 {26 + k} -4", 4)
        for d in (-1, 1):
            line(f"M{d * 34 + k} -20 Q{d * 22 + k} -30 {d * 8 + k} -22", 9, TASH_SH)
            line(f"M{d * 34 + k} -20 Q{d * 22 + k} -30 {d * 8 + k} -22", 6, TASH)
    else:
        add(f'<circle cx="{-18 + k}" cy="-4" r="4.5" fill="{INK}"/><circle cx="{18 + k}" cy="-4" r="4.5" fill="{INK}"/>')
        line(f"M{-28 + k} 2 q-4 4 -2 8 M{28 + k} 2 q4 4 2 8", 2.5, SKIN_SH)
        for d in (-1, 1):
            line(f"M{d * 34 + k} -18 Q{d * 22 + k} -28 {d * 8 + k} -20", 9, TASH_SH)
            line(f"M{d * 34 + k} -18 Q{d * 22 + k} -28 {d * 8 + k} -20", 6, TASH)
    # the big nose
    ell(2 + k, 12, 11, 10, SKIN_SH, 4)
    ell(-1 + k, 9, 3.5, 2.5, "#ffe0c8", 0)
    # mouth, under the moustache
    if mood == "shout":
        P(f"M{-16 + k} 34 Q{k} 30 {16 + k} 34 Q{14 + k} 56 {k} 56 Q{-14 + k} 56 {-16 + k} 34 Z", "#5a1f2c")
        P(f"M{-8 + k} 50 Q{k} 44 {8 + k} 50 Q{k} 54 {-8 + k} 50 Z", "#d86a7a", 2.5)
    elif mood == "laugh":
        P(f"M{-18 + k} 32 Q{k} 30 {18 + k} 32 Q{16 + k} 52 {k} 52 Q{-16 + k} 52 {-18 + k} 32 Z", "#5a1f2c")
        P(f"M{-16 + k} 33 Q{k} 31 {16 + k} 33 L{15 + k} 38 Q{k} 36 {-15 + k} 38 Z", "#ffffff", 2.5)
        for sx, sy in ((-100, 12), (56, 12)):
            add(f'<text x="{sx}" y="{sy}" font-family="Archivo Black" font-size="16" fill="{DUNG}" stroke="{INK}" stroke-width="1">HO!</text>')
    elif mood == "worried":
        line(f"M{-10 + k} 44 q5 -4 10 0 q5 4 10 0", 4)
    else:
        line(f"M{-12 + k} 42 Q{k} 50 {12 + k} 42", 4)
    # the walrus moustache
    P(f"M{-38 + k} 28 Q{-34 + k} 16 {-12 + k} 18 Q{k} 22 {12 + k} 18 Q{34 + k} 16 {38 + k} 28 Q{44 + k} 40 {32 + k} 38 Q{20 + k} 30 {k} 34 Q{-20 + k} 30 {-32 + k} 38 Q{-44 + k} 40 {-38 + k} 28 Z", TASH)
    line(f"M{-26 + k} 26 l-4 8 M{-16 + k} 26 l-2 8 M{16 + k} 26 l2 8 M{26 + k} 26 l4 8", 2.5, TASH_SH)
    cap(view)


# ---------------------------------------------------------------- the body
def body(view="front", arms="hang"):
    if view in ("front", "back"):
        tube([(-20, -84), (-22, -60), (-22, -42)], 32, DUNG_SH)
        tube([(20, -84), (22, -60), (22, -42)], 32, DUNG_SH)
        welly(-26, 0, flip=True); welly(26, 0)
        P("M-14 -204 h28 v20 h-28 Z", SKIN_SH, 4)
        if arms == "hang":
            for sgn in (-1, 1):
                tube([(sgn * 50, -184), (sgn * 66, -158)], 30, SHIRT)
                tube([(sgn * 66, -156), (sgn * 72, -128), (sgn * 68, -104)], 24, SKIN)
                line(f"M{sgn * 64} -150 l{sgn * 4} 4 M{sgn * 68} -138 l{sgn * 4} 4", 2, SKIN_SH)
                tube([(sgn * 58, -168), (sgn * 68, -158)], 34, SHIRT)
                line(f"M{sgn * 50} -164 l{sgn * 18} -12", 3, STRIPE)
                hand(sgn * 68, -94, ang=sgn * -4, s=1.1)
        # striped shirt, then the dungarees with a round belly
        P("M-50 -186 Q-26 -200 0 -200 Q26 -200 50 -186 L50 -150 H-50 Z", SHIRT)
        for xx in range(-42, 50, 12):
            line(f"M{xx} -196 V-152", 3, STRIPE)
        P("M-54 -150 Q-66 -110 -54 -80 Q0 -66 54 -80 Q66 -110 54 -150 Z", DUNG)
        P("M34 -150 Q62 -110 52 -82 Q58 -80 54 -80 Q66 -110 54 -150 Z", DUNG_SH, 0)
        if view == "front":
            P("M-30 -184 H30 V-150 H-30 Z", DUNG)
            line("M-30 -184 L-46 -198 M30 -184 L46 -198", 7, DUNG_SH)
            ell(-30, -180, 4, 4, GOLD, 3); ell(30, -180, 4, 4, GOLD, 3)
            P("M-26 -178 h52 v22 h-52 Z", SHIRT, 3)
            add('<text x="0" y="-169.5" font-family="Archivo Black" font-size="6" fill="#c9463c" text-anchor="middle">CASCADEVILLE</text>')
            add('<text x="0" y="-159.5" font-family="Archivo Black" font-size="7" fill="#456680" text-anchor="middle">DAIRY</text>')
            line("M-40 -120 h22 M18 -120 h22", 3)
            # the spanner in his pocket
            group(40, -110, rot=10)
            P("M-3 0 V-26 h6 V0 Z", STEEL, 3)
            P("M-9 -26 Q-10 -38 -3 -40 V-32 H3 V-40 Q10 -38 9 -26 Q0 -20 -9 -26 Z", STEEL, 3)
            end()
            P("M28 -114 h26 v18 h-26 Z", DUNG_SH, 3.5)
        else:
            line("M-30 -196 L30 -152 M30 -196 L-30 -152", 7, DUNG_SH)
            P("M-26 -128 h52 v26 h-52 Z", DUNG_SH, 3.5)
        return (0, -258)
    if view == "three":
        tube([(-14, -84), (-16, -60), (-16, -42)], 32, DUNG_SH)
        welly(-20, 0, s=.95)
        tube([(22, -84), (24, -60), (26, -42)], 32, DUNG)
        welly(30, 0)
        P("M-8 -204 h28 v20 h-28 Z", SKIN_SH, 4)
        tube([(-40, -184), (-54, -158)], 28, SHIRT)
        tube([(-54, -156), (-60, -128), (-56, -104)], 22, SKIN_SH)
        hand(-56, -94, s=1.05)
        P("M-42 -186 Q-16 -200 8 -200 Q34 -200 58 -186 L58 -150 H-42 Z", SHIRT)
        for xx in range(-34, 58, 12):
            line(f"M{xx} -196 V-152", 3, STRIPE)
        P("M-46 -150 Q-58 -110 -46 -80 Q8 -66 62 -80 Q74 -110 62 -150 Z", DUNG)
        P("M42 -150 Q70 -110 60 -82 Q66 -80 62 -80 Q74 -110 62 -150 Z", DUNG_SH, 0)
        P("M-18 -184 H40 V-150 H-18 Z", DUNG)
        line("M-18 -184 L-30 -198 M40 -184 L54 -198", 7, DUNG_SH)
        ell(-18, -180, 4, 4, GOLD, 3); ell(40, -180, 4, 4, GOLD, 3)
        P("M-14 -178 h50 v22 h-50 Z", SHIRT, 3)
        add('<text x="11" y="-169.5" font-family="Archivo Black" font-size="5.8" fill="#c9463c" text-anchor="middle">CASCADEVILLE</text>')
        add('<text x="11" y="-159.5" font-family="Archivo Black" font-size="7" fill="#456680" text-anchor="middle">DAIRY</text>')
        tube([(58, -184), (74, -158)], 30, SHIRT)
        tube([(74, -156), (80, -128), (76, -104)], 24, SKIN)
        tube([(66, -168), (76, -158)], 34, SHIRT)
        line("M58 -164 l18 -12", 3, STRIPE)
        hand(76, -94, s=1.1)
        return (8, -258)
    if view == "side":
        tube([(-6, -84), (-8, -60), (-10, -42)], 32, DUNG_SH)
        welly(-10, 0, s=.95)
        tube([(6, -84), (8, -60), (10, -42)], 32, DUNG)
        welly(12, 0)
        P("M-12 -204 h24 v20 h-24 Z", SKIN_SH, 4)
        P("M-30 -186 Q-16 -200 4 -200 Q26 -198 34 -186 L36 -150 H-32 Z", SHIRT)
        for xx in range(-24, 36, 12):
            line(f"M{xx} -196 V-152", 3, STRIPE)
        P("M-34 -150 Q-44 -110 -30 -80 Q10 -68 38 -80 Q66 -110 40 -150 Z", DUNG)
        P("M-34 -150 Q-44 -110 -30 -80 Q-22 -78 -18 -77 Q-32 -110 -22 -150 Z", DUNG_SH, 0)
        line("M30 -184 L34 -150", 7, DUNG_SH)
        line("M30 -184 L-24 -150", 7, DUNG_SH)
        tube([(0, -186), (8, -160)], 30, SHIRT)
        tube([(8, -158), (14, -130), (20, -108)], 24, SKIN)
        tube([(4, -170), (10, -160)], 34, SHIRT)
        line("M-6 -164 l20 -6", 3, STRIPE)
        hand(22, -98, ang=-14, s=1.1)
        return (4, -258)


def figure(x, y, view, mood="proud", s=1.0):
    group(x, y, s)
    hx, hy = body(view)
    group(hx, hy)
    head(view, mood)
    end()
    end()


# ---------------------------------------------------------------- poses
def pose_orders(x, y, s=1.0):
    """Reading out the orders."""
    group(x, y, s)
    hx, hy = body("front", arms="none")
    # near arm holds the clipboard up, far arm points with the pencil
    tube([(-50, -184), (-66, -160), (-56, -138)], 28, SHIRT)
    tube([(-56, -138), (-30, -140), (-14, -152)], 22, SKIN)
    clipboard(-4, -170, rot=-8, s=1.15)
    hand(-14, -152, ang=-60, s=1.05)
    tube([(50, -184), (66, -164)], 30, SHIRT)
    tube([(66, -162), (60, -148), (34, -150)], 22, SKIN)
    hand(30, -152, ang=70, s=1.05)
    pencil(24, -164, rot=-40)
    group(hx, hy, rot=-6)
    head("front", "proud")
    end()
    P("M70 -330 h150 v50 h-150 Z", "#ffffff", 4)
    P("M90 -280 L70 -262 L106 -280 Z", "#ffffff", 4)
    line("M91 -281.5 H105", 4, "#ffffff")
    add('<text x="145" y="-310" font-family="Archivo Black" font-size="14" fill="#29283b" text-anchor="middle">NUMBER 12:</text>')
    add('<text x="145" y="-290" font-family="Archivo Black" font-size="14" fill="#c9463c" text-anchor="middle">THREE PINTS!</text>')
    end()


def pose_proud(x, y, s=1.0):
    """'Built her in my shed.' Thumbs up, spanner on his shoulder."""
    group(x, y, s)
    hx, hy = body("front", arms="none")
    # spanner arm, resting it on his shoulder
    tube([(50, -184), (72, -156)], 30, SHIRT)
    tube([(72, -154), (66, -186), (52, -210)], 22, SKIN)
    spanner(54, -214, rot=-150, s=1.1)
    hand(50, -212, ang=170, fist=True, s=1.05)
    # thumbs up
    tube([(-50, -184), (-72, -160)], 30, SHIRT)
    tube([(-72, -158), (-90, -140), (-92, -170)], 22, SKIN)
    group(-92, -184, 1.1)
    P("M-10 -6 Q-12 12 0 14 Q12 14 11 0 Q10 -8 0 -8 Q-8 -8 -10 -6 Z", SKIN)
    P("M-2 -8 Q-4 -26 4 -28 Q10 -26 8 -8 Z", SKIN, 4)
    line("M-6 0 h12 M-6 6 h12", 2.5)
    end()
    group(hx, hy, rot=4)
    head("front", "laugh")
    end()
    end()


# ---------------------------------------------------------------- the sheet
def sheet():
    add('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1600 1060" width="1600" height="1060">')
    add('<rect width="1600" height="1060" fill="#e6efe4"/>')
    for x in range(0, 1600, 40):
        add(f'<line x1="{x}" y1="0" x2="{x}" y2="1060" stroke="#d6e2d2" stroke-width="1"/>')
    for y in range(0, 1060, 40):
        add(f'<line x1="0" y1="{y}" x2="1600" y2="{y}" stroke="#d6e2d2" stroke-width="1"/>')
    add('<rect x="0" y="0" width="1600" height="74" fill="#29283b"/>')
    add('<text x="40" y="50" font-family="Archivo Black" font-size="34" fill="#f2b48e">DAVE</text>')
    add('<text x="160" y="50" font-family="Archivo Black" font-size="20" fill="#f7f2e7">THE DAIRY BOSS  ·  JETMOBILE CHARACTER SHEET  ·  DRAFT 1</text>')
    add('<text x="1560" y="48" font-family="Courier New, monospace" font-weight="bold" font-size="16" fill="#9fd0a8" text-anchor="end">IN THE STYLE OF NIBBLE</text>')
    add('<text x="40" y="112" font-family="Archivo Black" font-size="18" fill="#29283b">TURNAROUND</text>')
    base = 540
    for i in range(0, 4):
        y = base - i * 112
        add(f'<line x1="40" y1="{y}" x2="980" y2="{y}" stroke="#b8ccb2" stroke-width="1.5" stroke-dasharray="6 6"/>')
        add(f'<text x="44" y="{y - 6}" font-family="Courier New, monospace" font-size="13" fill="#90a88a">{i}</text>')
    for x, view, label in ((180, "front", "FRONT"), (420, "three", "THREE-QUARTER"), (650, "side", "SIDE"), (870, "back", "BACK")):
        add(f'<ellipse cx="{x}" cy="{base}" rx="74" ry="10" fill="#29283b" opacity="0.12"/>')
        figure(x, base, view)
        add(f'<text x="{x}" y="{base + 40}" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">{label}</text>')
    add('<text x="1030" y="112" font-family="Archivo Black" font-size="18" fill="#29283b">EXPRESSIONS</text>')
    for i, (mood, label) in enumerate((("proud", "PROUD (DEFAULT)"), ("shout", "“WHERE’S MY MILK?!”"), ("worried", "WORRIED"), ("laugh", "HO HO!"))):
        cx = 1130 + (i % 2) * 250
        cy = 226 + (i // 2) * 216
        add(f'<circle cx="{cx}" cy="{cy}" r="94" fill="#d4e2cf"/>')
        group(cx, cy + 6, 1.0)
        head("three", mood)
        end()
        add(f'<text x="{cx}" y="{cy + 116}" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">{label}</text>')
    add('<text x="40" y="630" font-family="Archivo Black" font-size="18" fill="#29283b">POSES</text>')
    add('<ellipse cx="200" cy="1000" rx="90" ry="10" fill="#29283b" opacity="0.12"/>')
    pose_orders(200, 1000, .95)
    add('<text x="250" y="1036" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">READING THE ORDERS</text>')
    add('<ellipse cx="640" cy="1000" rx="90" ry="10" fill="#29283b" opacity="0.12"/>')
    pose_proud(640, 1000, .95)
    add('<text x="640" y="1036" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">“BUILT HER IN MY SHED.”</text>')
    add('<text x="1030" y="630" font-family="Archivo Black" font-size="18" fill="#29283b">COLOURS</text>')
    sw = [(INK, "INK"), (SKIN, "SKIN"), (TWEED, "TWEED"), (TASH, "MOUSTACHE"), (DUNG, "DUNGAREES"), (STRIPE, "STRIPES"), (WELLY, "WELLIES"), (WOOD, "CLIPBOARD")]
    for i, (c, n) in enumerate(sw):
        x = 1030 + (i % 4) * 135
        y = 652 + (i // 4) * 80
        add(f'<rect x="{x}" y="{y}" width="46" height="46" rx="8" fill="{c}" stroke="{INK}" stroke-width="3"/>')
        add(f'<text x="{x + 54}" y="{y + 20}" font-family="Courier New, monospace" font-weight="bold" font-size="12" fill="#29283b">{n}</text>')
        add(f'<text x="{x + 54}" y="{y + 36}" font-family="Courier New, monospace" font-size="12" fill="#5a6a54">{c}</text>')
    notes = ["Shorter and wider than Colin. A round belly.",
             "Tweed flat cap, worn the right way round.",
             "A walrus moustache, bushy brows, rosy cheeks.",
             "Dungarees over a striped shirt, sleeves rolled.",
             "Green wellies. A pencil behind his ear.",
             "A spanner in his pocket: he built the Jetmobile."]
    for i, n in enumerate(notes):
        add(f'<text x="1030" y="{842 + i * 24}" font-family="Courier New, monospace" font-weight="bold" font-size="15" fill="#29283b">· {n}</text>')
    add('</svg>')


if __name__ == "__main__":
    sheet()
    open("dave-sheet.svg", "w").write("\n".join(out))
