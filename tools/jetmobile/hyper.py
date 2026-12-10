#!/usr/bin/env python3
"""Hyper Dairy, the rival milkman: character sheet, in the same style as Colin.

Big shoulders on little legs, a spray tan, a huge quiff, a neon visor and a
chrome milk tank on his back with a spray gun on a hose.
"""
import math
from characters import (INK, W, add, out, P, line, tube, ell, group, end, hand, GOLD, NAVY)
import characters as colin

PURPLE, PURPLE_SH, PURPLE_HI = "#7134a8", "#4f2178", "#9b5ad0"
NEON, NEON_SH = "#a4ff6e", "#5ccf3a"
CHROME, CHROME_MID, CHROME_DK = "#eef0f6", "#b4bacb", "#6e7590"
TAN, TAN_SH = "#f2a66e", "#d88650"
HAIR, HAIR_HI = "#2b1b16", "#6a4a3a"
BLACK = "#22202e"
MILK = "#ffffff"

colin.SKIN = TAN                    # hands share Colin's drawing, in his tan


def trainer(x, y, flip=False, s=1.0):
    group(x, y, s, flip)
    P("M-16 0 Q-20 -24 -8 -26 L8 -26 Q14 -14 34 -10 Q40 -4 36 0 Z", BLACK)
    line("M-17 -4 H37", 5, NEON)
    line("M-4 -24 l4 8 l6 -6", 3, NEON)
    end()


def visor_glow(x, y, w, rot=0):
    add(f'<ellipse cx="{x}" cy="{y}" rx="{w}" ry="{w * .32}" fill="{NEON}" opacity="0.25" transform="rotate({rot} {x} {y})"/>')


