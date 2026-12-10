#!/usr/bin/env python3
"""The Jetmobile: Dave's milk float with a jet engine on the back. Sheet in the cast's style."""
import math
from characters import INK, W, add, out, P, line, tube, ell, group, end, GOLD
import characters as colin

CREAM, CREAM_SH = "#f7f2e7", "#ddd3c0"
RED, RED_SH = "#d0453c", "#a8322c"
CHASSIS, CHASSIS_SH = "#3a3848", "#2a2836"
TEAL, TEAL_SH, TEAL_HI = "#3f7f96", "#2f6074", "#5a9cb2"
CHROME, CHROME_MID, CHROME_DK = "#eef0f6", "#b4bacb", "#6e7590"
GLASS, GLASS_HI = "#2a3a50", "#8ec2e2"
AMBER, FLAME1, FLAME2, FLAME3 = "#ffb33a", "#fff3b0", "#ffb040", "#f0503a"
TYRE = "#22202e"


def wheel(x, y, r=26, blur=False):
    if blur:
        ell(x, y, r * 1.25, r, TYRE)
        for k in range(3):
            line(f"M{x - r * .9} {y - 10 + k * 10} h{r * 1.8}", 3, "#55536a")
        ell(x, y, r * .45, r * .45, CHROME_MID, 3.5)
        return
    ell(x, y, r, r, TYRE)
    ell(x, y, r * .55, r * .55, CHROME_MID, 3.5)
    ell(x - r * .12, y - r * .12, r * .22, r * .18, CHROME, 0)
    ell(x, y, r * .18, r * .18, CHROME_DK, 2.5)


def bottle(x, y, s=1.0, rot=0, gold=False):
    group(x, y, s, rot=rot)
    P("M-7 0 V-20 Q-7 -26 -3 -28 V-34 H3 V-28 Q7 -26 7 -20 V0 Z", "#ffffff", 3)
    P("M-4 -38 h8 v5 h-8 Z", GOLD if gold else "#c8ccd4", 2.5)
    end()


def crate(x, y, golds=()):
    """A crate of four bottles on the bed; (x, y) is its bottom-left."""
    for i in range(4):
        bottle(x + 9 + i * 11, y - 26, .8, gold=i in golds)
    P(f"M{x} {y} h50 v-30 h-50 Z", TEAL)
    P(f"M{x} {y - 30} h50 v8 h-50 Z", TEAL_HI, 3.5)
    line(f"M{x + 17} {y - 22} v22 M{x + 33} {y - 22} v22", 3)
    P(f"M{x + 12} {y - 15} h26 v6 h-26 Z", TEAL_SH, 2.5)


def flame(x, y, length=80, h=26, rot=0):
    group(x, y, 1, rot=rot)
    P(f"M0 {-h / 2} Q{-length * .5} {-h * .9} {-length} 0 Q{-length * .5} {h * .9} 0 {h / 2} Z", FLAME3, 4)
    P(f"M0 {-h * .36} Q{-length * .4} {-h * .6} {-length * .72} 0 Q{-length * .4} {h * .6} 0 {h * .36} Z", FLAME2, 0)
    P(f"M0 {-h * .2} Q{-length * .25} {-h * .3} {-length * .42} 0 Q{-length * .25} {h * .3} 0 {h * .2} Z", FLAME1, 0)
    end()


