#!/usr/bin/env python3
"""The hazards on the doorstep run: the dog, the cat, the crow, the kid and the gnome.

Same style as Colin: thick ink lines, flat colours, one highlight, big heads.
Each has two poses: waiting, and having a go.
"""
import math
from characters import INK, W, add, out, P, line, tube, ell, group, end, GOLD
import characters as colin

MILK, CAP_FOIL = "#ffffff", "#c8ccd4"
# the dog
DOG, DOG_SH, DOG_PATCH, NOSE = "#c98b52", "#a86d3c", "#f3e6cf", "#29283b"
COLLAR = "#d0453c"
# the cat
CAT, CAT_SH, CAT_HI, EYE = "#3a3748", "#2c2a38", "#57536a", "#f4d34a"
# the crow
CROW, CROW_SH, CROW_HI, BEAK = "#34324a", "#26243a", "#5a5880", "#e8a640"
# the kid
KSKIN, KSKIN_SH, GINGER, FRECK = "#f6c9a4", "#e3a986", "#e0782e", "#c8703e"
JUMPER, JUMPER2, SHORTS = "#e0503e", "#f4c34e", "#4a6aa0"
# the gnome
G_HAT, G_HAT_SH, BEARD, G_COAT, G_BELT, G_BOOT, G_SKIN = "#d0453c", "#a8322c", "#f4f0e6", "#4a7cc0", "#3a2a1e", "#7a4e2c", "#f2c09a"