# ---------------------------------------------------------------- the head
def head(view="front", mood="sneer"):
    if view == "back":
        ell(-44, 6, 9, 13, TAN); ell(44, 6, 9, 13, TAN)
        P("M-44 -20 C-46 -50 -24 -58 0 -58 C24 -58 46 -50 44 -20 L46 20 C46 46 26 58 0 58 C-26 58 -46 46 -46 20 Z", TAN)
        P("M-48 -20 C-56 -64 -22 -92 18 -90 C52 -88 64 -66 54 -40 L50 24 Q26 44 0 44 Q-26 44 -50 24 Z", HAIR)
        line("M-30 -66 Q0 -84 36 -68", 3.5, HAIR_HI)
        line("M-40 -30 Q0 -46 42 -30", 3, HAIR_HI)
        line("M-34 8 Q0 -2 36 8", 3, HAIR_HI)
        P("M-50 -12 h8 v14 h-8 Z", NEON, 3); P("M42 -12 h8 v14 h-8 Z", NEON, 3)
        line("M-48 -6 Q0 2 48 -6", 5)
        return
    if view == "side":
        ell(-10, 6, 9, 13, TAN)
        P("M-44 -10 C-46 -48 -20 -58 6 -56 C30 -54 42 -40 44 -18 L52 -2 Q54 4 46 8 Q50 18 46 22 L56 44 Q52 58 30 60 C6 62 -22 56 -36 40 C-46 26 -46 8 -44 -10 Z", TAN)
        P("M-38 40 Q0 60 44 52 Q30 64 6 62 Q-22 58 -38 40 Z", TAN_SH, 0, 'opacity="0.6"')
        P("M-4 -4 Q-16 -6 -16 8 Q-16 20 -4 18 Q2 6 -4 -4 Z", TAN, 4)
        # the quiff, sweeping forward over his brow
        P("M-48 -10 C-58 -56 -26 -92 12 -96 C48 -98 74 -78 78 -56 C70 -46 56 -46 46 -40 C40 -26 30 -28 28 -36 C10 -30 -20 -30 -40 -6 Z", HAIR)
        line("M-20 -78 Q20 -96 60 -70", 4, HAIR_HI)
        line("M-30 -50 Q10 -66 46 -50", 3, HAIR_HI)
        # visor wrapping to his temple
        visor_glow(30, -12, 30)
        P("M-2 -20 Q24 -24 54 -18 L52 -2 Q24 -6 0 -4 Z", NEON)
        line("M10 -18 L44 -17", 2.5, MILK)
        if mood == "laugh":
            P("M30 24 Q46 20 56 30 Q52 50 36 50 Q26 44 30 24 Z", "#5a1f2c")
            P("M32 25 Q46 22 55 30 L52 34 Q42 28 32 30 Z", MILK, 2.5)
        elif mood == "splat":
            line("M34 34 q6 -4 10 0 q6 4 10 0", 4)
        else:
            line("M30 34 Q44 34 54 24", 4)
        if mood == "splat":
            P("M10 -40 Q-4 -16 14 6 Q26 16 40 4 Q54 18 66 2 Q76 -18 62 -40 Q38 -56 10 -40 Z", MILK, 4)
            for dx, ln in ((18, 20), (38, 28), (58, 16)):
                P(f"M{dx - 4} 4 v{ln} q4 8 8 0 v-{ln} Z", MILK, 3.5)
            for sx, sy in ((84, -30), (90, -4), (76, -58), (96, -46)):
                ell(sx, sy, 5, 4, MILK, 3)
        return

    three = view == "three"
    k = 12 if three else 0
    if not three:
        ell(46, 6, 9, 13, TAN)
    ell(-46 + (6 if three else 0), 6, 9, 13, TAN)
    line(f"M{-48 + (6 if three else 0)} 0 q-4 6 0 12", 3)
    if three:
        P("M-40 -20 C-42 -50 -20 -58 6 -58 C30 -58 50 -50 50 -20 L54 20 C54 46 32 60 8 60 C-18 60 -42 46 -42 20 Z", TAN)
    else:
        P("M-44 -20 C-46 -50 -24 -58 0 -58 C24 -58 46 -50 44 -20 L48 20 C48 46 26 60 0 60 C-26 60 -48 46 -48 20 Z", TAN)
    P(f"M{-40 + k} 30 Q{k} 52 {44 + k} 30 Q{30 + k} 60 {k + 2} 60 Q{-26 + k} 60 {-40 + k} 30 Z", TAN_SH, 0, 'opacity="0.55"')
    line(f"M{2 + k} 50 v8", 3.5)
    # brows above the visor
    if mood == "furious":
        line(f"M{-38 + k} -36 L{-8 + k} -22 M{8 + k} -22 L{38 + k} -36", 7)
    elif mood == "laugh":
        line(f"M{-36 + k} -32 Q{-22 + k} -40 {-8 + k} -32 M{8 + k} -32 Q{22 + k} -40 {36 + k} -32", 6)
    elif mood == "splat":
        line(f"M{-36 + k} -36 Q{-22 + k} -28 {-8 + k} -30 M{8 + k} -30 Q{22 + k} -28 {36 + k} -36", 6)
    else:
        line(f"M{-36 + k} -28 L{-8 + k} -24 M{8 + k} -26 L{36 + k} -36", 6)
    # the visor
    visor_glow(k, -8, 56)
    if three:
        P("M-42 -18 Q8 -26 56 -16 L56 2 Q8 -6 -42 2 Z", NEON)
        line("M-32 -16 L40 -18", 2.5, MILK)
    else:
        P("M-50 -16 Q0 -24 50 -16 L50 2 Q0 -6 -50 2 Z", NEON)
        line("M-40 -15 L36 -18", 2.5, MILK)
    # nose
    line(f"M{4 + k} 6 Q{16 + k} 16 {3 + k} 21", 4)
    # mouth
    if mood == "laugh":
        P(f"M{-24 + k} 26 Q{k} 20 {28 + k} 24 Q{24 + k} 54 {2 + k} 54 Q{-22 + k} 52 {-24 + k} 26 Z", "#5a1f2c")
        P(f"M{-22 + k} 26 Q{k} 21 {26 + k} 25 L{24 + k} 32 Q{k} 28 {-20 + k} 32 Z", MILK, 2.5)
        P(f"M{-10 + k} 48 Q{2 + k} 40 {14 + k} 48 Q{2 + k} 52 {-10 + k} 48 Z", "#d86a7a", 2.5)
        for sx, sy, t in ((-96, 6, "HA!"), (60, 6, "HA!")):
            add(f'<text x="{sx}" y="{sy}" font-family="Archivo Black" font-size="16" fill="{PURPLE}" stroke="{INK}" stroke-width="1">{t}</text>')
    elif mood == "furious":
        P(f"M{-20 + k} 30 h44 v12 h-44 Z", MILK, 4)
        line(f"M{-9 + k} 30 v12 M{2 + k} 30 v12 M{13 + k} 30 v12", 2.5)
        for sx in (-56, 64):
            line(f"M{sx} -70 q-8 -10 0 -20 q8 -10 0 -20", 4, "#c8c0d8")
    elif mood == "splat":
        line(f"M{-16 + k} 34 q8 -6 14 0 q8 6 14 0 q6 -6 10 0", 4)
        # milk all over his face
        P(f"M{-30 + k} -40 Q{-50 + k} -20 {-34 + k} 0 Q{-20 + k} 10 {-6 + k} -2 Q{10 + k} 14 {26 + k} -4 Q{46 + k} -14 {34 + k} -40 Q{10 + k} -54 {-30 + k} -40 Z", MILK, 4)
        for dx, ln in ((-26, 22), (-4, 30), (20, 18)):
            P(f"M{dx - 4 + k} -2 v{ln} q4 8 8 0 v-{ln} Z", MILK, 3.5)
        for sx, sy in ((-66, -50), (70, -36), (60, -70), (-72, -14)):
            ell(sx, sy, 5, 4, MILK, 3)
    else:
        P(f"M{-18 + k} 34 Q{4 + k} 38 {28 + k} 22 Q{26 + k} 34 {12 + k} 38 Q{-4 + k} 42 {-18 + k} 34 Z", "#5a1f2c")
        P(f"M{6 + k} 32 L{26 + k} 24 L{25 + k} 30 L{10 + k} 36 Z", MILK, 2.5)
    # the quiff, on top of it all
    if three:
        P("M-44 -24 C-50 -72 -12 -100 26 -96 C60 -94 78 -74 70 -50 C62 -38 50 -44 46 -52 C38 -38 0 -40 -44 -24 Z", HAIR)
        line("M-24 -76 Q10 -96 52 -84", 4, HAIR_HI)
        line("M-28 -48 Q10 -66 46 -60", 3, HAIR_HI)
    else:
        P("M-48 -24 C-56 -72 -20 -100 20 -96 C54 -94 70 -72 62 -48 C54 -36 42 -42 38 -50 C30 -36 -8 -40 -48 -24 Z", HAIR)
        line("M-30 -76 Q4 -96 44 -84", 4, HAIR_HI)
        line("M-34 -48 Q0 -66 38 -60", 3, HAIR_HI)
    if mood == "splat":
        P(f"M{-10 + k} -96 Q{8 + k} -108 {26 + k} -96 Q{20 + k} -88 {8 + k} -92 Q{-2 + k} -86 {-10 + k} -96 Z", MILK, 3.5)