def side(x, y, s=1.0, mood="smug", boost=False, flame_len=50, crash=False, driver=True):
    """Facing right; (x, y) is the ground under the middle."""
    group(x, y, s)
    if boost or flame_len:
        flame(-214, -86, 220 if boost else flame_len, 44 if boost else 26)
    # the turbine on its bracket
    P("M-140 -60 h30 v14 h-30 Z", CHASSIS_SH, 4)
    P("M-200 -96 L-210 -124 L-176 -108 Z", RED)                                           # fins
    P("M-200 -76 L-210 -48 L-176 -64 Z", RED_SH)
    P("M-206 -106 Q-212 -86 -206 -66 H-128 Q-120 -86 -128 -106 Z", CHROME_MID)
    P("M-200 -102 H-134 V-96 H-200 Z", CHROME, 0)
    for xx in (-184, -164, -146):
        P(f"M{xx} -106 h6 v40 h-6 Z", AMBER, 3)
    ell(-210, -86, 9, 22, "#2a1a10", 4)
    ell(-210, -86, 5, 14, AMBER, 0)
    # chassis and bed
    P("M-136 -50 H124 Q132 -50 132 -42 V-34 Q132 -28 124 -28 H-136 Q-142 -28 -142 -34 V-44 Q-142 -50 -136 -50 Z", CHASSIS)
    for xx in range(-126, 120, 18):
        ell(xx, -39, 2.5, 2.5, CHROME_MID, 1.5)
    P("M-136 -70 H34 V-50 H-136 Z", CREAM)
    line("M-136 -60 H34", 6, RED)
    crate(-130, -70, golds=(2,))
    crate(-76, -70)
    crate(-22, -70, golds=(0,))
    P("M-140 -70 h6 v-26 h-6 Z", CREAM_SH, 3.5)
    # the cab
    P("M30 -50 V-138 Q30 -152 46 -152 H96 Q126 -152 134 -122 L140 -66 Q142 -50 126 -50 Z", CREAM)
    P("M112 -150 Q128 -146 134 -122 L140 -66 Q142 -50 126 -50 H118 Q128 -90 112 -150 Z", CREAM_SH, 0)
    P("M34 -152 H104 Q124 -152 130 -138 H34 Q34 -148 34 -152 Z", RED)
    P("M48 -138 H110 Q120 -138 122 -126 L124 -102 H48 Z", GLASS)
    line("M58 -132 l22 -2 M60 -124 l14 -1", 3, GLASS_HI)
    # Colin, at the wheel
    if driver:
        group(94, -114, .34)
        colin.head("side", mood)
        end()
    P("M48 -138 H110 Q120 -138 122 -126 L124 -102 H48 Z", "none")
    line("M30 -86 H140", 7, RED)
    line("M30 -86 H140", 3, RED_SH)
    line("M78 -98 V-54", 3.5)
    add('<text x="56" y="-62" font-family="Archivo Black" font-size="14" fill="#d0453c">J-1</text>')
    P("M134 -100 Q148 -100 148 -88 Q148 -76 136 -76 Z", "#fff6c8", 3.5)                   # headlamp
    P("M132 -60 H150 Q154 -60 154 -54 V-46 Q154 -42 150 -42 H132 Z", CHROME_MID)          # bumper
    P("M84 -160 Q84 -172 94 -172 Q104 -172 104 -160 Z", AMBER, 3.5)                        # beacon
    line("M88 -168 l4 -2", 2.5, "#fff3c0")
    # wheels
    for wx in (-96, 92):
        P(f"M{wx - 34} -50 Q{wx} -84 {wx + 34} -50 Z", CHASSIS_SH, 4)
        wheel(wx, -26, 26, blur=boost)
    end()


def front(x, y, s=1.0):
    group(x, y, s)
    for sgn in (-1, 1):
        P(f"M{sgn * 70} -30 h{sgn * 14} v-40 h{-sgn * 14} Z", TYRE)
    # crates showing either side, behind
    P("M-78 -110 h156 v32 h-156 Z", TEAL_SH)
    for bx in (-66, -52, 52, 66):
        bottle(bx, -108, .8)
    P("M-74 -50 V-150 Q-74 -164 -56 -164 H56 Q74 -164 74 -150 V-50 Z", CREAM)
    P("M50 -164 Q74 -164 74 -150 V-50 H58 Z", CREAM_SH, 0)
    P("M-74 -164 H74 V-150 H-74 Z", RED)
    P("M-62 -146 H62 Q66 -146 66 -140 V-104 H-66 V-140 Q-66 -146 -62 -146 Z", GLASS)
    group(-24, -116, .5)
    colin.head("front", "smug")
    end()
    P("M-62 -146 H62 Q66 -146 66 -140 V-104 H-66 V-140 Q-66 -146 -62 -146 Z", GLASS, 0, 'opacity="0.35"')
    line("M-50 -136 l26 -4 M-48 -126 l16 -2", 3, GLASS_HI)
    line("M-74 -94 H74", 7, RED)
    P("M-30 -88 H30 V-58 H-30 Z", CHROME_MID)
    for xx in range(-22, 26, 8):
        line(f"M{xx} -84 V-62", 2.5, CHROME_DK)
    for sgn in (-1, 1):
        ell(sgn * 52, -74, 13, 13, CHROME_MID, 4)
        ell(sgn * 52, -74, 8, 8, "#fff6c8", 0)
        P(f"M{sgn * 74} -142 l{sgn * 16} -6 v14 l{-sgn * 16} 2 Z", CHROME_MID, 3.5)       # mirrors
    P("M-82 -52 H82 Q86 -52 86 -46 V-38 Q86 -34 82 -34 H-82 Q-86 -34 -86 -38 V-46 Q-86 -52 -82 -52 Z", CHROME_MID)
    P("M-22 -50 h44 v14 h-44 Z", "#f0e6c8", 3)
    add('<text x="0" y="-38.5" font-family="Archivo Black" font-size="11" fill="#29283b" text-anchor="middle">JET 1</text>')
    P("M-10 -172 Q-10 -184 0 -184 Q10 -184 10 -172 Z", AMBER, 3.5)
    end()


