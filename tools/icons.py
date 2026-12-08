#!/usr/bin/env python3
"""Draw the GS/OS 64 icon set as SVG files, 64 by 64 units.

    python3 tools/icons.py            (writes disk/icons)

Only the part of SVG that Ink reads is used (see userland/ink/svg.c):
no gradients, text, dashes or even-odd fills. Light comes from the top
left: each solid object has a light top, a mid face and a dark side.
"""
import math, os, sys

OUT = sys.argv[1] if len(sys.argv) > 1 else "disk/icons"
G, Y, O, R, P, B = "#61BB46", "#FDB827", "#F5821F", "#E03A3E", "#963D97", "#009DDC"
RAIN = [G, Y, O, R, P, B]
INK = "#1c1c24"; PAPER = "#f3f2ec"; PAPER2 = "#d9d7cf"; PAPER3 = "#b4b1a7"
GR1, GR2, GR3, GR4, GR5 = "#d4d4de", "#a8a8b8", "#8a8a96", "#5a5a6a", "#3a3a46"
GOLD = "#e8b84a"

def mix(c, t, f):
    a = [int(c[i:i+2], 16) for i in (1, 3, 5)]
    b = [int(t[i:i+2], 16) for i in (1, 3, 5)]
    return "#" + "".join(f"{round(x + (y - x) * f):02x}" for x, y in zip(a, b))
def light(c, f=0.35): return mix(c, "#ffffff", f)
def dark(c, f=0.3): return mix(c, "#000000", f)

def svg(name, title, body):
    s = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">'
         f'<title>{title}</title>{body}</svg>\n')
    with open(os.path.join(OUT, name + ".svg"), "w") as f:
        f.write(s)

def poly(pts, fill, extra=""):
    return f'<path d="M' + " L".join(f"{x:.2f},{y:.2f}" for x, y in pts) + f' Z" fill="{fill}"{extra}/>'

def gear_d(cx, cy, ro, ri, teeth):
    n = teeth * 4; pts = []
    for i in range(n):
        a = 2 * math.pi * (i - 0.5) / n
        r = ro if (i % 4) in (1, 2) else ri
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts

def gear(cx, cy, ro, ri, teeth, fill, hole=None, holefill=None):
    s = poly(gear_d(cx, cy, ro, ri, teeth), fill) + f'<circle cx="{cx}" cy="{cy}" r="{ri:.2f}" fill="{fill}"/>'
    if hole: s += f'<circle cx="{cx}" cy="{cy}" r="{hole}" fill="{holefill}"/>'
    return s

def solid_gear(cx, cy, ro, ri, teeth, c, hole, depth=2.5):
    """A gear with thickness: a dark copy below, then the face."""
    return (gear(cx, cy + depth, ro, ri, teeth, dark(c, 0.35)) +
            gear(cx, cy, ro, ri, teeth, c) +
            f'<circle cx="{cx}" cy="{cy}" r="{ri*0.72:.2f}" fill="{light(c,0.25)}"/>' +
            f'<circle cx="{cx}" cy="{cy}" r="{hole}" fill="{dark(c,0.45)}"/>')

# ---- isometric helper ----
C30, S30 = math.cos(math.pi / 6), 0.5
class Iso:
    def __init__(self, s, ox, oy): self.s, self.ox, self.oy = s, ox, oy
    def p(self, x, y, z): return (self.ox + (x - y) * self.s * C30, self.oy + (x + y) * self.s * S30 - z * self.s)
    def box(self, x, y, z, w, d, h, c, top=None, left=None, right=None):
        p = self.p
        t = [p(x, y, z+h), p(x+w, y, z+h), p(x+w, y+d, z+h), p(x, y+d, z+h)]
        l = [p(x, y+d, z), p(x+w, y+d, z), p(x+w, y+d, z+h), p(x, y+d, z+h)]
        r = [p(x+w, y, z), p(x+w, y+d, z), p(x+w, y+d, z+h), p(x+w, y, z+h)]
        return (poly(t, top or light(c, 0.3)) + poly(l, left or c) + poly(r, right or dark(c, 0.3)))
    def face_matrix(self, A, Bp, D):
        """Map the unit square onto a face: (0,0)->A, (1,0)->B, (0,1)->D."""
        a, b = Bp[0]-A[0], Bp[1]-A[1]; c, d = D[0]-A[0], D[1]-A[1]
        return f"matrix({a:.4f},{b:.4f},{c:.4f},{d:.4f},{A[0]:.3f},{A[1]:.3f})"

# ======================================================================
# Scout: the system badge with a smiling face
# ======================================================================
BITE = "M264,34 Q264,30 268,30 H310 A26,26 0 0 0 336,56 V106 Q336,110 332,110 H268 Q264,110 264,106 Z"
def badge(label):
    # badge units: the disk is 72 by 80, from (264,30)
    return (f'<clipPath id="bite"><path d="{BITE}"/></clipPath>'
            f'<g transform="translate(6.4,4) scale(0.7) translate(-264,-30)">'
            f'<g clip-path="url(#bite)"><rect x="264" y="30" width="72" height="80" fill="{GR5}"/>'
            f'<rect x="282" y="30" width="36" height="20" fill="#9aa0a8"/><rect x="302" y="34" width="8" height="12" fill="{GR5}"/></g>'
            + label + '</g>')
def stripes(x, y, w, h):
    sh = h / 6
    return "".join(f'<rect x="{x}" y="{y+i*sh:.2f}" width="{w}" height="{sh+0.05:.2f}" fill="{c}"/>' for i, c in enumerate(RAIN))
def face(cx, top, ink, eye_h=9):
    return (f'<rect x="{cx-12}" y="{top}" width="5" height="{eye_h}" rx="2.5" fill="{ink}"/>'
            f'<rect x="{cx+7}" y="{top}" width="5" height="{eye_h}" rx="2.5" fill="{ink}"/>'
            f'<path d="M{cx-17},{top+eye_h+6} Q{cx},{top+eye_h+20} {cx+17},{top+eye_h+6}" fill="none" stroke="{ink}" stroke-width="4.5" stroke-linecap="round"/>')
# The face on a light label, the rainbow below it (Paul's choice, 6 Dec 2026)
svg("app-scout", "Scout",
    badge(f'<rect x="270" y="58" width="60" height="34" rx="3" fill="{PAPER}"/>' + face(300, 62, INK, 8)
          + stripes(270, 92, 60, 14)))