# ---------------------------------------------------------------- the body
def badge(x, y, s=1.0):
    group(x, y, s)
    ell(0, 0, 14, 14, BLACK, 4)
    P("M3 -10 L-6 2 L0 2 L-3 11 L7 -2 L1 -2 Z", NEON, 2)
    end()


def belt(x0, x1, y):
    P(f"M{x0} {y} H{x1} V{y + 12} H{x0} Z", BLACK, 4)
    P(f"M-12 {y - 2} h24 v16 h-24 Z", GOLD, 3.5)
    add(f'<text x="0" y="{y + 10}" font-family="Archivo Black" font-size="9" fill="{INK}" text-anchor="middle">HD</text>')


def tank(x, y, w=36, h=104, label=True):
    """The chrome milk tank, standing on his back."""
    P(f"M{x - w} {y + 16} Q{x - w} {y} {x} {y} Q{x + w} {y} {x + w} {y + 16} V{y + h - 16} Q{x + w} {y + h} {x} {y + h} Q{x - w} {y + h} {x - w} {y + h - 16} Z", CHROME_MID)
    P(f"M{x - w * .5} {y + 8} Q{x - w * .5} {y + 4} {x - w * .2} {y + 4} V{y + h - 6} Q{x - w * .5} {y + h - 6} {x - w * .5} {y + h - 12} Z", CHROME, 0)
    P(f"M{x + w * .45} {y + 10} V{y + h - 10} Q{x + w} {y + h - 16} {x + w} {y + h - 30} V{y + 30} Q{x + w} {y + 14} {x + w * .45} {y + 10} Z", CHROME_DK, 0, 'opacity="0.5"')
    for yy in (y + 22, y + h - 26):
        P(f"M{x - w} {yy} H{x + w} V{yy + 7} H{x - w} Z", NEON, 3)
    if label:
        P(f"M{x - w * .8} {y + h / 2 - 12} h{w * 1.6} v24 h-{w * 1.6} Z", PURPLE, 3)
        add(f'<text x="{x}" y="{y + h / 2 + 6}" font-family="Archivo Black" font-size="15" fill="{NEON}" text-anchor="middle" font-style="italic">HYPER</text>')
    ell(x, y - 2, 10, 5, CHROME_DK, 3.5)