def eye(x, y, r=4.5):
    add(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{INK}"/><circle cx="{x - r * .3:.1f}" cy="{y - r * .35:.1f}" r="{r * .3:.1f}" fill="#ffffff"/>')


def label(x, y, text, size=15):
    add(f'<text x="{x}" y="{y}" font-family="Archivo Black" font-size="{size}" fill="{INK}" text-anchor="middle">{text}</text>')


def shout(x, y, text, col, size=18, rot=-8):
    add(f'<text x="{x}" y="{y}" font-family="Archivo Black" font-size="{size}" fill="{col}" stroke="{INK}" stroke-width="1.2" text-anchor="middle" transform="rotate({rot} {x} {y})">{text}</text>')


# ================================================================ the dog
def dog_asleep(x, y, s=1.0):
    group(x, y, s)
    P("M-60 -6 Q-70 -50 -20 -58 Q30 -64 56 -36 Q66 -16 56 0 Q0 6 -60 -6 Z", DOG)
    P("M-40 -46 Q-10 -60 20 -50 Q0 -40 -30 -36 Z", DOG_PATCH, 0)
    P("M-58 -8 Q-80 -10 -84 -26 Q-78 -34 -66 -24 Q-60 -16 -52 -16 Z", DOG)           # tail, curled round
    # collar, at the neck, behind the head
    P("M4 -40 Q14 -30 18 -14 L10 -12 Q6 -26 -4 -34 Z", COLLAR, 3)
    ell(12, -16, 4, 4, GOLD, 2.5)
    # paws out in front, then the head resting on them
    P("M28 0 Q24 -12 38 -12 Q50 -12 50 0 Z", DOG_PATCH)
    P("M52 0 Q48 -12 62 -12 Q74 -12 74 0 Z", DOG_PATCH)
    line("M36 0 v-6 M42 0 v-6 M60 0 v-6 M66 0 v-6", 2.5)
    P("M12 -14 Q6 -48 36 -54 Q66 -56 76 -32 Q82 -10 58 -8 Q32 -4 12 -14 Z", DOG)
    P("M30 -54 Q14 -60 10 -40 Q14 -24 24 -28 Z", DOG_SH)
    P("M54 -34 Q66 -40 78 -30 Q82 -18 70 -14 Q56 -16 54 -34 Z", DOG_PATCH)
    ell(78, -30, 5, 4, NOSE, 3)
    line("M40 -36 q6 5 12 0", 4)
    line("M64 -18 q4 3 8 0", 3)
    for i, (zx, zy, zs) in enumerate(((78, -66, 18), (96, -86, 14), (110, -102, 10))):
        add(f'<text x="{zx}" y="{zy}" font-family="Archivo Black" font-size="{zs}" fill="#8a94b8">z</text>')
    end()


def dog_chase(x, y, s=1.0):
    group(x, y, s)
    for yy, ln in ((-70, 40), (-54, 56), (-38, 36)):
        line(f"M-110 {yy} h{ln}", 4, "#9fd8ff")
    tube([(-34, -40), (-60, -20), (-74, -4)], 14, DOG_SH)                                  # back legs, kicking back
    tube([(-24, -40), (-44, -14), (-50, -2)], 14, DOG)
    P("M-58 -50 Q-60 -86 -10 -84 Q36 -84 48 -64 Q56 -40 30 -34 Q-20 -28 -58 -50 Z", DOG)
    P("M-30 -78 Q0 -90 26 -78 Q4 -70 -24 -68 Z", DOG_PATCH, 0)
    P("M-56 -64 Q-84 -80 -90 -96 Q-80 -100 -72 -86 Q-64 -74 -52 -70 Z", DOG)              # tail up
    tube([(30, -46), (52, -28), (66, -6)], 14, DOG_SH)                                     # front legs, reaching
    tube([(20, -44), (46, -34), (74, -30)], 14, DOG)
    # head: snarling
    P("M28 -72 Q30 -110 64 -112 Q98 -112 104 -84 Q110 -58 82 -52 Q46 -46 28 -72 Z", DOG)
    P("M44 -104 Q28 -120 14 -112 Q22 -96 36 -92 Z", DOG_SH)                                # ear flying back
    P("M80 -88 Q100 -96 114 -86 Q122 -76 112 -66 Q96 -60 80 -66 Z", DOG_PATCH)
    ell(116, -84, 6, 5, NOSE, 3)
    P("M84 -68 Q100 -62 116 -66 Q114 -46 98 -46 Q84 -48 84 -68 Z", "#5a1f2c")              # open jaws
    P("M86 -67 l4 7 l4 -6 l4 6 l4 -6 l4 6 l4 -6 l4 5 l2 -5 Z", MILK, 2)
    P("M96 -50 q6 10 14 6 q-2 -8 -8 -8 Z", "#d86a7a", 2.5)
    eye(70, -92, 5)
    line("M58 -104 L80 -96", 5)
    P("M30 -80 Q50 -70 72 -70 L70 -62 Q48 -62 30 -72 Z", COLLAR, 3)
    for k in range(4):
        P(f"M{36 + k * 9} -72 l3 -7 l3 7 Z", "#e8e8f0", 2)
    shout(140, -122, "WOOF!", COLLAR, 22)
    end()


# ================================================================ the cat
def cat_sit(x, y, s=1.0):
    """Sat on a fence post, smug."""
    group(x, y, s)
    P("M-30 0 h60 v-14 h-60 Z", "#d8ceb6")                                                 # post top
    P("M-30 -14 Q-36 -60 -10 -70 Q20 -74 30 -50 Q36 -26 30 -14 Z", CAT)
    P("M-4 -60 Q12 -64 18 -40 Q14 -24 0 -22 Q-8 -36 -4 -60 Z", CAT_HI, 0)
    P("M28 -18 Q60 -16 62 -50 Q64 -70 50 -76 Q44 -66 52 -52 Q50 -30 26 -30 Z", CAT)       # tail curling up
    # head
    P("M-34 -80 Q-40 -116 -8 -118 Q28 -120 30 -88 Q30 -62 -2 -62 Q-30 -62 -34 -80 Z", CAT)
    P("M-32 -100 L-36 -134 L-12 -114 Z", CAT)                                              # ears; one torn
    P("M8 -116 L22 -134 L26 -122 L22 -120 L28 -100 Z", CAT)
    P("M-28 -106 L-30 -124 L-18 -112 Z", "#d86a7a", 0)
    # half-shut eyes: smug
    P("M-24 -94 q8 -6 16 0 q-8 6 -16 0 Z", EYE, 3)
    P("M2 -94 q8 -6 16 0 q-8 6 -16 0 Z", EYE, 3)
    line("M-26 -98 h20 M0 -98 h20", 4)
    add(f'<circle cx="-15" cy="-93" r="2" fill="{INK}"/><circle cx="11" cy="-93" r="2" fill="{INK}"/>')
    P("M-6 -84 l4 4 l4 -4 Z", "#d86a7a", 2.5)
    line("M-2 -80 q-6 6 -10 2 M-2 -80 q6 6 10 2", 3)
    line("M-14 -82 L-44 -86 M-14 -78 L-42 -74 M10 -82 L38 -88 M10 -78 L38 -76", 2, "#c8c4d4")
    end()


def cat_scratch(x, y, s=1.0):
    group(x, y, s)
    # arched back, fur on end
    P("M-60 0 Q-66 -40 -44 -70 Q-10 -110 26 -80 Q44 -60 48 -30 L50 0 L36 0 L32 -28 Q0 -40 -36 -24 L-42 0 Z", CAT)
    for k in range(9):
        a = math.radians(200 + k * 17)
        x0, y0 = -8 + 46 * math.cos(a), -40 + 42 * math.sin(a)
        P(f"M{x0:.1f} {y0:.1f} l{8 * math.cos(a - .4):.1f} {8 * math.sin(a - .4):.1f} l{6 * math.cos(a + .6):.1f} {6 * math.sin(a + .6):.1f} Z", CAT, 3)
    P("M-56 -40 Q-86 -60 -80 -104 Q-74 -112 -68 -100 Q-74 -66 -50 -54 Z", CAT)            # tail, bushed up
    for k in range(5):
        line(f"M{-76 + k * 3} {-100 + k * 10} l-8 -2", 3)
    # head, hissing
    P("M30 -66 Q24 -104 56 -108 Q90 -110 92 -78 Q92 -52 62 -52 Q36 -52 30 -66 Z", CAT)
    P("M32 -92 L24 -122 L50 -104 Z", CAT); P("M70 -106 L86 -126 L90 -94 Z", CAT)
    P("M42 -88 l14 4 l-14 6 Z", EYE, 3); P("M84 -88 l-14 4 l14 6 Z", EYE, 3)
    line("M40 -96 L58 -88 M86 -96 L68 -88", 4)
    P("M52 -72 Q64 -80 76 -72 Q74 -56 64 -56 Q54 -56 52 -72 Z", "#5a1f2c")
    P("M55 -72 l3 8 l3 -8 Z M68 -72 l3 8 l3 -8 Z", MILK, 2)
    # the swipe
    tube([(80, -62), (108, -70), (132, -86)], 16, CAT)
    for k in range(4):
        line(f"M{132 + k * 3} {-92 + k * 4} l10 -6", 3.5)
    for k in range(3):
        line(f"M{150 + k * 12} -120 L{126 + k * 12} -60", 5, "#d0453c")
    shout(176, -128, "HSSS!", CAT_HI, 20)
    end()


# ================================================================ the crow
def bottle(x, y, s=1.0, foil=CAP_FOIL, pecked=False):
    group(x, y, s)
    P("M-10 0 V-30 Q-10 -38 -5 -42 V-50 H5 V-42 Q10 -38 10 -30 V0 Z", MILK)
    line("M-4 -36 V-6", 3, "#e6eef4")
    if pecked:
        P("M-6 -56 Q0 -60 6 -56 L4 -50 H-4 Z", foil, 3)
        line("M-2 -56 l2 4 l2 -4", 2)
    else:
        P("M-6 -55 h12 v6 h-12 Z", foil, 3)
    end()


def crow_perch(x, y, s=1.0):
    """Pecking the top off a bottle on the step."""
    group(x, y, s)
    bottle(0, 0, 1.6, pecked=True)
    group(-4, -82)
    line("M-6 0 l-4 10 M4 0 l4 10", 4, BEAK)
    P("M-34 -10 Q-40 -46 -8 -54 Q28 -60 34 -30 Q36 -8 14 -4 Q-20 2 -34 -10 Z", CROW)
    P("M-30 -16 Q-34 -40 -8 -46 Q-20 -30 -20 -12 Z", CROW_HI, 0)
    P("M-34 -18 L-62 -6 L-58 -22 L-38 -28 Z", CROW_SH)
    P("M10 -40 Q12 -68 34 -70 Q56 -70 58 -50 Q58 -36 40 -34 Q20 -32 10 -40 Z", CROW)
    P("M54 -56 L82 -48 L56 -42 Z", BEAK)
    P("M78 -52 q8 -2 10 4 q-4 4 -10 0 Z", CAP_FOIL, 2.5)                                   # the foil top in its beak
    eye(40, -54, 5)
    line("M30 -64 L48 -58", 4)
    end()
    end()


def crow_swoop(x, y, s=1.0):
    group(x, y, s, rot=18)
    for yy in (-30, -10, 10):
        line(f"M-120 {yy} h46", 4, "#9fd8ff")
    P("M-20 -4 Q-60 -70 -10 -90 Q-30 -50 4 -16 Z", CROW_SH)                                # far wing
    P("M-44 0 Q-40 -26 -4 -24 Q36 -22 50 0 Q30 18 -4 18 Q-36 18 -44 0 Z", CROW)
    P("M-44 0 L-78 -10 L-72 6 L-80 16 L-44 10 Z", CROW_SH)
    P("M30 -14 Q34 -40 56 -40 Q78 -38 78 -18 Q76 -2 56 -2 Q38 -2 30 -14 Z", CROW)
    P("M74 -26 L104 -16 L74 -8 Z", BEAK)
    eye(56, -22, 5)
    line("M44 -34 L66 -26", 5)
    P("M-10 0 Q-60 70 -4 90 Q-10 46 20 10 Z", CROW)                                        # near wing, flung down
    for k in range(4):
        line(f"M{-14 + k * 6} {40 + k * 10} l-10 6", 3, CROW_HI)
    line("M10 16 l6 20 l-6 4 M10 36 l10 2 M20 14 l8 18 l-4 6 M28 32 l8 0", 4, BEAK)        # talons out
    end()
    shout(x + 120 * s, y - 70 * s, "CAW!", "#8a94b8", 22 * s, -14)


# ================================================================ the kid
def kid_body(arm_back=None):
    colin.SKIN = KSKIN
    tube([(-10, -60), (-12, -30)], 14, KSKIN)
    tube([(10, -60), (14, -30)], 14, KSKIN)
    P("M-18 -14 Q-20 -22 -12 -24 H0 Q8 -16 10 -8 Q12 0 4 0 H-22 Q-24 -8 -18 -14 Z", "#ffffff")
    P("M8 -14 Q6 -22 14 -24 H26 Q34 -16 36 -8 Q38 0 30 0 H6 Q4 -8 8 -14 Z", "#ffffff")
    line("M-22 -4 H8 M6 -4 H36", 3.5, JUMPER)
    P("M-14 -42 h8 v6 h-8 Z", "#f4d9a0", 2.5)                                              # a plaster on his knee
    P("M-24 -84 Q0 -90 24 -84 L22 -56 Q0 -50 -22 -56 Z", SHORTS)
    P("M-28 -134 Q0 -146 28 -134 L30 -84 Q0 -78 -30 -84 Z", JUMPER)
    for yy in (-122, -108, -94):
        line(f"M-29 {yy} Q0 {yy - 6} 29 {yy}", 6, JUMPER2)


def kid_head(mood="grin"):
    ell(-36, 2, 8, 11, KSKIN); ell(36, 2, 8, 11, KSKIN)
    P("M-36 -6 C-36 -40 -18 -48 0 -48 C18 -48 36 -40 36 -6 V4 C36 28 18 40 0 40 C-18 40 -36 28 -36 4 Z", KSKIN)
    P("M-38 -10 Q-46 -52 -10 -58 Q-2 -70 8 -58 Q16 -70 22 -56 Q46 -50 40 -10 Q30 -30 12 -32 Q-14 -24 -38 -10 Z", GINGER)
    for fx, fy in ((-20, 8), (-14, 12), (-24, 14), (16, 8), (22, 12), (12, 14)):
        add(f'<circle cx="{fx}" cy="{fy}" r="1.8" fill="{FRECK}"/>')
    eye(-14, -4, 4.5); eye(14, -4, 4.5)
    if mood == "aim":
        line("M-24 -16 L-6 -10 M6 -10 L24 -18", 4)
        line("M-6 24 q6 4 12 -2", 3.5)
    else:
        line("M-24 -14 q8 -6 16 -2 M8 -16 q8 -4 16 2", 4)
        P("M-16 18 Q0 34 18 16 Q14 30 0 32 Q-12 30 -16 18 Z", "#5a1f2c")
        P("M-14 19 Q0 28 16 17 L15 21 Q0 30 -13 22 Z", MILK, 2.5)
        line("M0 22 v5", 3, "#5a1f2c")                                                     # the gap in his teeth
    line("M2 2 q6 6 0 9", 3.5)


def kid_throw(x, y, s=1.0):
    """Winding up to lob an egg."""
    group(x, y, s)
    kid_body()
    tube([(-24, -126), (-42, -108), (-56, -96)], 14, JUMPER)                               # front arm, aiming
    colin.hand(-60, -92, ang=60, s=.8)
    tube([(24, -126), (56, -140), (66, -176)], 14, JUMPER)                                 # throwing arm, back and up
    group(0, -180)
    kid_head("grin")
    end()
    ell(68, -206, 10, 13, "#fbf6ea")                                                       # the egg
    colin.hand(66, -188, ang=180, s=.8)
    line("M86 -224 q14 -6 24 4", 4, "#9fd8ff"); line("M90 -210 q12 -2 18 8", 4, "#9fd8ff")
    shout(-64, -232, "HEH HEH!", JUMPER, 16)
    end()


def kid_catapult(x, y, s=1.0):
    group(x, y, s)
    kid_body()
    tube([(24, -126), (46, -120), (70, -122)], 14, JUMPER)
    colin.hand(76, -122, ang=-90, s=.8)
    line("M78 -112 v30", 8, "#8a5a30"); line("M78 -112 L68 -136 M78 -112 L90 -134", 7, "#8a5a30")
    line("M68 -136 L30 -120 L90 -134", 3, "#c84a3e")
    tube([(-24, -126), (-4, -120), (24, -118)], 14, JUMPER)
    colin.hand(28, -118, ang=-90, fist=True, s=.8)
    ell(30, -122, 5, 5, "#7a7468", 3)                                                      # a pebble... or a sprout
    group(-2, -180, rot=-6)
    kid_head("aim")
    end()
    end()


# ================================================================ the gnome
def gnome_body():
    colin.SKIN = G_SKIN
    P("M-26 0 Q-28 -12 -14 -14 H-2 V0 Z", G_BOOT); P("M2 0 V-14 H14 Q28 -12 26 0 Z", G_BOOT)
    P("M-28 -14 Q-32 -56 -20 -70 Q0 -78 20 -70 Q32 -56 28 -14 Z", G_COAT)
    P("M-28 -40 h56 v9 h-56 Z", G_BELT, 3); P("M-6 -42 h12 v13 h-12 Z", GOLD, 3)


def gnome_head(mood="smug"):
    ell(-22, -2, 5, 8, G_SKIN); ell(22, -2, 5, 8, G_SKIN)
    P("M-22 -8 Q-22 -30 0 -30 Q22 -30 22 -8 Q22 8 0 8 Q-22 8 -22 -8 Z", G_SKIN)
    P("M-24 -6 Q-30 36 0 46 Q30 36 24 -6 Q14 4 0 2 Q-14 4 -24 -6 Z", BEARD)                # beard
    P("M-12 2 Q0 -4 12 2 Q6 8 0 6 Q-6 8 -12 2 Z", BEARD, 3)                                # moustache
    ell(0, -6, 6, 5, "#e8907a", 3)
    if mood == "watch":
        eye(-10, -14, 4); line("M4 -14 h10", 4)
        line("M-18 -22 L-4 -20 M4 -18 L18 -24", 4)
    else:
        line("M-16 -14 q6 -4 12 0 M4 -14 q6 -4 12 0", 4)
        line("M-18 -22 q8 -4 14 0 M4 -22 q8 -4 14 0", 3.5)
    P("M-26 -24 Q-28 -36 0 -38 Q28 -36 26 -24 Q30 -60 10 -86 Q4 -94 -2 -84 Q-24 -60 -26 -24 Z", G_HAT)
    P("M-26 -24 Q0 -34 26 -24 L24 -18 Q0 -28 -24 -18 Z", G_HAT_SH, 3)


def gnome_fish(x, y, s=1.0):
    group(x, y, s)
    gnome_body()
    tube([(18, -60), (34, -52)], 10, G_COAT)
    colin.hand(38, -50, ang=-90, fist=True, s=.6)
    line("M36 -52 L84 -110", 4, "#8a5a30")
    line("M84 -110 Q92 -60 88 -10", 1.5, "#8a94b8")
    tube([(-18, -60), (-30, -46)], 10, G_COAT)
    colin.hand(-32, -42, s=.6)
    group(0, -82)
    gnome_head("smug")
    end()
    end()


def gnome_watch(x, y, s=1.0):
    """When you look away, he's turned to watch you. Holding a sign."""
    group(x, y, s)
    gnome_body()
    line("M-44 -70 V-30", 4, "#8a5a30")
    P("M-80 -104 h72 v38 h-72 Z", "#fbf6ea")
    add('<text x="-44" y="-89" font-family="Archivo Black" font-size="12" fill="#d0453c" text-anchor="middle">NO MILK</text>')
    add('<text x="-44" y="-74" font-family="Archivo Black" font-size="12" fill="#29283b" text-anchor="middle">THANKS</text>')
    tube([(-18, -60), (-36, -46)], 10, G_COAT)
    colin.hand(-42, -44, fist=True, s=.6)
    tube([(18, -60), (6, -50)], 10, G_COAT)
    colin.hand(0, -54, fist=True, s=.6)
    group(4, -82, rot=10)
    gnome_head("watch")
    end()
    for k, (sx, sy) in enumerate(((44, -120), (54, -104))):
        line(f"M{sx} {sy} l10 -4", 3, "#8a94b8")
    end()


# ================================================================ the sheet
def sheet():
    add('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1600 1060" width="1600" height="1060">')
    add('<rect width="1600" height="1060" fill="#f1ece0"/>')
    for x in range(0, 1600, 40):
        add(f'<line x1="{x}" y1="0" x2="{x}" y2="1060" stroke="#e2dccc" stroke-width="1"/>')
    for y in range(0, 1060, 40):
        add(f'<line x1="0" y1="{y}" x2="1600" y2="{y}" stroke="#e2dccc" stroke-width="1"/>')
    add('<rect x="0" y="0" width="1600" height="74" fill="#29283b"/>')
    add('<text x="40" y="50" font-family="Archivo Black" font-size="34" fill="#d0453c">THE HAZARDS</text>')
    add('<text x="318" y="50" font-family="Archivo Black" font-size="20" fill="#f7f2e7">THE DOORSTEP RUN  ·  JETMOBILE CHARACTER SHEET  ·  DRAFT 1</text>')
    add('<text x="1560" y="48" font-family="Courier New, monospace" font-weight="bold" font-size="16" fill="#8ec2e2" text-anchor="end">IN THE STYLE OF NIBBLE</text>')
    cols = [("THE DOG", "Asleep until you're slow. Then it", "comes for your ankles."),
            ("THE CAT", "Sits on a post looking smug.", "Get close and it scratches."),
            ("THE CROW", "Pecks the tops off the bottles.", "Swoops at you from above."),
            ("THE KID", "Lobs eggs over the hedge.", "Has a catapult and no fear."),
            ("THE GNOME", "Just in the way. Always smug.", "Look away and he's moved.")]
    for i, (name, n1, n2) in enumerate(cols):
        cx = 160 + i * 320
        add(f'<rect x="{cx - 150}" y="96" width="300" height="940" rx="18" fill="#e8e0cf" opacity="0.6"/>')
        label(cx, 132, name, 22)
        add(f'<text x="{cx}" y="1000" font-family="Courier New, monospace" font-weight="bold" font-size="14" fill="{INK}" text-anchor="middle">{n1}</text>')
        add(f'<text x="{cx}" y="1020" font-family="Courier New, monospace" font-weight="bold" font-size="14" fill="{INK}" text-anchor="middle">{n2}</text>')
        add(f'<line x1="{cx - 120}" y1="560" x2="{cx + 120}" y2="560" stroke="#cfc4ac" stroke-width="2" stroke-dasharray="6 6"/>')
    for cx, y in ((160, 470), (480, 470), (800, 470), (1120, 470), (1440, 470)):
        add(f'<ellipse cx="{cx}" cy="{y}" rx="90" ry="9" fill="{INK}" opacity="0.12"/>')
    for cx, y in ((160, 900), (480, 900), (800, 900), (1120, 900), (1440, 900)):
        add(f'<ellipse cx="{cx}" cy="{y}" rx="90" ry="9" fill="{INK}" opacity="0.12"/>')
    dog_asleep(150, 470, 1.25); label(160, 520, "ASLEEP")
    dog_chase(130, 900, 1.05); label(160, 950, "CHASING")
    cat_sit(480, 470, 1.6); label(480, 520, "SMUG")
    cat_scratch(450, 900, 1.15); label(480, 950, "SCRATCH!")
    crow_perch(790, 470, 1.4); label(800, 520, "PECKING")
    crow_swoop(770, 820, 1.05); label(800, 950, "SWOOP!")
    kid_catapult(1100, 470, 1.25); label(1120, 520, "TAKING AIM")
    kid_throw(1130, 900, 1.25); label(1120, 950, "EGG INCOMING")
    gnome_fish(1430, 470, 1.9); label(1440, 520, "INNOCENT")
    gnome_watch(1450, 900, 1.9); label(1440, 950, "...WATCHING")
    add('</svg>')


if __name__ == "__main__":
    sheet()
    open("hazards-sheet.svg", "w").write("\n".join(out))
