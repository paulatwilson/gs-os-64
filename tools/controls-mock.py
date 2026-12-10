#!/usr/bin/env python3
"""Mock: the controls GS/OS 64 hasn't got yet, drawn in Keycap.
Writes one SVG, for svgpng (Ink) to draw with the real fonts."""
import math, sys

ACC = sys.argv[2] if len(sys.argv) > 2 else "#35B8F0"
WIN, KEY, HOV, DOWN = "#2C2C38", "#454B5E", "#4F566A", "#5E6680"
WELL, WEDGE, THUMB, TEXT, ONACC = "#1F2029", "#16171D", "#6B7183", "#E6E8EC", "#14161A"
DIM = "#9A9EAE"
W, H = 590, 384
o = []


def add(s):
    o.append(s)


def text(x, y, s, fill=TEXT, size=12, anchor="start"):
    add(f'<text x="{x}" y="{y}" font-family="Ada.64" font-size="{size}" fill="{fill}" text-anchor="{anchor}">{s}</text>')


def cap(x, y, s):
    text(x, y, s, DIM, 10)


def key(x, y, w, h, fill=KEY, rx=5):
    add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}"/>')
    add(f'<rect x="{x+.25}" y="{y+.25}" width="{w-.5}" height="{h-.5}" rx="{rx-.25}" fill="none" stroke="#FFFFFF" stroke-opacity="0.09" stroke-width="0.5"/>')


def well(x, y, w, h, rx=5):
    add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{WELL}"/>')
    add(f'<rect x="{x+rx-1}" y="{y}" width="{w-2*rx+2}" height="1" fill="{WEDGE}"/>')
    add(f'<rect x="{x+.25}" y="{y+.25}" width="{w-.5}" height="{h-.5}" rx="{rx-.25}" fill="none" stroke="#FFFFFF" stroke-opacity="0.10" stroke-width="0.5"/>')


def tri(cx, cy, way, fill=None, s=1.0):
    """The solid GS/OS triangle, 7 by 4, pointing down, up, left or right."""
    a, b = 3.5 * s, 2 * s
    d = {"down": f"M{cx-a} {cy-b}h{2*a}l{-a} {2*b}z", "up": f"M{cx-a} {cy+b}h{2*a}l{-a} {-2*b}z",
         "right": f"M{cx-b} {cy-a}v{2*a}l{2*b} {-a}z", "left": f"M{cx+b} {cy-a}v{2*a}l{-2*b} {-a}z"}[way]
    add(f'<path d="{d}" fill="{fill or ACC}"/>')


def stepper(x, y, pressed=None):
    key(x, y, 16, 20)
    if pressed == "up":
        add(f'<path d="M{x} {y+10}V{y+5}a5 5 0 0 1 5-5h6a5 5 0 0 1 5 5V{y+10}z" fill="{DOWN}"/>')
    add(f'<rect x="{x+2}" y="{y+9.75}" width="12" height=".5" fill="#FFFFFF" fill-opacity="0.14"/>')
    tri(x + 8, y + 5.5, "up", s=.85)
    tri(x + 8, y + 14.5, "down", s=.85)


add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">')
add(f'<rect width="{W}" height="{H}" fill="{WIN}"/>')

# ---- Slider ----
X = 20
cap(X, 22, "Slider")
well(X, 34, 170, 8, 4)
add(f'<rect x="{X+2}" y="36" width="104" height="4" rx="2" fill="{ACC}"/>')
add(f'<rect x="{X+100}" y="29" width="12" height="18" rx="4.5" fill="{TEXT}"/>')
text(X + 180, 43, "62")
# with stops
well(X, 62, 170, 8, 4)
for i in range(5):
    add(f'<circle cx="{X+6+i*39.5}" cy="77" r="1.25" fill="{THUMB}"/>')
add(f'<rect x="{X+2}" y="64" width="80" height="4" rx="2" fill="{ACC}"/>')
add(f'<rect x="{X+79}" y="57" width="12" height="18" rx="4.5" fill="{TEXT}"/>')
text(X + 180, 71, "Mid")

# ---- Stepper ----
cap(X, 104, "Stepper")
well(X, 112, 44, 20)
text(X + 8, 126, "12")
stepper(X + 48, 112)
well(X + 76, 112, 28, 20)
text(X + 84, 126, "9")
stepper(X + 108, 112, "up")

# ---- Date ----
cap(X, 154, "Date")
well(X, 162, 92, 20)
add(f'<rect x="{X+5}" y="165" width="19" height="14" rx="3" fill="{DOWN}"/>')
text(X + 8, 176, "10")
text(X + 29, 176, "Dec 2026")
stepper(X + 96, 162)

# ---- Disclosure ----
cap(X, 206, "Open and shut")
tri(X + 4, 222, "right")
text(X + 14, 226, "Advanced")
tri(X + 4, 242, "down")
text(X + 14, 246, "Advanced")
text(X + 14, 262, "Start in text mode", DIM)
text(X + 14, 278, "Show hidden files", DIM)

# ---- Colour well, help ----
cap(X, 304, "Colour")
for i, (c, st) in enumerate((("#FF6B6E", KEY), ("#F5A623", HOV), ("#7FD466", KEY))):
    key(X + i * 44, 312, 36, 20, st)
    add(f'<rect x="{X+i*44+3.5}" y="315.5" width="29" height="13" rx="2.5" fill="{c}"/>')
    add(f'<rect x="{X+i*44+3.75}" y="315.75" width="28.5" height="12.5" rx="2.25" fill="none" stroke="#000000" stroke-opacity="0.25" stroke-width="0.5"/>')