def gun(x, y, rot=0, s=1.0):
    """The Hyper Spray: a chrome nozzle on a grip."""
    group(x, y, s, rot=rot)
    P("M-6 0 L-10 22 L2 24 L6 4 Z", BLACK, 4)
    P("M-14 -10 H34 Q40 -10 40 -4 V2 Q40 8 34 8 H-14 Z", CHROME_MID, 4)
    P("M34 -8 H48 V6 H34 Z", NEON, 3.5)
    line("M-10 -6 H28", 2.5, CHROME)
    end()


def body(view="front", arms="hang"):
    if view in ("front", "back"):
        if view == "back":
            pass
        tube([(-16, -112), (-18, -64), (-20, -24)], 24, PURPLE_SH)
        tube([(16, -112), (18, -64), (20, -24)], 24, PURPLE_SH)
        trainer(-24, 0, flip=True); trainer(24, 0)
        if view == "front":
            # the tank's top, over his shoulders, and the hose
            P("M-30 -262 Q-30 -276 0 -276 Q30 -276 30 -262 V-240 H-30 Z", CHROME_MID)
            ell(0, -278, 10, 5, CHROME_DK, 3.5)
        P("M-14 -250 h28 v22 h-28 Z", TAN_SH, 4)
        if arms == "hang":
            for sgn in (-1, 1):
                tube([(sgn * 62, -224), (sgn * 84, -172), (sgn * 80, -128)], 32, PURPLE)
                tube([(sgn * 81, -136), (sgn * 80, -124)], 33, NEON)
                hand(sgn * 80, -112, ang=sgn * -4, s=1.15)
        P("M-70 -226 Q-76 -200 -60 -160 L-40 -108 Q0 -100 40 -108 L60 -160 Q76 -200 70 -226 Q40 -246 0 -246 Q-40 -246 -70 -226 Z", PURPLE)
        P("M44 -240 Q72 -214 62 -162 L42 -110 L40 -108 L60 -160 Q76 -200 70 -226 Z", PURPLE_SH, 0)
        P("M-60 -226 Q-30 -238 -10 -236 Q-40 -226 -56 -200 Z", PURPLE_HI, 0, 'opacity="0.6"')
        if view == "front":
            P("M-24 -244 L-6 -226 L-12 -248 Z", NEON, 3.5)
            P("M24 -244 L6 -226 L12 -248 Z", NEON, 3.5)
            line("M0 -232 V-112", 5, NEON)
            line("M0 -232 V-112", 2, NEON_SH)
            badge(-34, -196)
            # hose from the tank, over his shoulder, to the gun on his hip
            line("M26 -262 Q70 -268 66 -210", 9)
            line("M26 -262 Q70 -268 66 -210", 5, CHROME_DK)
            belt(-38, 38, -122)
            gun(44, -112, rot=96, s=.8)
        else:
            tank(0, -268, 40, 120)
            line("M30 -260 Q76 -258 72 -200", 9)
            line("M30 -260 Q76 -258 72 -200", 5, CHROME_DK)
            belt(-38, 38, -122)
        return (0, -306)
    if view == "three":
        tube([(-12, -112), (-16, -64), (-18, -24)], 24, PURPLE_SH)
        trainer(-20, 0, s=.95)
        tube([(18, -112), (22, -64), (24, -24)], 24, PURPLE)
        trainer(28, 0)
        P("M-36 -262 Q-36 -276 -8 -276 Q20 -276 20 -262 V-240 H-36 Z", CHROME_MID)
        P("M-8 -250 h28 v22 h-28 Z", TAN_SH, 4)
        tube([(-52, -224), (-70, -172), (-66, -128)], 30, PURPLE_SH)
        tube([(-67, -136), (-66, -124)], 31, NEON_SH)
        hand(-66, -112, s=1.1)
        P("M-60 -226 Q-66 -200 -52 -160 L-32 -108 Q4 -100 44 -108 L64 -160 Q80 -200 74 -226 Q44 -246 6 -246 Q-34 -246 -60 -226 Z", PURPLE)
        P("M48 -240 Q76 -214 66 -162 L46 -110 L44 -108 L64 -160 Q80 -200 74 -226 Z", PURPLE_SH, 0)
        P("M-16 -244 L4 -226 L-4 -248 Z", NEON, 3.5)
        P("M30 -244 L10 -226 L18 -248 Z", NEON, 3.5)
        line("M8 -232 V-112", 5, NEON)
        badge(-22, -196)
        belt(-30, 46, -122)
        line("M30 -262 Q78 -268 72 -210", 9)
        line("M30 -262 Q78 -268 72 -210", 5, CHROME_DK)
        tube([(66, -224), (88, -172), (84, -128)], 32, PURPLE)
        tube([(85, -136), (84, -124)], 33, NEON)
        hand(84, -112, s=1.15)
        return (8, -306)
    if view == "side":
        tank(-50, -262, 28, 112, label=False)
        tube([(-6, -112), (-10, -64), (-12, -24)], 24, PURPLE_SH)
        trainer(-12, 0, s=.95)
        tube([(6, -112), (10, -64), (12, -24)], 24, PURPLE)
        trainer(12, 0)
        P("M-12 -252 h24 v24 h-24 Z", TAN_SH, 4)
        P("M-30 -232 Q-38 -180 -26 -110 Q4 -102 30 -110 Q58 -170 52 -216 Q36 -246 2 -246 Q-22 -244 -30 -232 Z", PURPLE)
        P("M-30 -232 Q-38 -180 -26 -110 Q-18 -108 -14 -107 Q-24 -180 -12 -242 Q-24 -240 -30 -232 Z", PURPLE_SH, 0)
        line("M44 -230 Q56 -180 30 -110", 5, NEON)
        P("M20 -246 L36 -226 L38 -240 Z", NEON, 3.5)
        P("M-30 -124 H32 V-112 H-28 Z", BLACK, 4)
        line("M-50 -150 Q-40 -110 0 -116", 9)
        line("M-50 -150 Q-40 -110 0 -116", 5, CHROME_DK)
        tube([(4, -224), (12, -172), (22, -130)], 32, PURPLE)
        tube([(20, -138), (23, -126)], 33, NEON)
        hand(24, -114, ang=-14, s=1.15)
        return (4, -306)