def back(x, y, s=1.0):
    group(x, y, s)
    for sgn in (-1, 1):
        P(f"M{sgn * 70} -30 h{sgn * 14} v-40 h{-sgn * 14} Z", TYRE)
    P("M-74 -170 H74 V-146 H-74 Z", RED)                                                   # cab roof, behind
    P("M-70 -146 H70 V-104 H-70 Z", TEAL)
    for i, bx in enumerate((-56, -40, -24, -8, 8, 24, 40, 56)):
        bottle(bx, -138, .8, gold=i == 5)
    P("M-80 -104 H80 V-76 H-80 Z", CREAM)
    line("M-80 -90 H80", 6, RED)
    for sgn in (-1, 1):
        P(f"M{sgn * 64} -102 h{sgn * 12} v12 h{-sgn * 12} Z", "#ff5a4a", 3)
    # the turbine, head on
    P("M-4 -112 L-58 -150 L-40 -112 Z", RED); P("M4 -112 L58 -150 L40 -112 Z", RED)
    ell(0, -90, 44, 44, CHROME_MID)
    ell(0, -90, 34, 34, "#2a1a10", 4)
    ell(0, -90, 24, 24, AMBER, 0)
    ell(0, -90, 12, 12, FLAME1, 0)
    for k in range(8):
        a = math.radians(k * 45)
        line(f"M{24 * math.cos(a):.1f} {-90 + 24 * math.sin(a):.1f} L{34 * math.cos(a):.1f} {-90 + 34 * math.sin(a):.1f}", 3)
    P("M-84 -52 H84 V-34 H-84 Z", CHROME_MID)
    P("M-80 -50 h76 v14 h-76 Z", "#f4c34e", 2.5)
    add('<text x="-42" y="-39.5" font-family="Archivo Black" font-size="8" fill="#29283b" text-anchor="middle">EAT MY DUST</text>')
    P("M10 -50 h44 v14 h-44 Z", "#f0e6c8", 3)
    add('<text x="32" y="-38.5" font-family="Archivo Black" font-size="11" fill="#29283b" text-anchor="middle">JET 1</text>')
    end()


def crash(x, y, s=1.0):
    group(x, y, s)
    for px, py, r in ((-200, -150, 26), (-230, -180, 20), (-170, -190, 16)):
        ell(px, py, r, r * .8, "#9a96a8", 3.5)
    group(0, 0, 1, rot=-18)
    side(0, 0, 1, mood="shock", flame_len=0)
    end()
    # a wheel coming off, bottles everywhere, milk
    group(150, -60, 1, rot=30)
    wheel(0, 0, 24)
    end()
    for bx, by, r, g in ((-40, -230, -40, False), (10, -260, 20, True), (70, -224, 60, False), (-90, -210, -80, False), (120, -190, 100, False)):
        bottle(bx, by, 1.2, rot=r, gold=g)
    for bx, by in ((-60, -250), (40, -280), (96, -250), (-10, -290)):
        P(f"M{bx} {by} q6 -10 12 0 q-6 6 -12 0 Z", "#ffffff", 3)
    P("M-150 -2 Q-160 -14 -130 -16 Q-120 -30 -90 -20 Q-60 -34 -30 -18 Q10 -30 40 -16 Q80 -28 110 -14 Q150 -18 150 -4 Q150 4 120 4 H-130 Q-150 4 -150 -2 Z", "#ffffff", 3.5)
    for dx, dy in ((-110, -40), (-40, -46), (60, -42), (130, -30)):
        ell(dx, dy, 6, 5, "#ffffff", 3)
    for sx, sy in ((-30, -150), (40, -170), (6, -196)):
        P(f"M{sx} {sy} l3 -9 l3 9 l9 3 l-9 3 l-3 9 l-3 -9 l-9 -3 Z", "#f4c34e", 2.5)
    add('<text x="80" y="-300" font-family="Archivo Black" font-size="34" fill="#d0453c" stroke="#29283b" stroke-width="1.5" text-anchor="middle" transform="rotate(-10 80 -300)">KRUNCH!</text>')
    end()