cap(X + 150, 304, "Help")
add(f'<circle cx="{X+160}" cy="322" r="10" fill="{KEY}"/><circle cx="{X+160}" cy="322" r="9.75" fill="none" stroke="#FFFFFF" stroke-opacity="0.09" stroke-width="0.5"/>')
text(X + 160, 326.5, "?", TEXT, 13, "middle")

# ---- Busy ----
cap(X + 196, 304, "Busy")
for (cx, cy, r, dot) in ((X + 206, 322, 6.5, 1.7),):
    for i in range(8):
        a = math.radians(i * 45 - 90)
        lit = [1, .1, .1, .1, .1, .25, .45, .7][i]
        col, op = (ACC, lit) if lit > .1 else (THUMB, .55)
        add(f'<circle cx="{cx+r*math.cos(a):.2f}" cy="{cy+r*math.sin(a):.2f}" r="{dot}" fill="{col}" fill-opacity="{op}"/>')
text(X + 220, 326, "Checking", DIM)

# ---- Calendar (the date's pop-up) ----
CX, CY = 152, 196
cap(CX, 154 + 0, "")
key(CX, 104, 134, 122, KEY, 6)
tri(CX + 12, 116, "left")
tri(CX + 122, 116, "right")
text(CX + 67, 120, "December 2026", TEXT, 11, "middle")
for i, d in enumerate("MTWTFSS"):
    text(CX + 13 + i * 18, 136, d, DIM, 9, "middle")
day = 1
for r in range(5):
    for c in range(7):
        n = r * 7 + c - 1 + 1  # 1 Dec 2026 is a Tuesday
        if c + r * 7 < 1 or day > 31:
            continue
        x, y = CX + 13 + c * 18, 151 + r * 16
        if day == 10:
            add(f'<rect x="{x-8}" y="{y-11}" width="16" height="15" rx="4" fill="{ACC}"/>')
            text(x, y, str(day), ONACC, 11, "middle")
        else:
            text(x, y, str(day), TEXT if c < 5 else DIM, 11, "middle")
        day += 1

# ---- Column headers ----
X = 310
cap(X, 22, "List with headings")
well(X, 30, 260, 100, 4)
add(f'<path d="M{X} 48V34a4 4 0 0 1 4-4h252a4 4 0 0 1 4 4V48z" fill="{KEY}"/>')
add(f'<rect x="{X}" y="47.5" width="260" height=".5" fill="#000000" fill-opacity="0.35"/>')
for dx in (130, 190):
    add(f'<rect x="{X+dx}" y="33" width=".5" height="12" fill="#FFFFFF" fill-opacity="0.16"/>')
text(X + 8, 43, "Name", TEXT, 11)
tri(X + 119, 39, "up", s=.85)
text(X + 138, 43, "Size", DIM, 11)
text(X + 198, 43, "Changed", DIM, 11)
rows = (("Jetmobile", "412 K", "Today"), ("Little Foxcroft", "1.2 M", "8 Dec"),
        ("Music Shop", "96 K", "5 Dec"), ("Rex Rocket", "640 K", "2 Dec"), ("Tinker", "2.1 M", "30 Nov"))
for i, (a, b, c) in enumerate(rows):
    y = 50 + i * 16
    if i == 1:
        add(f'<rect x="{X+2}" y="{y}" width="250" height="16" rx="3" fill="{DOWN}"/>')
    text(X + 8, y + 12, a)
    text(X + 138, y + 12, b, DIM)
    text(X + 198, y + 12, c, DIM)
add(f'<rect x="{X+254}" y="52" width="4" height="40" rx="2" fill="{THUMB}"/>')

# ---- Combo box, open ----
cap(X, 156, "Combo box")
well(X, 164, 120, 20)
text(X + 7, 178, "P")
add(f'<rect x="{X+15.5}" y="167.5" width="1.25" height="13" fill="{ACC}"/>')
tri(X + 108, 174, "down")
key(X, 187, 120, 40, KEY, 5)
add(f'<rect x="{X+2}" y="189" width="116" height="16" rx="3" fill="{DOWN}"/>')
for i, nm in enumerate(("hosphor", "instripe")):
    text(X + 7, 201 + i * 18, f'<tspan fill="{ACC}">P</tspan>{nm}')

# ---- Search list ----
cap(X + 140, 156, "Search list")
SX = X + 140
well(SX, 164, 120, 20)
add(f'<circle cx="{SX+8}" cy="173.5" r="3" fill="none" stroke="{THUMB}" stroke-width="1.2"/>')
add(f'<path d="M{SX+10.3} 175.8l2.4 2.4" stroke="{THUMB}" stroke-width="1.3" stroke-linecap="round"/>')
text(SX + 18, 178, "ke")
add(f'<rect x="{SX+32.5}" y="167.5" width="1.25" height="13" fill="{ACC}"/>')
add(f'<circle cx="{SX+109}" cy="174" r="5" fill="{THUMB}"/><path d="M{SX+107} 172l4 4M{SX+111} 172l-4 4" stroke="{WELL}" stroke-width="1.3" stroke-linecap="round"/>')
well(SX, 188, 120, 74, 4)
add(f'<rect x="{SX+2}" y="190" width="116" height="16" rx="3" fill="{DOWN}"/>')
for i, (pre, hit, post) in enumerate((("", "Ke", "ycap"), ("", "Ke", "ys"), ("Hoc", "ke", "y Sticks"))):
    y = 202 + i * 16
    text(SX + 7, y, f'{pre}<tspan fill="{ACC}">{hit}</tspan>{post}')
text(SX + 113, 256, "3 of 14", DIM, 9, "end")

add("</svg>")
open(sys.argv[1], "w").write("\n".join(o))