def figure(x, y, view, mood="sneer", s=1.0):
    group(x, y, s)
    hx, hy = body(view)
    group(hx, hy)
    head(view, mood)
    end()
    end()


# ---------------------------------------------------------------- poses
def pose_arms_crossed(x, y, s=1.0):
    """'This is my street now, milk boy.' Leaning back, arms folded."""
    group(x, y, s)
    group(0, 0, rot=-3)
    body("front", arms="none")
    # folded arms across the chest
    tube([(-62, -224), (-78, -186), (-52, -168)], 32, PURPLE)
    tube([(62, -224), (78, -186), (52, -168)], 32, PURPLE)
    tube([(-56, -170), (-10, -172), (40, -186)], 30, PURPLE_SH)
    tube([(56, -166), (10, -164), (-40, -178)], 30, PURPLE)
    tube([(44, -188), (36, -186)], 31, NEON_SH)
    tube([(-44, -180), (-36, -178)], 31, NEON)
    hand(54, -190, ang=-110, s=1.05)
    hand(-56, -180, ang=110, s=1.05)
    group(0, -306)
    head("front", "sneer")
    end()
    end()
    end()


def pose_spray(x, y, s=1.0):
    """The Hyper Spray: a blast of milk from the gun."""
    group(x, y, s)
    tank(-50, -262, 28, 112, label=False)
    tube([(-6, -112), (-26, -66), (-44, -24)], 24, PURPLE_SH)
    group(-46, 0, .95, rot=10); P("M-16 0 Q-20 -24 -8 -26 L8 -26 Q14 -14 34 -10 Q40 -4 36 0 Z", BLACK); line("M-17 -4 H37", 5, NEON); end()
    tube([(6, -112), (30, -70), (40, -24)], 24, PURPLE)
    trainer(42, 0)
    P("M-12 -252 h24 v24 h-24 Z", TAN_SH, 4)
    tube([(-4, -224), (-20, -180), (-8, -150)], 30, PURPLE_SH)
    hand(-4, -140, fist=True, s=1.05)
    P("M-30 -232 Q-38 -180 -26 -110 Q4 -102 30 -110 Q58 -170 52 -216 Q36 -246 2 -246 Q-22 -244 -30 -232 Z", PURPLE)
    P("M-30 -232 Q-38 -180 -26 -110 Q-18 -108 -14 -107 Q-24 -180 -12 -242 Q-24 -240 -30 -232 Z", PURPLE_SH, 0)
    line("M44 -230 Q56 -180 30 -110", 5, NEON)
    P("M-30 -124 H32 V-112 H-28 Z", BLACK, 4)
    line("M-50 -150 Q-20 -90 60 -160 Q90 -190 112 -196", 9)
    line("M-50 -150 Q-20 -90 60 -160 Q90 -190 112 -196", 5, CHROME_DK)
    # the blast, from the nozzle's tip, along the gun
    gx, gy, ga = 132, -204, -6
    r = math.radians(ga)
    tipx, tipy = gx + 48 * math.cos(r) + 1 * math.sin(r), gy + 48 * math.sin(r) - 1 * math.cos(r)
    ux, uy = math.cos(r), math.sin(r)
    nx, ny = -uy, ux
    def at(dist, side):
        return tipx + ux * dist + nx * side, tipy + uy * dist + ny * side
    (ax, ay), (bx, by), (cx, cy), (dx, dy) = at(0, -6), at(170, -46), at(170, 46), at(0, 6)
    ex, ey = at(196, 0)
    P(f"M{ax:.1f} {ay:.1f} L{bx:.1f} {by:.1f} Q{ex:.1f} {ey:.1f} {cx:.1f} {cy:.1f} L{dx:.1f} {dy:.1f} Z", MILK, 4)
    for dist, side, rr in ((150, -54, 10), (160, 52, 12), (196, -20, 9), (120, 44, 7), (118, -50, 6), (204, 24, 7)):
        px, py = at(dist, side)
        ell(round(px, 1), round(py, 1), rr, rr * .8, MILK, 3.5)
    for side, d0, d1 in ((-6, 24, 130), (6, 30, 116), (0, 20, 140)):
        (p0x, p0y), (p1x, p1y) = at(d0, side), at(d1, side * 2.2)
        line(f"M{p0x:.1f} {p0y:.1f} L{p1x:.1f} {p1y:.1f}", 3, "#c8d8e8")
    tube([(10, -222), (60, -214), (110, -206)], 32, PURPLE)
    tube([(104, -206), (114, -204)], 33, NEON)
    gun(132, -204, rot=-6, s=1.0)
    hand(120, -196, fist=True, s=1.1)
    group(10, -306, rot=-6)
    head("side", "laugh")
    end()
    end()