def sheet():
    add('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1600 1060" width="1600" height="1060">')
    add('<rect width="1600" height="1060" fill="#ece6da"/>')
    for x in range(0, 1600, 40):
        add(f'<line x1="{x}" y1="0" x2="{x}" y2="1060" stroke="#ddd6c6" stroke-width="1"/>')
    for y in range(0, 1060, 40):
        add(f'<line x1="0" y1="{y}" x2="1600" y2="{y}" stroke="#ddd6c6" stroke-width="1"/>')
    add('<rect x="0" y="0" width="1600" height="74" fill="#29283b"/>')
    add('<text x="40" y="50" font-family="Archivo Black" font-size="34" fill="#ffb33a">THE JETMOBILE</text>')
    add('<text x="372" y="50" font-family="Archivo Black" font-size="20" fill="#f7f2e7">J-1  ·  JETMOBILE VEHICLE SHEET  ·  DRAFT 1</text>')
    add('<text x="1560" y="48" font-family="Courier New, monospace" font-weight="bold" font-size="16" fill="#8ec2e2" text-anchor="end">IN THE STYLE OF NIBBLE</text>')
    def lab(x, y, t, size=18): add(f'<text x="{x}" y="{y}" font-family="Archivo Black" font-size="{size}" fill="#29283b">{t}</text>')
    lab(40, 112, "SIDE")
    add('<ellipse cx="560" cy="470" rx="330" ry="14" fill="#29283b" opacity="0.12"/>')
    side(590, 470, 1.65)
    lab(1080, 112, "FRONT"); lab(1340, 112, "BACK")
    add('<ellipse cx="1150" cy="440" rx="110" ry="10" fill="#29283b" opacity="0.12"/>')
    front(1150, 440, 1.25)
    add('<ellipse cx="1420" cy="440" rx="110" ry="10" fill="#29283b" opacity="0.12"/>')
    back(1420, 440, 1.25)
    lab(40, 560, "BOOST")
    add('<ellipse cx="420" cy="960" rx="250" ry="12" fill="#29283b" opacity="0.12"/>')
    for yy in (780, 820, 860, 900):
        add(f'<line x1="60" y1="{yy}" x2="{180 + (yy % 70)}" y2="{yy}" stroke="#9fd8ff" stroke-width="5" stroke-linecap="round"/>')
    group(540, 960, 1.2)
    add('<g transform="scale(1.12 0.9)">')
    side(0, 0, 1, mood="shout", boost=True)
    add('</g>')
    end()
    add('<text x="620" y="700" font-family="Archivo Black" font-size="34" fill="#ffb33a" stroke="#29283b" stroke-width="1.5" text-anchor="middle" transform="rotate(-6 620 700)">WHOOOSH!</text>')
    lab(820, 560, "CRASH")
    add('<ellipse cx="1080" cy="960" rx="220" ry="12" fill="#29283b" opacity="0.12"/>')
    crash(1060, 960, 1.05)
    lab(1300, 560, "COLOURS")
    sw = [("#29283b", "INK"), (CREAM, "CREAM"), (RED, "RED"), (TEAL, "CRATES"), (CHROME_MID, "CHROME"), (AMBER, "JET GLOW"), (CHASSIS, "CHASSIS"), (GLASS, "GLASS")]
    for i, (c, n) in enumerate(sw):
        x = 1300 + (i % 2) * 140
        yy = 582 + (i // 2) * 62
        add(f'<rect x="{x}" y="{yy}" width="42" height="42" rx="8" fill="{c}" stroke="#29283b" stroke-width="3"/>')
        add(f'<text x="{x + 50}" y="{yy + 18}" font-family="Courier New, monospace" font-weight="bold" font-size="12" fill="#29283b">{n}</text>')
        add(f'<text x="{x + 50}" y="{yy + 34}" font-family="Courier New, monospace" font-size="12" fill="#6a5a44">{c}</text>')
    notes = ["An old electric float.", "Dave bolted a jet on.", "Three crates of four.", "One gold top.",
             "Boost: stretch it, blur", "the wheels, big flame.", "Crash: tip it, wheel off,", "bottles everywhere."]
    for i, n in enumerate(notes):
        add(f'<text x="{1300 if i % 2 == 0 else 1317}" y="{850 + i * 22}" font-family="Courier New, monospace" font-weight="bold" font-size="14" fill="#29283b">{"· " if i % 2 == 0 else ""}{n}</text>')
    add('</svg>')


if __name__ == "__main__":
    sheet()
    open("jetmobile-sheet.svg", "w").write("\n".join(out))