# ======================================================================
# Apps: solid objects, lit from the top left
# ======================================================================
def lines_at(rows, x, c=GR2, h=2.2):
    return "".join(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{h/2}" fill="{c}"/>' for y, w in rows)

# ---- the BASIC prompt, as Ada.64 Mono draws it ----
def prompt(x, base, dot, c):
    """] then the cursor (U+F814), in Ada.64's dots: ] is 3 dots wide and
    runs from 2 below the baseline to 10 above, 1-dot strokes. The cursor
    is a 5 by 5 checker of 1.5-dot squares, corners filled, from half a
    dot above the baseline, one 8-dot cell along."""
    Yd = lambda d: base - d * dot
    s = (f'<rect x="{x:.2f}" y="{Yd(10):.2f}" width="{3*dot:.2f}" height="{dot:.2f}" fill="{c}"/>'
         f'<rect x="{x+2*dot:.2f}" y="{Yd(10):.2f}" width="{dot:.2f}" height="{12*dot:.2f}" fill="{c}"/>'
         f'<rect x="{x:.2f}" y="{Yd(-1):.2f}" width="{3*dot:.2f}" height="{dot:.2f}" fill="{c}"/>')
    cx = x + 5 * dot; q = 1.5 * dot
    for yy in range(5):
        for xx in range(5):
            if (xx + yy) % 2 == 0:
                s += f'<rect x="{cx+xx*q:.2f}" y="{Yd(0.5+(5-yy)*1.5):.2f}" width="{q+0.02:.2f}" height="{q+0.02:.2f}" fill="{c}"/>'
    return s

def lerp(a, b, t): return a + (b - a) * t

# GS BASIC: a beige all-in-one with the ] prompt and checker cursor
BEIGE, BEIGE2, BEIGE3 = "#efe8d2", "#d6cdb1", "#b3a98c"
kb = ""
rows = [(44.0, 47.0, 10), (47.6, 50.6, 11), (51.2, 54.2, 11)]
for y0, y1, n in rows:
    t0 = (y0 - 42) / 14; t1 = (y1 - 42) / 14
    l0, r0 = lerp(13, 6, t0), lerp(51, 58, t0)
    l1, r1 = lerp(13, 6, t1), lerp(51, 58, t1)
    for k in range(n):
        a, b = k / n + 0.012, (k + 1) / n - 0.012
        kb += poly([(lerp(l0, r0, a), y0), (lerp(l0, r0, b), y0), (lerp(l1, r1, b), y1), (lerp(l1, r1, a), y1)], BEIGE)
svg("app-gsbasic", "GS BASIC",
    # monitor
    f'<rect x="11" y="4" width="44" height="34" rx="5" fill="{BEIGE3}"/>'
    f'<rect x="9" y="3" width="44" height="33" rx="5" fill="{BEIGE}"/>'
    f'<rect x="13" y="6.5" width="36" height="25" rx="3.5" fill="{GR5}"/>'
    f'<rect x="15" y="8.5" width="32" height="21" rx="2.5" fill="#0b1f0e"/>'
    f'<rect x="15" y="8.5" width="32" height="3" rx="1.5" fill="#123018"/>'
    + prompt(18.5, 25.5, 1.35, G) +
    f'<rect x="21" y="36" width="20" height="4" fill="{BEIGE2}"/>'
    # keyboard in perspective
    f'<path d="M13,42 H51 L58,56 H6 Z" fill="{BEIGE2}"/>'
    f'<path d="M6,56 H58 V58.5 Q58,61 55.5,61 H8.5 Q6,61 6,58.5 Z" fill="{BEIGE3}"/>'
    + kb + f'<path d="M21,55 H43 L43.3,56 H20.7 Z" fill="{BEIGE}"/>'
    + "".join(f'<rect x="{37+i*2:.1f}" y="33" width="2" height="1.6" fill="{c}"/>' for i, c in enumerate(RAIN))
    + f'<circle cx="16" cy="33.8" r="1" fill="{G}"/>')

# GS Edit: a purple typewriter with a sheet in it
keys = ""
for row, (y, n, x0, x1, r) in enumerate([(38, 8, 17, 47, 1.9), (43, 9, 14, 50, 2.0)]):
    for k in range(n):
        cx = lerp(x0, x1, k / (n - 1))
        keys += f'<circle cx="{cx:.2f}" cy="{y+0.8}" r="{r}" fill="{dark(P,0.45)}"/><circle cx="{cx:.2f}" cy="{y}" r="{r}" fill="{PAPER}"/>'
svg("app-gsedit", "GS Edit",
    f'<path d="M18,3 H46 V30 H18 Z" fill="{PAPER}"/>'
    + lines_at([(8, 14), (12, 22), (16, 18), (20, 22), (24, 10)], 22, GR2) +
    f'<rect x="24" y="24" width="1.4" height="3" fill="{INK}"/>'
    f'<rect x="7" y="25" width="50" height="7" rx="3.5" fill="{GR5}"/><rect x="9" y="26" width="46" height="2" rx="1" fill="{GR4}"/>'
    f'<circle cx="6" cy="28.5" r="4" fill="{GR1}"/><circle cx="58" cy="28.5" r="4" fill="{GR1}"/>'
    f'<path d="M3,22 L10,22 L11,24 L4,24 Z" fill="{GR1}"/>'
    f'<path d="M12,32 H52 L59,50 H5 Z" fill="{P}"/>'
    f'<path d="M12,32 H52 L53.2,35 H10.8 Z" fill="{light(P,0.3)}"/>'
    f'<rect x="27" y="32.5" width="10" height="2" rx="1" fill="{INK}"/>'
    f'<path d="M5,50 H59 V55 Q59,59 55,59 H9 Q5,59 5,55 Z" fill="{dark(P,0.35)}"/>'
    + keys + f'<rect x="20" y="47" width="24" height="2.6" rx="1.3" fill="{PAPER}"/>'
    + "".join(f'<rect x="{9+i*1.8:.1f}" y="53" width="1.8" height="2.4" fill="{c}"/>' for i, c in enumerate(RAIN)))

# System Settings: a little mixing desk with rainbow sliders
def board_pt(u, v):  # u across, v down the top face
    return (lerp(lerp(14, 50, u), lerp(5, 59, u), v), lerp(12, 46, v))
sl = ""
for i, c in enumerate(RAIN):
    u = (i + 0.5) / 6
    a, b = board_pt(u - 0.012, 0.08), board_pt(u + 0.012, 0.08)
    cc, d = board_pt(u + 0.012, 0.92), board_pt(u - 0.012, 0.92)
    sl += poly([a, b, cc, d], GR5)
    v = [0.62, 0.3, 0.5, 0.2, 0.72, 0.42][i]
    w = lerp(4.2, 6.4, v); h = lerp(3.2, 4.6, v)
    x, y = board_pt(u, v)
    sl += (f'<rect x="{x-w/2:.2f}" y="{y-h/2+1.2:.2f}" width="{w:.2f}" height="{h:.2f}" rx="1" fill="{dark(c,0.4)}"/>'
           f'<rect x="{x-w/2:.2f}" y="{y-h/2:.2f}" width="{w:.2f}" height="{h:.2f}" rx="1" fill="{c}"/>'
           f'<rect x="{x-w/2+0.6:.2f}" y="{y-h/2+0.5:.2f}" width="{w-1.2:.2f}" height="1" rx="0.5" fill="{light(c,0.45)}"/>')
svg("app-settings", "System Settings",
    f'<path d="M14,12 H50 L59,46 H5 Z" fill="{GR3}"/>'
    f'<path d="M14,12 H50 L50.6,14 H13.4 Z" fill="{GR1}"/>'
    f'<path d="M5,46 H59 V52 Q59,56 55,56 H9 Q5,56 5,52 Z" fill="{GR4}"/>'
    + sl +
    f'<circle cx="13" cy="51" r="1.4" fill="{G}"/><rect x="19" y="50" width="26" height="2" rx="1" fill="{GR4}"/>')


# Defrag: coloured blocks sorted into rows, the last one dropping in
iso = Iso(10.6, 32, 22)
cubes = []
rows = [B, G, O]
for y in range(3):
    for x in range(3):
        if (x, y) == (2, 0): continue
        cubes.append((x, y, 0, rows[y]))
cubes.append((2, 0, 1.6, B))
# its shadow in the gap it will drop into
gap = poly([iso.p(2, 0, 0), iso.p(3, 0, 0), iso.p(3, 1, 0), iso.p(2, 1, 0)], GR5)
body = gap
for x, y, z, c in sorted(cubes, key=lambda t: (t[0] + t[1], t[2])):
    body += iso.box(x, y, z, 1, 1, 1, c)
svg("app-defrag", "Defrag", body)

# Window Test: a lab flask of rainbow, a window bubbling out of it
FLASK = "M26,5 H38 V9 H36.5 V22 L53,50 Q56,56 50,57 H14 Q8,56 11,50 L27.5,22 V9 H26 Z"
liquid = f'<clipPath id="flask"><path d="{FLASK}"/></clipPath><g clip-path="url(#flask)">'
for i, c in enumerate(RAIN):
    liquid += f'<rect x="0" y="{33+i*4.2:.1f}" width="64" height="4.4" fill="{c}"/>'
liquid += f'<path d="M0,33 Q16,30 32,33 Q48,36 64,33 V31 H0 Z" fill="{light(G,0.3)}"/></g>'
svg("app-windowtest", "Window Test",
    f'<path d="{FLASK}" fill="{GR1}" opacity="0.22"/>' + liquid +
    f'<path d="{FLASK}" fill="none" stroke="{GR1}" stroke-width="2" stroke-linejoin="round"/>'
    f'<path d="M30,12 V23 L17,46" fill="none" stroke="{PAPER}" stroke-width="1.6" stroke-linecap="round" opacity="0.7"/>'
    f'<circle cx="35" cy="27" r="1.6" fill="{GR1}"/><circle cx="31" cy="20" r="1.1" fill="{GR1}"/>'
    f'<g transform="rotate(12 47 12)"><rect x="40" y="5" width="16" height="13" rx="2" fill="#2e2e3a"/>'
    + "".join(f'<rect x="42" y="{7+i*0.9:.1f}" width="12" height="0.55" fill="{c}"/>' for i, c in enumerate(RAIN)) +
    f'<rect x="42" y="13.5" width="8" height="1.2" rx="0.6" fill="{GR2}"/></g>')

# Any app without its own icon: a box with the Apps diamond on its side
iso = Iso(26, 32, 26)
box = iso.box(0, 0, 0, 1, 1, 0.85, O)
A, Bp, D = iso.p(0, 1, 0), iso.p(1, 1, 0), iso.p(0, 1, 0.85)
m = iso.face_matrix(A, Bp, D)
diamond = (f'<g transform="{m}"><path d="M0.5,0.14 L0.78,0.5 L0.5,0.86 L0.22,0.5 Z" fill="{PAPER}"/>'
           f'<path d="M0.5,0.86 L0.78,0.5 L0.22,0.5 Z" fill="{PAPER2}"/></g>')
tape = poly([iso.p(0.42, 0, 0.85), iso.p(0.58, 0, 0.85), iso.p(0.58, 1, 0.85), iso.p(0.42, 1, 0.85)], light(O,0.55))
svg("app-generic", "Application", box + tape + diamond)

# ======================================================================
# Folders (unchanged but Home)
# ======================================================================
def folder(c, glyph):
    return (f'<path d="M6,14 Q6,10 10,10 H24 Q26,10 27.5,12 L29,14 H54 Q58,14 58,18 V50 Q58,54 54,54 H10 Q6,54 6,50 Z" fill="{dark(c,0.18)}"/>'
            f'<rect x="6" y="19" width="52" height="35" rx="4" fill="{c}"/>'
            f'<rect x="6" y="19" width="52" height="1.5" fill="{light(c,0.3)}"/>' + glyph)
def folder_box(c):
    """The app box, in ink, its edges and tape in the folder's colour."""
    iso = Iso(13, 32, 33)
    t = [iso.p(0, 0, .8), iso.p(1, 0, .8), iso.p(1, 1, .8), iso.p(0, 1, .8)]
    s = poly([t[0], t[1], iso.p(1, 0, 0), iso.p(1, 1, 0), iso.p(0, 1, 0), t[3]], INK)
    edge = lambda a, b: f'<path d="M{a[0]:.2f},{a[1]:.2f} L{b[0]:.2f},{b[1]:.2f}" stroke="{c}" stroke-width="1.3" stroke-linecap="round"/>'
    s += edge(t[3], t[2]) + edge(t[2], t[1]) + edge(t[2], iso.p(1, 1, 0))
    s += poly([iso.p(.42, 0, .8), iso.p(.58, 0, .8), iso.p(.58, 1, .8), iso.p(.42, 1, .8)], c)
    return s

def folder_page(c):
    """A page with a turned corner and lines, in ink."""
    return (f'<path d="M23,25 H37 L42,30 V48 Q42,49 41,49 H24 Q23,49 23,48 Z" fill="{INK}"/>'
            f'<path d="M37,25 L42,30 H38 Q37,30 37,29 Z" fill="{c}"/>'
            + "".join(f'<rect x="26.5" y="{y}" width="{w}" height="1.8" rx="0.9" fill="{c}"/>' for y, w in [(32, 9), (36, 12), (40, 12), (44, 7)]))

gl = {
    "system": gear(32, 37, 10, 7.6, 8, INK, 3.2, B),
    "apps": folder_box(O),
    "documents": folder_page(P),
    "games": (f'<rect x="19" y="30" width="26" height="14" rx="7" fill="{INK}"/>'
              f'<rect x="23.5" y="35.8" width="7" height="2.4" fill="{G}"/><rect x="25.8" y="33.5" width="2.4" height="7" fill="{G}"/>'
              f'<circle cx="37" cy="38.5" r="1.7" fill="{G}"/><circle cx="40.5" cy="35.5" r="1.7" fill="{G}"/>'),
    "music": (f'<circle cx="28" cy="44" r="4.2" fill="{INK}"/><rect x="30.2" y="26" width="2.4" height="18" fill="{INK}"/>'
              f'<path d="M32.6,26 Q40,28 39,35 Q37,31 32.6,31 Z" fill="{INK}"/>'),
    "pictures": f'<path d="M20,46 L29,31 L35,40 L39,35 L46,46 Z" fill="{INK}"/><circle cx="40" cy="28" r="3" fill="{INK}"/>',
    "plain": "",
    # Desktop: a little screen with a menu bar
    "desktop": (f'<rect x="19" y="26" width="26" height="18" rx="2.5" fill="{INK}"/>'
                f'<rect x="22" y="29" width="20" height="12" rx="1" fill="{light(B,0.55)}"/>'
                f'<rect x="22" y="29" width="20" height="2.4" fill="{PAPER}"/>'
                f'<rect x="29" y="44" width="6" height="3" fill="{INK}"/><rect x="24" y="47" width="16" height="2.6" rx="1.3" fill="{INK}"/>'),
    # Startup: a play button, for what runs when you log in
    "startup": f'<circle cx="32" cy="37.5" r="10" fill="{INK}"/><path d="M29,32 L38.5,37.5 L29,43 Z" fill="{R}"/>',
    # Settings: two sliders
    "settings": (f'<rect x="19" y="30" width="26" height="3.2" rx="1.6" fill="{INK}"/><circle cx="27" cy="31.6" r="4" fill="{INK}"/>'
                 f'<circle cx="27" cy="31.6" r="1.6" fill="{light(P,0.5)}"/>'
                 f'<rect x="19" y="41" width="26" height="3.2" rx="1.6" fill="{INK}"/><circle cx="38" cy="42.6" r="4" fill="{INK}"/>'
                 f'<circle cx="38" cy="42.6" r="1.6" fill="{light(P,0.5)}"/>'),
    # Home: you, as on the login screen: head and shoulders
    "home": f'<circle cx="32" cy="31" r="5.5" fill="{INK}"/><path d="M21,49 Q21,38.5 32,38.5 Q43,38.5 43,49 Z" fill="{INK}"/>',
    # Common: files for everyone: three smiling friends in the rainbow's colours,
    # the middle one in front, a rainbow along the folder's foot
    "common": "".join(
        f'<circle cx="{x}" cy="{y}" r="{r+1.2}" fill="{BEIGE}"/>'
        f'<path d="M{x-w-1.2},{f} Q{x-w-1.2},{y+r+2} {x},{y+r+2} Q{x+w+1.2},{y+r+2} {x+w+1.2},{f} Z" fill="{BEIGE}"/>'
        f'<path d="M{x-w},{f} Q{x-w},{y+r+3.2} {x},{y+r+3.2} Q{x+w},{y+r+3.2} {x+w},{f} Z" fill="{c}"/>'
        f'<circle cx="{x}" cy="{y}" r="{r}" fill="{c}"/>'
        f'<circle cx="{x-r*0.38:.2f}" cy="{y-r*0.15:.2f}" r="{r*0.14:.2f}" fill="{INK}"/>'
        f'<circle cx="{x+r*0.38:.2f}" cy="{y-r*0.15:.2f}" r="{r*0.14:.2f}" fill="{INK}"/>'
        f'<path d="M{x-r*0.45:.2f},{y+r*0.25:.2f} Q{x},{y+r*0.75:.2f} {x+r*0.45:.2f},{y+r*0.25:.2f}" fill="none" stroke="{INK}" stroke-width="{r*0.16:.2f}" stroke-linecap="round"/>'
        for x, y, r, w, f, c in [(21.5, 29, 5, 7.5, 47.6, G), (42.5, 29, 5, 7.5, 47.6, B), (32, 31, 6, 9, 47.6, R)])
        + '<clipPath id="foot"><rect x="6" y="19" width="52" height="35" rx="4"/></clipPath><g clip-path="url(#foot)">'
        + "".join(f'<rect x="{6+i*52/6:.2f}" y="49" width="{52/6+0.05:.2f}" height="5" fill="{c}"/>' for i, c in enumerate(RAIN))
        + '</g>',
    # Commands: a little screen with the ] prompt and checker cursor, as GS BASIC's
    "commands": (f'<rect x="18" y="25" width="28" height="22" rx="2.5" fill="{INK}"/>'
                 + prompt(23.5, 41.5, 1.25, G)),
}
cols = {"system": B, "apps": O, "documents": P, "games": G, "music": R, "pictures": Y, "plain": GR2, "home": G,
        "desktop": B, "startup": R, "settings": P, "commands": GR3, "common": BEIGE}
for k in gl:
    svg("folder-" + k, f"{k.title()} folder", folder(cols[k], gl[k]))
# Control Panel (System/Utilities/Control Panel): three sliders, as on a
# mixing desk, in the System blue
def slider(x, knob):
    return (f'<rect x="{x-1.3}" y="27" width="2.6" height="20" rx="1.3" fill="{INK}"/>'
            f'<rect x="{x-4}" y="{knob-2.6}" width="8" height="5.2" rx="1.6" fill="{INK}"/>'
            f'<rect x="{x-2.4}" y="{knob-0.7}" width="4.8" height="1.4" rx="0.7" fill="{light(B,0.55)}"/>')
svg("folder-control-panel", "Control Panel folder", folder(B, slider(23, 41) + slider(32, 31) + slider(41, 37)))

# ======================================================================
# Drives: one for each kind, each with its own colour
# ======================================================================
def drive_ssd(c):
    # a flat 2.5" drive, seen from just above
    return (f'<path d="M8,26 Q8,22 12,22 H52 Q56,22 56,26 V40 Q56,44 52,44 H12 Q8,44 8,40 Z" fill="{GR4}"/>'
            f'<rect x="8" y="18" width="48" height="24" rx="4" fill="{GR5}"/>'
            f'<rect x="8" y="18" width="48" height="1.6" rx="0.8" fill="{GR4}"/>'
            f'<rect x="13" y="22" width="30" height="16" rx="2" fill="{c}"/>'
            f'<rect x="13" y="22" width="30" height="5" rx="2" fill="{light(c,0.3)}"/><rect x="13" y="25" width="30" height="2" fill="{c}"/>'
            f'<rect x="16" y="30" width="16" height="2.4" rx="1.2" fill="{PAPER}" opacity="0.85"/><rect x="16" y="34" width="10" height="2" rx="1" fill="{PAPER}" opacity="0.6"/>'
            f'<circle cx="50" cy="38" r="1.8" fill="{G}"/>'
            f'<rect x="46" y="23" width="6" height="2" rx="1" fill="{GR4}"/><rect x="46" y="27" width="6" height="2" rx="1" fill="{GR4}"/>')
def drive_hdd(c):
    # a thick 3.5" drive: metal top with the platter's round cover
    return (f'<rect x="7" y="20" width="50" height="34" rx="4" fill="{GR3}"/>'
            f'<rect x="7" y="12" width="50" height="36" rx="4" fill="{GR1}"/>'
            f'<circle cx="28" cy="30" r="14" fill="{GR2}"/><circle cx="28" cy="30" r="12" fill="#c4c4ce"/>'
            f'<circle cx="28" cy="30" r="3.5" fill="{GR3}"/>'
            f'<path d="M44,18 L46,20 L34,32 L32,30 Z" fill="{GR3}"/><circle cx="45" cy="19" r="2.5" fill="{GR3}"/>'
            f'<rect x="7" y="48" width="50" height="6" rx="0" fill="{GR3}"/><path d="M7,48 H57 V50 Q57,54 53,54 H11 Q7,54 7,50 Z" fill="{GR3}"/>'
            f'<rect x="12" y="49.5" width="22" height="3" rx="1.5" fill="{c}"/><circle cx="52" cy="51" r="1.6" fill="{G}"/>'
            f'<circle cx="11" cy="16" r="1.2" fill="{GR3}"/><circle cx="53" cy="16" r="1.2" fill="{GR3}"/><circle cx="11" cy="44" r="1.2" fill="{GR3}"/><circle cx="53" cy="44" r="1.2" fill="{GR3}"/>')
def drive_nvme(c):
    # an M.2 stick: dark board, chips, gold fingers
    s = (f'<g transform="rotate(-30 32 32)">'
         f'<rect x="4" y="25" width="56" height="16" rx="1.5" fill="{dark(c,0.55)}"/>'
         f'<rect x="4" y="23" width="56" height="16" rx="1.5" fill="{dark(c,0.35)}"/>'
         f'<rect x="12" y="26" width="13" height="10" rx="1" fill="{INK}"/><rect x="28" y="26" width="13" height="10" rx="1" fill="{INK}"/>'
         f'<rect x="44" y="27" width="7" height="8" rx="1" fill="{INK}"/>'
         f'<rect x="14" y="28" width="9" height="2" rx="1" fill="{c}"/><rect x="30" y="28" width="9" height="2" rx="1" fill="{c}"/>'
         f'<path d="M60,27 A4,4 0 0 0 60,35 Z" fill="{INK}"/>')
    for i in range(6):
        s += f'<rect x="5" y="{24.5+i*2.3:.1f}" width="4" height="1.5" fill="{GOLD}"/>'
    return s + "</g>"
def drive_sd(c):
    return (f'<path d="M20,8 H48 Q52,8 52,12 V54 Q52,58 48,58 H16 Q12,58 12,54 V16 Z" fill="{dark(c,0.3)}" transform="translate(1.5,1.5)"/>'
            f'<path d="M20,8 H48 Q52,8 52,12 V54 Q52,58 48,58 H16 Q12,58 12,54 V16 Z" fill="{c}"/>'
            + "".join(f'<rect x="{21+i*5}" y="11" width="2.6" height="8" rx="1" fill="{GOLD}"/>' for i in range(6)) +
            f'<rect x="16" y="26" width="32" height="26" rx="3" fill="{PAPER}"/>'
            f'<rect x="20" y="31" width="18" height="3" rx="1.5" fill="{c}"/><rect x="20" y="37" width="24" height="2.4" rx="1.2" fill="{GR2}"/>'
            f'<rect x="20" y="42" width="14" height="2.4" rx="1.2" fill="{GR2}"/>'
            f'<rect x="49" y="22" width="3" height="8" fill="{dark(c,0.3)}"/>')
def drive_usb(c):
    return (f'<g transform="rotate(-35 32 32)">'
            f'<rect x="24" y="1" width="16" height="16" rx="1.5" fill="{GR2}"/><rect x="24" y="1" width="16" height="3" fill="{GR1}"/>'
            f'<rect x="27.5" y="6" width="3.5" height="3.5" fill="{GR4}"/><rect x="33" y="6" width="3.5" height="3.5" fill="{GR4}"/>'
            f'<rect x="21" y="15" width="22" height="46" rx="7" fill="{dark(c,0.3)}"/>'
            f'<rect x="19.5" y="15" width="22" height="46" rx="7" fill="{c}"/>'
            f'<rect x="22.5" y="19" width="4" height="36" rx="2" fill="{light(c,0.35)}"/>'
            f'<circle cx="30.5" cy="52" r="3" fill="{dark(c,0.35)}"/></g>')
def disk_image(c):
    # an Apple II-era 5.25" disk, since disk images are mostly that
    return (f'<rect x="9" y="9" width="48" height="50" rx="3" fill="{GR5}" transform="translate(1.5,1.5)"/>'
            f'<rect x="7" y="7" width="50" height="50" rx="3" fill="#2a2a34"/>'
            f'<circle cx="32" cy="32" r="9" fill="{GR4}"/><circle cx="32" cy="32" r="5" fill="#101016"/>'
            f'<rect x="28" y="44" width="8" height="12" rx="4" fill="{GR4}"/>'
            f'<circle cx="21" cy="32" r="1.6" fill="{GR4}"/>'
            f'<rect x="53" y="16" width="4" height="7" fill="#101016"/>'
            f'<rect x="11" y="10" width="34" height="12" rx="1.5" fill="{PAPER}"/>'
            + "".join(f'<rect x="11" y="{10+i*2}" width="5" height="2" fill="{k}"/>' for i, k in enumerate(RAIN)) +
            f'<rect x="19" y="13" width="20" height="2.2" rx="1.1" fill="{GR2}"/><rect x="19" y="17" width="12" height="2" rx="1" fill="{GR2}"/>')
svg("drive-ssd", "SSD", drive_ssd(B))
svg("drive-hdd", "Hard disk drive", drive_hdd(O))
svg("drive-nvme", "NVMe drive", drive_nvme(G))
svg("drive-sd", "SD card", drive_sd(R))
svg("drive-usb", "USB drive", drive_usb(P))
svg("disk-image", "Disk image", disk_image(Y))

# Drives that belong to another computer's system, for mounting local
# drives: a drive with a big label. Our own drawings, not the real logos.
def drive_os(label, glyph):
    return (f'<path d="M8,22 Q8,18 12,18 H52 Q56,18 56,22 V50 Q56,54 52,54 H12 Q8,54 8,50 Z" fill="{GR4}"/>'
            f'<rect x="8" y="10" width="48" height="40" rx="4" fill="{GR5}"/>'
            f'<rect x="11" y="10" width="42" height="1.6" rx="0.8" fill="{GR4}"/>'
            f'<rect x="13" y="14" width="38" height="28" rx="3" fill="{label}"/>'
            + glyph +
            f'<circle cx="50" cy="46" r="1.8" fill="{G}"/>'
            f'<rect x="14" y="45" width="14" height="2" rx="1" fill="{GR4}"/>')
penguin = (f'<ellipse cx="32" cy="29" rx="7.5" ry="10.5" fill="{INK}"/>'
           f'<ellipse cx="32" cy="31.5" rx="4.8" ry="7.5" fill="{PAPER}"/>'
           f'<circle cx="29.8" cy="22.5" r="1.6" fill="{PAPER}"/><circle cx="34.2" cy="22.5" r="1.6" fill="{PAPER}"/>'
           f'<circle cx="30.1" cy="22.8" r="0.7" fill="{INK}"/><circle cx="33.9" cy="22.8" r="0.7" fill="{INK}"/>'
           f'<path d="M30,25 H34 L32,27.4 Z" fill="{O}"/>'
           f'<ellipse cx="28.8" cy="39.6" rx="2.8" ry="1.3" fill="{O}"/><ellipse cx="35.2" cy="39.6" rx="2.8" ry="1.3" fill="{O}"/>')
berry = (f'<ellipse cx="28.5" cy="19.5" rx="4" ry="1.8" fill="{dark(G,0.2)}" transform="rotate(-25 28.5 19.5)"/>'
         f'<ellipse cx="35.5" cy="19.5" rx="4" ry="1.8" fill="{dark(G,0.2)}" transform="rotate(25 35.5 19.5)"/>'
         + "".join(f'<circle cx="{x}" cy="{y}" r="3.3" fill="{dark(R,0.25)}"/><circle cx="{x}" cy="{y-0.4}" r="2.9" fill="{R}"/>'
                   f'<circle cx="{x-1}" cy="{y-1.3}" r="0.8" fill="{light(R,0.5)}"/>'
                   for y, xs in [(25, [28.5, 35.5]), (30, [25.5, 32, 38.5]), (35, [28.5, 35.5]), (39.5, [32])] for x in xs))
window = (f'<rect x="21" y="18" width="22" height="20" rx="1.5" fill="{PAPER}"/>'
          + "".join(f'<rect x="{x}" y="{y}" width="8.4" height="7.4" rx="0.6" fill="{light(B,0.45)}"/>'
                    for x in (23, 32.6) for y in (20, 28.6)))
a, r = 3.6, 3.4
cmd = (f'<g fill="none" stroke="{PAPER}" stroke-width="2.2" stroke-linecap="round">'
       + "".join(f'<circle cx="{32+sx*(a+r)}" cy="{28+sy*(a+r)}" r="{r}"/>' for sx in (-1, 1) for sy in (-1, 1))
       + "".join(f'<path d="M{32+k*a},{28-a-r} V{28+a+r}"/><path d="M{32-a-r},{28+k*a} H{32+a+r}"/>' for k in (-1, 1))
       + '</g>')
svg("drive-linux", "Linux drive", drive_os(Y, penguin))
svg("drive-pi", "Raspberry Pi drive", drive_os(PAPER, berry))
svg("drive-windows", "Windows drive", drive_os(B, window))
svg("drive-mac", "Mac drive", drive_os(P, cmd))

# Mount: an Apple II disk with a magnifying glass over it, as it looks inside one
svg("app-mount", "Mount",
    f'<g transform="translate(2,2) scale(0.8)">' + disk_image(Y) + '</g>'
    f'<g transform="rotate(45 49 49)"><rect x="45.5" y="47" width="7" height="17" rx="3" fill="{dark(Y,0.45)}"/>'
    f'<rect x="46.5" y="47" width="3" height="16" rx="1.5" fill="{Y}"/></g>'
    f'<circle cx="40" cy="40" r="12" fill="{GR5}"/>'
    f'<circle cx="40" cy="40" r="9" fill="{light(B,0.55)}" opacity="0.9"/>'
    f'<path d="M33.5,37 Q35,32.5 40,31.5" fill="none" stroke="#ffffff" stroke-width="2" stroke-linecap="round"/>')

# ======================================================================
# Network: three little computers on one rainbow cable. The Network icon
# on the desktop, beside the drives. Our own drawing.
# ======================================================================
def screen(x, y, w, h, c):
    """A small monitor: a pale case with a dark side, a coloured screen
    with a light top band, and a foot."""
    fx = x + w / 2
    return (f'<rect x="{fx-3}" y="{y+h-1}" width="6" height="4" fill="{PAPER3}"/>'
            f'<rect x="{fx-6}" y="{y+h+2.5}" width="12" height="2.5" rx="1.2" fill="{PAPER3}"/>'
            f'<rect x="{x+1.5}" y="{y+1.5}" width="{w}" height="{h}" rx="2.5" fill="{PAPER3}"/>'
            f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="2.5" fill="{PAPER}"/>'
            f'<rect x="{x+2.5}" y="{y+2.5}" width="{w-5}" height="{h-6}" rx="1.2" fill="{c}"/>'
            f'<rect x="{x+2.5}" y="{y+2.5}" width="{w-5}" height="{(h-6)*0.35:.2f}" rx="1.2" fill="{light(c,0.3)}"/>'
            f'<circle cx="{x+w-3.5}" cy="{y+h-2}" r="0.9" fill="{G}"/>')
def rainbow_cable(x0, x1, y):
    """A flat cable in the six GS/OS colours, with rounded ends."""
    s = f'<rect x="{x0}" y="{y-0.6}" width="{x1-x0}" height="{7.2+1.2}" rx="4" fill="{GR5}"/>'
    s += "".join(f'<rect x="{x0+2}" y="{y+i*1.2:.1f}" width="{x1-x0-4}" height="1.2" fill="{k}"/>'
                 for i, k in enumerate(RAIN))
    return s
def drop(x, y0, y1):
    return f'<rect x="{x-1.2}" y="{y0}" width="2.4" height="{y1-y0}" fill="{GR4}"/>'
svg("network", "Network",
    drop(13, 40, 52) + drop(51, 40, 52) + drop(32, 30, 52) +
    rainbow_cable(4, 60, 51) +
    screen(20, 6, 24, 19, B) +
    screen(3, 22, 20, 15, G) + screen(41, 22, 20, 15, O))

# Server: a file server box, as a found server shows in the Network
# window. A tower with drive bays, in the System blue.
svg("server", "Server",
    f'<rect x="19.5" y="7.5" width="28" height="52" rx="3" fill="{GR4}"/>'
    f'<rect x="17" y="5" width="28" height="52" rx="3" fill="{GR2}"/>'
    f'<rect x="17" y="5" width="28" height="3" rx="1.5" fill="{GR1}"/>'
    + "".join(f'<rect x="21" y="{y}" width="20" height="7" rx="1.2" fill="{GR4}"/>'
              f'<rect x="23" y="{y+2.6}" width="10" height="1.8" rx="0.9" fill="{GR3}"/>'
              f'<circle cx="37.5" cy="{y+3.5}" r="1.2" fill="{G}"/>' for y in (12, 22, 32)) +
    f'<rect x="21" y="44" width="20" height="8" rx="1.5" fill="{B}"/>'
    f'<rect x="21" y="44" width="20" height="2.5" rx="1.2" fill="{light(B,0.3)}"/>'
    f'<rect x="24" y="48" width="9" height="1.8" rx="0.9" fill="{PAPER}" opacity="0.85"/>')

# ======================================================================
# Bin (unchanged)
# ======================================================================
def bin_body():
    return (f'<path d="M15,22 H49 L46,56 Q45.6,59 42.5,59 H21.5 Q18.4,59 18,56 Z" fill="{GR3}"/>'
            f'<path d="M15,22 H24 L23,59 H21.5 Q18.4,59 18,56 Z" fill="{GR2}"/>'
            f'<rect x="26" y="28" width="2.4" height="24" rx="1.2" fill="{GR4}"/><rect x="32" y="28" width="2.4" height="24" rx="1.2" fill="{GR4}"/><rect x="38" y="28" width="2.4" height="24" rx="1.2" fill="{GR4}"/>')
lid = f'<rect x="11" y="15" width="42" height="5" rx="2.5" fill="{GR1}"/><rect x="26" y="10" width="12" height="6" rx="2" fill="{GR1}"/>'
svg("bin-empty", "Bin", bin_body() + lid)
svg("bin-full", "Bin (full)",
    f'<circle cx="24" cy="21" r="6" fill="{Y}"/><circle cx="34" cy="18" r="6.5" fill="{B}"/><circle cx="43" cy="22" r="5" fill="{R}"/><path d="M27,22 L33,12 L38,22 Z" fill="{G}"/>'
    + bin_body() + f'<g transform="rotate(-24 12 20)">{lid}</g>')

# ======================================================================
# Documents: each type its own object
# ======================================================================
def sheet(path, fill=PAPER, edge="#7d7a72"):
    return f'<path d="{path}" fill="{edge}" transform="translate(1.4,1.6)"/><path d="{path}" fill="{fill}"/>'

# Any file: a sheet with a dog-ear
SHEET = "M14,5 H40 L50,15 V56 Q50,59 47,59 H17 Q14,59 14,56 V8 Q14,5 17,5 Z"
def dogear(c=PAPER2): return f'<path d="M40,5 L50,15 H43 Q40,15 40,12 Z" fill="{c}"/>'
svg("doc-generic", "Document", sheet(SHEET) + dogear() + lines_at([(14, 14), (20, 22), (26, 18)], 19, PAPER2))

# Text: a page with a purple drop capital, its corner curling up
CURL = "M14,5 H47 Q50,5 50,8 V46 L37,59 H17 Q14,59 14,56 V8 Q14,5 17,5 Z"
svg("doc-text", "Text file",
    sheet(CURL) +
    f'<rect x="18.5" y="10" width="11" height="11" rx="2" fill="{P}"/>'
    f'<path d="M20.8,19 L24,11.6 L27.2,19 H25.3 L24.7,17.4 H23.3 L22.7,19 Z M23.8,15.8 H24.2 L24,15.2 Z" fill="{PAPER}"/>'
    + lines_at([(11, 13), (15.5, 13), (19.5, 13)], 32.5) + lines_at([(24.5, 27), (29, 27), (33.5, 27), (38, 20), (44, 27), (48.5, 17)], 18.5) +
    f'<path d="M37,59 L50,46 L41,47 Q38,47 38,50 Z" fill="{PAPER3}"/>'
    f'<path d="M38,50 Q38,47 41,47 L50,46 L39,57 Z" fill="{PAPER2}"/>')

# BASIC listing: green-bar printer paper, holes down both sides, folded at the foot
GB = "#cfe8c4"
listing = "".join(f'<rect x="19" y="{y}" width="26" height="5" fill="{GB}"/>' for y in (8, 18, 28, 38))
holes = "".join(f'<circle cx="{x}" cy="{y}" r="1.1" fill="#101016"/>' for x in (16, 48) for y in range(8, 52, 5))
code = ""
for y, w in [(9.4, 14), (14.4, 18), (19.4, 10), (24.4, 16), (29.4, 12), (34.4, 18), (39.4, 8), (44.4, 14)]:
    code += f'<rect x="20" y="{y}" width="4" height="2" rx="0.6" fill="{dark(G,0.25)}"/><rect x="26" y="{y}" width="{w}" height="2" rx="0.6" fill="{GR4}"/>'
svg("doc-basic", "BASIC program",
    sheet("M13,4 H51 V50 H13 Z", "#fbfbf4") +
    f'<path d="M13,50 H51 L55,58 H9 Z" fill="{PAPER2}"/><path d="M9,58 H55 V60 H9 Z" fill="{PAPER3}"/>'
    f'<rect x="18.4" y="4" width="0.6" height="46" fill="{PAPER2}"/><rect x="45" y="4" width="0.6" height="46" fill="{PAPER2}"/>'
    + listing + holes + code)

# Picture: two instant photos, one on the other
def photo(sky, sun, land):
    return (f'<rect x="-14" y="-17" width="28" height="34" rx="1.5" fill="#7d7a72" transform="translate(1.2,1.4)"/>'
            f'<rect x="-14" y="-17" width="28" height="34" rx="1.5" fill="#fbfbf4"/>'
            f'<clipPath id="pic{sky[1:]}"><rect x="-11" y="-14" width="22" height="22"/></clipPath>'
            f'<g clip-path="url(#pic{sky[1:]})"><rect x="-11" y="-14" width="22" height="22" fill="{sky}"/>'
            f'<circle cx="4.5" cy="-7" r="3.6" fill="{sun}"/>'
            f'<path d="M-12,4 Q-5,-4 1,2 Q6,-2 12,1 V9 H-12 Z" fill="{land}"/>'
            f'<path d="M-12,7 Q0,1 12,6 V9 H-12 Z" fill="{dark(land,0.2)}"/></g>')
svg("doc-picture", "Picture",
    f'<g transform="translate(38,28) rotate(12)">{photo("#7a4a9e", O, P)}</g>'
    f'<g transform="translate(27,36) rotate(-8)">{photo(light(B,0.45), Y, G)}</g>')

# Sound: a cassette with a red label
reel = lambda x: (f'<circle cx="{x}" cy="31" r="5" fill="#f3f2ec"/><circle cx="{x}" cy="31" r="3" fill="{GR4}"/>'
                  + "".join(f'<rect x="{x-0.6}" y="27.4" width="1.2" height="2" fill="#f3f2ec" transform="rotate({a} {x} 31)"/>' for a in (0, 60, 120, 180, 240, 300)))
svg("doc-sound", "Sound",
    f'<rect x="5" y="13" width="56" height="38" rx="4" fill="#101016" transform="translate(0,1.6)"/>'
    f'<rect x="4" y="12" width="56" height="38" rx="4" fill="{GR5}"/>'
    f'<circle cx="8" cy="16" r="1.2" fill="{GR4}"/><circle cx="56" cy="16" r="1.2" fill="{GR4}"/><circle cx="8" cy="46" r="1.2" fill="{GR4}"/><circle cx="56" cy="46" r="1.2" fill="{GR4}"/>'
    f'<rect x="10" y="16" width="44" height="25" rx="2.5" fill="{R}"/>'
    f'<rect x="10" y="16" width="44" height="5" rx="2.5" fill="{light(R,0.35)}"/><rect x="10" y="19" width="44" height="2" fill="{R}"/>'
    f'<rect x="14" y="17.5" width="20" height="2" rx="1" fill="{PAPER}"/>'
    f'<rect x="18" y="25" width="28" height="12" rx="6" fill="#101016"/>' + reel(24) + reel(40) +
    f'<rect x="28.5" y="28" width="7" height="6" fill="#3a2a24"/>'
    f'<path d="M16,50 L19,42 H45 L48,50 Z" fill="#2a2a34"/>'
    f'<circle cx="24" cy="46.5" r="1.4" fill="#101016"/><circle cx="40" cy="46.5" r="1.4" fill="#101016"/><rect x="30" y="45" width="4" height="3" fill="#101016"/>')

# Settings: a blue card of switches
def switch(y, on):
    kx = 44.5 if on else 37.5
    return (f'<rect x="19" y="{y+2}" width="12" height="2.4" rx="1.2" fill="{GR2}"/>'
            f'<rect x="34" y="{y}" width="14" height="7" rx="3.5" fill="{B if on else GR2}"/>'
            f'<circle cx="{kx}" cy="{y+3.5}" r="2.6" fill="#ffffff"/>')
svg("doc-settings", "Settings file",
    sheet("M14,5 H50 Q53,5 53,8 V56 Q53,59 50,59 H14 Q11,59 11,56 V8 Q11,5 14,5 Z") +
    f'<path d="M11,8 Q11,5 14,5 H50 Q53,5 53,8 V15 H11 Z" fill="{B}"/>'
    f'<circle cx="17" cy="10" r="2" fill="{light(B,0.5)}"/><rect x="22" y="9" width="16" height="2.4" rx="1.2" fill="{light(B,0.5)}"/>'
    + switch(20, True) + switch(30, False) + switch(40, True) + switch(50 - 1, False))

# Log Viewer (Paul's pick, sketch B, 7 Dec 2026): a dark log with grey
# lines and a yellow warning, and a magnifying glass over a red line. The
# lens is a rounded square, as round shapes are for people's pictures.
svg("app-logviewer", "Log Viewer", '''<rect x="7" y="7" width="49" height="47" rx="5" fill="#1c1c24"/><rect x="4" y="4" width="49" height="47" rx="5" fill="#3a3a46"/><rect x="4" y="4" width="49" height="3" rx="1.5" fill="#5a5a6a"/><rect x="9" y="12" width="20" height="3" rx="1.5" fill="#9aa0a8"/><rect x="9" y="19" width="30" height="3" rx="1.5" fill="#9aa0a8"/><rect x="9" y="26" width="14" height="3" rx="1.5" fill="#FDB827"/><rect x="9" y="33" width="24" height="3" rx="1.5" fill="#9aa0a8"/><rect x="9" y="40" width="18" height="3" rx="1.5" fill="#9aa0a8"/><path d="M45,47 L50,42 L61,53 Q62,54 61,55 L58,58 Q57,59 56,58 Z" fill="#963D97"/><rect x="26" y="20" width="27" height="27" rx="9" fill="#9aa0a8"/><rect x="30" y="24" width="19" height="19" rx="6" fill="#f3f2ec"/><rect x="33" y="31" width="13" height="5" rx="2.5" fill="#E03A3E"/><rect x="30" y="24" width="19" height="3" rx="1.5" fill="#ffffff" opacity="0.6"/>''')

print("ok")