def pose_reel(x, y, s=1.0):
    """Hit full in the face: knocked back, arms flung, milk everywhere. Faces right."""
    group(x, y, s)
    tube([(-6, -112), (-24, -66), (-30, -24)], 24, PURPLE_SH)
    trainer(-30, 0, s=.95)
    tube([(6, -112), (30, -96), (52, -70)], 24, PURPLE)                                    # front leg kicked up
    group(58, -64, 1, rot=-60); P("M-16 0 Q-20 -24 -8 -26 L8 -26 Q14 -14 34 -10 Q40 -4 36 0 Z", BLACK); line("M-17 -4 H37", 5, NEON); end()
    group(0, -112, 1, rot=-16)
    tank(-46, -150, 28, 112, label=False)
    tube([(-4, -112), (-40, -140), (-70, -150)], 30, PURPLE_SH)                             # far arm flung back
    colin.hand(-80, -152, ang=100, s=1.05)
    P("M-30 -120 Q-38 -68 -26 2 Q4 10 30 2 Q58 -58 52 -104 Q36 -134 2 -134 Q-22 -132 -30 -120 Z", PURPLE)
    line("M44 -118 Q56 -68 30 2", 5, NEON)
    P("M-30 -12 H32 V0 H-28 Z", BLACK, 4)
    tube([(8, -112), (36, -150), (40, -186)], 32, PURPLE)                                   # near arm thrown up
    tube([(38, -180), (40, -190)], 33, NEON)
    colin.hand(40, -200, ang=180, s=1.1)
    group(6, -190, rot=-20)
    head("side", "splat")
    end()
    end()
    end()


# ---------------------------------------------------------------- the sheet
def sheet():
    add('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1600 1060" width="1600" height="1060">')
    add('<rect width="1600" height="1060" fill="#efe6f2"/>')
    for x in range(0, 1600, 40):
        add(f'<line x1="{x}" y1="0" x2="{x}" y2="1060" stroke="#e0d4e6" stroke-width="1"/>')
    for y in range(0, 1060, 40):
        add(f'<line x1="0" y1="{y}" x2="1600" y2="{y}" stroke="#e0d4e6" stroke-width="1"/>')
    add('<rect x="0" y="0" width="1600" height="74" fill="#29283b"/>')
    add(f'<text x="40" y="50" font-family="Archivo Black" font-size="34" fill="{NEON}">HYPER DAIRY</text>')
    add('<text x="322" y="50" font-family="Archivo Black" font-size="20" fill="#f7f2e7">THE RIVAL  ·  JETMOBILE CHARACTER SHEET  ·  DRAFT 1</text>')
    add('<text x="1560" y="48" font-family="Courier New, monospace" font-weight="bold" font-size="16" fill="#c9a0ff" text-anchor="end">IN THE STYLE OF NIBBLE</text>')
    add('<text x="40" y="112" font-family="Archivo Black" font-size="18" fill="#29283b">TURNAROUND</text>')
    base = 560
    for i in range(0, 4):
        y = base - i * 118
        add(f'<line x1="40" y1="{y}" x2="980" y2="{y}" stroke="#c4aed0" stroke-width="1.5" stroke-dasharray="6 6"/>')
        add(f'<text x="44" y="{y - 6}" font-family="Courier New, monospace" font-size="13" fill="#a48cb4">{i}</text>')
    for x, view, label in ((180, "front", "FRONT"), (420, "three", "THREE-QUARTER"), (660, "side", "SIDE"), (880, "back", "BACK")):
        add(f'<ellipse cx="{x}" cy="{base}" rx="80" ry="10" fill="#29283b" opacity="0.12"/>')
        figure(x, base, view, s=.98)
        add(f'<text x="{x}" y="{base + 40}" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">{label}</text>')
    add('<text x="1030" y="112" font-family="Archivo Black" font-size="18" fill="#29283b">EXPRESSIONS</text>')
    for i, (mood, label) in enumerate((("sneer", "SNEER (DEFAULT)"), ("laugh", "“MILK BOY!”"), ("furious", "FURIOUS"), ("splat", "PASTEURISED"))):
        cx = 1130 + (i % 2) * 250
        cy = 230 + (i // 2) * 220
        add(f'<circle cx="{cx}" cy="{cy}" r="96" fill="#e2d2ea"/>')
        group(cx, cy + 8, .98)
        head("three", mood)
        end()
        add(f'<text x="{cx}" y="{cy + 120}" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">{label}</text>')
    add('<text x="40" y="650" font-family="Archivo Black" font-size="18" fill="#29283b">POSES</text>')
    add('<ellipse cx="200" cy="1010" rx="90" ry="10" fill="#29283b" opacity="0.12"/>')
    pose_arms_crossed(200, 1010, .95)
    add('<text x="200" y="1044" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">“MY STREET NOW.”</text>')
    add('<ellipse cx="520" cy="1010" rx="110" ry="10" fill="#29283b" opacity="0.12"/>')
    pose_spray(480, 1010, .95)
    add('<text x="560" y="1044" font-family="Archivo Black" font-size="15" fill="#29283b" text-anchor="middle">HYPER SPRAY!</text>')
    add('<text x="1030" y="650" font-family="Archivo Black" font-size="18" fill="#29283b">COLOURS</text>')
    sw = [(INK, "INK"), (TAN, "SPRAY TAN"), (PURPLE, "PURPLE"), (NEON, "NEON"), (CHROME_MID, "CHROME"), (HAIR, "QUIFF"), (BLACK, "BLACK"), (GOLD, "GOLD")]
    for i, (c, n) in enumerate(sw):
        x = 1030 + (i % 4) * 135
        y = 672 + (i // 4) * 80
        add(f'<rect x="{x}" y="{y}" width="46" height="46" rx="8" fill="{c}" stroke="{INK}" stroke-width="3"/>')
        add(f'<text x="{x + 54}" y="{y + 20}" font-family="Courier New, monospace" font-weight="bold" font-size="12" fill="#29283b">{n}</text>')
        add(f'<text x="{x + 54}" y="{y + 36}" font-family="Courier New, monospace" font-size="12" fill="#6a5a74">{c}</text>')
    notes = ["Taller than Colin: big shoulders, little legs.",
             "A spray tan, a huge quiff, a cleft chin.",
             "Neon visor, always on. It glows.",
             "Chrome milk tank on his back. A hose runs",
             "  to the Hyper Spray on his hip.",
             "Purple jumpsuit, neon zip, HD on his belt."]
    for i, n in enumerate(notes):
        add(f'<text x="1030" y="{862 + i * 24}" font-family="Courier New, monospace" font-weight="bold" font-size="15" fill="#29283b">· {n}</text>' if not n.startswith("  ") else f'<text x="1046" y="{862 + i * 24}" font-family="Courier New, monospace" font-weight="bold" font-size="15" fill="#29283b">{n.strip()}</text>')
    add('</svg>')


if __name__ == "__main__":
    sheet()
    open("hyper-sheet.svg", "w").write("\n".join(out))
