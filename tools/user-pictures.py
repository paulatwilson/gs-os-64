#!/usr/bin/env python3
"""Draw the 20 user pictures: one SVG file each, plus a preview page.

Usage: tools/user-pictures.py <folder>
"""
import random, sys, os, re

OUT_DIR = sys.argv[1]
os.makedirs(OUT_DIR, exist_ok=True)

GREEN, YELLOW, ORANGE, RED, PURPLE, BLUE = "#61BB46", "#FDB827", "#F5821F", "#E03A3E", "#963D97", "#009DDC"
NAVY = "#1d1d2b"
RAINBOW = [GREEN, YELLOW, ORANGE, RED, PURPLE, BLUE]
BEIGE, BEIGE_D = "#e8dcc0", "#cfc2a4"


def r(x, y, w, h, fill, rx=0, extra=""):
    return f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}" rx="{rx}" fill="{fill}" {extra}/>'


def c(x, y, rad, fill, extra=""):
    return f'<circle cx="{x:.2f}" cy="{y:.2f}" r="{rad}" fill="{fill}" {extra}/>'


def p(d, fill, extra=""):
    return f'<path d="{d}" fill="{fill}" {extra}/>'


def keys(rows, fill, h=3.4, gap=1.2, rx=0.8):
    out = []
    for y, x0, x1, n in rows:
        w = (x1 - x0 - gap * (n - 1)) / n
        for i in range(n):
            out.append(r(x0 + i * (w + gap), y, w, h, fill, rx))
    return "".join(out)


def pixels(grid, x0, y0, size, colours):
    out = []
    for j, row in enumerate(grid):
        for i, ch in enumerate(row):
            if ch in colours:
                out.append(r(x0 + i * size, y0 + j * size, size + 0.4, size + 0.4, colours[ch]))
    return "".join(out)


# ---------------------------------------------------------------- pictures
def compact_ii():
    snow, snow_d, snow_dd = "#f3f2ec", "#d9d7cf", "#bdbab0"
    s = r(29, 8, 42, 34, snow, 5) + r(29, 37, 42, 5, snow_d, 3)
    s += r(34, 12, 32, 22, "#0d2410", 3)
    for y, w in [(15.5, 16), (19.5, 22), (23.5, 10), (27.5, 18)]:
        s += r(37, y, w, 2, "#5dff7a", 0.5)
    s += p("M40,42 H60 L64,49 H36 Z", snow_d)
    s += p("M20,47 H80 L82,52 H18 Z", snow_dd)
    s += r(40, 48, 20, 2, "#8f8c83", 1)
    s += p("M18,52 H82 L88,72 H12 Z", snow)
    s += p("M21,54.5 H79 L83.5,69.5 H16.5 Z", snow_dd)
    s += keys([(56, 23, 77, 11), (60.5, 21.5, 78.5, 11), (65, 20, 80, 11)], snow, h=3.2, gap=1.1)
    s += p("M12,72 H88 V77 Q88,80 85,80 H15 Q12,80 12,77 Z", snow_d)
    s += r(15, 74, 40, 1, snow_dd, 0.5) + r(15, 76.5, 40, 1, snow_dd, 0.5)
    return BLUE, s


def rainbow_fruit():
    shape = "M50,34 C42,27 24,28 23,46 C22,63 34,83 44,81 C47,80 48,79 50,79 C52,79 53,80 56,81 C66,83 78,63 77,46 C76,28 58,27 50,34 Z"
    s = f'<clipPath id="fruit"><path d="{shape}"/></clipPath><g clip-path="url(#fruit)">'
    for i, col in enumerate(RAINBOW):
        s += r(10, 28 + i * 9, 80, 9.2, col)
    s += "</g>"
    s += '<path d="M50,34 Q49,26 54,19" stroke="#6b4a2b" stroke-width="3.2" stroke-linecap="round" fill="none"/>'
    s += p("M53,26 Q58,15 70,17 Q64,29 53,26 Z", "#3f8f2c")
    return NAVY, s


def wedge():
    s = p("M22,30 H78 L82,40 H18 Z", "#3a3a42")
    s += p("M18,40 H82 L88,66 H12 Z", "#2b2b30")
    s += p("M12,66 H88 V72 Q88,74 86,74 H14 Q12,74 12,72 Z", "#17171b")
    s += keys([(43, 22, 78, 10), (48.5, 20, 80, 10), (54, 18, 82, 10)], "#c9c9cf")
    s += r(32, 60, 36, 3.4, "#c9c9cf", 0.8)
    s += r(72, 60, 9, 3.4, ORANGE, 0.8)
    s += c(25, 35, 1.4, RED)
    return YELLOW, s


def breadbox():
    s = p("M12,74 L17,50 Q19,42 28,42 H72 Q81,42 83,50 L88,74 Q88,79 83,79 H17 Q12,79 12,74 Z", "#8a7a64")
    s += p("M22,49 H78 L83,71 H17 Z", "#6e604c")
    s += keys([(51.5, 24, 76, 10), (56.5, 22.5, 77.5, 10), (61.5, 21, 79, 10)], "#3b332a", h=3.6)
    s += r(32, 66.5, 36, 3.4, "#3b332a", 0.8)
    s += r(80.5, 52, 0.01, 0.01, "none")
    s += c(76, 45.5, 1.4, RED)
    return PURPLE, f'<g transform="translate(0 -10)">{s}</g>'


def rubber_keys():
    slab = "M16,42 H84 L88,72 H12 Z"
    s = p(slab, "#1c1c1f") + p("M12,72 H88 V75 H12 Z", "#0f0f12")
    s += f'<clipPath id="slab"><path d="{slab}"/></clipPath><g clip-path="url(#slab)">'
    for i, col in enumerate([RED, YELLOW, GREEN, BLUE]):
        x = 64 + i * 4.2
        s += p(f"M{x},76 L{x + 4.2},76 L{x + 22.2},42 L{x + 18},42 Z", col)
    s += "</g>"
    s += keys([(46, 19, 66, 8), (51.5, 18.2, 65, 8), (57, 17.4, 64, 8), (62.5, 16.6, 63, 7)], "#9aa0a8", h=3.6, gap=1.6, rx=1.2)
    return GREEN, f'<g transform="translate(0 -7)">{s}</g>'


SEGMENTS = {  # a b c d e f g
    "3": "abcdg", "1": "bc", "4": "bcfg", "2": "abdeg",
}


def digit(x, y, ch, col):
    w, h, t = 4.2, 8.4, 1.1
    parts = {
        "a": (x, y, w, t), "g": (x, y + h / 2 - t / 2, w, t), "d": (x, y + h - t, w, t),
        "f": (x, y, t, h / 2), "e": (x, y + h / 2, t, h / 2),
        "b": (x + w - t, y, t, h / 2), "c": (x + w - t, y + h / 2, t, h / 2),
    }
    return "".join(r(*parts[sgm], col, 0.3) for sgm in SEGMENTS[ch])


def calculator():
    s = r(28, 14, 44, 72, "#2d2d33", 6) + r(28, 80, 44, 6, "#1f1f24", 3)
    s += r(33, 20, 34, 14, "#140404", 2)
    for i, ch in enumerate("3141"):
        s += digit(38 + i * 6.6, 23, ch, "#ff3b30")
    s += r(43.2, 30.4, 1.1, 1.1, "#ff3b30")
    for row in range(5):
        for col in range(4):
            fill = "#c9c9cf"
            if col == 3:
                fill = ORANGE if row < 4 else RED
            if row == 0 and col < 3:
                fill = "#6b6b74"
            s += r(33.5 + col * 8.6, 39 + row * 8, 7, 6, fill, 1.4)
    return BLUE, s


def mainframe():
    s = r(14, 20, 34, 62, "#1f4fa8", 2) + r(14, 20, 34, 5, "#2f66cc", 2)
    s += r(19, 28, 24, 42, "#13336e", 2)
    for cy in (38, 59):
        s += c(31, cy, 9, "#d8dde5") + c(31, cy, 6.5, "#3b3b44") + c(31, cy, 2.6, "#d8dde5")
    s += r(52, 20, 34, 62, "#2a62c9", 2) + r(52, 20, 34, 5, "#3d78e0", 2)
    rng = random.Random(7)
    lights = [RED, YELLOW, GREEN, "#ffffff", "#13336e"]
    for row in range(5):
        for col in range(5):
            s += c(58 + col * 5.6, 32 + row * 5.6, 1.7, rng.choice(lights))
    s += r(57, 62, 24, 3, "#13336e", 1) + r(57, 68, 24, 3, "#13336e", 1)
    s += r(10, 82, 80, 4, "#0f2a5c", 1)
    return RED, s


def cassette():
    s = r(13, 26, 74, 50, "#2b2b30", 5)
    s += r(19, 31, 62, 30, "#f2ead8", 2)
    s += r(19, 34, 62, 3.4, RED) + r(19, 38.4, 62, 3.4, ORANGE)
    s += r(32, 44, 36, 13, "#3a2e28", 6.5)
    s += r(38, 49, 24, 3.5, "#5a3d2c")
    for x in (39, 61):
        s += c(x, 50.5, 5, "#e9e4d8") + c(x, 50.5, 2.4, "#2b2b30")
    s += p("M28,76 L32,64 H68 L72,76 Z", "#3a3a42")
    s += c(37, 70.5, 1.8, "#17171b") + c(63, 70.5, 1.8, "#17171b")
    return BLUE, s


def cartridge():
    s = r(26, 16, 48, 66, "#6b6b74", 4)
    for y in (20, 23.5, 27):
        s += r(32, y, 36, 1.6, "#55555d", 0.8)
    s += r(31, 32, 38, 34, "#f2ead8", 2)
    for i, col in enumerate(RAINBOW):
        s += r(31, 52 + i * 2.2, 38, 2.3, col)
    star = "M50,35 L52.6,41 L59,41.4 L54,45.6 L55.7,51.6 L50,48.2 L44.3,51.6 L46,45.6 L41,41.4 L47.4,41 Z"
    s += p(star, NAVY)
    s += r(32, 82, 36, 7, "#2f7a3a", 1)
    for i in range(8):
        s += r(34 + i * 4.2, 83.5, 2.6, 5.5, "#e0b84a", 0.4)
    return RED, s


def punch_card():
    rng = random.Random(3)
    s = '<g transform="rotate(-8 50 50)">'
    s += p("M27,28 H84 V74 H16 V39 Z", "#f2e6c4")
    s += r(16, 30.5, 68, 0.01, "none")
    for col in range(16):
        x = 21 + col * 3.8
        for row in range(7):
            if rng.random() < 0.28 and not (x < 30 and row < 2):
                s += r(x, 36 + row * 5.2, 1.6, 3.4, PURPLE, 0.3)
    s += "</g>"
    return PURPLE, s


def alien():
    grid = [
        ".....X.....",
        "....XXX....",
        "..XXXXXXX..",
        ".XX.XXX.XX.",
        "XXXXXXXXXXX",
        "X.XXXXXXX.X",
        "X.X.....X.X",
        "...XX.XX...",
    ]
    return NAVY, pixels(grid, 17, 26, 6, {"X": GREEN})


def ghost():
    grid = [
        "....XXXX....",
        "..XXXXXXXX..",
        ".XXXXXXXXXX.",
        ".XXEEXXEEXX.",
        "XXXEEXXEEXXX",
        "XXXXXXXXXXXX",
        "XPPXXEEXXPPX",
        "XXXXXEEXXXXX",
        "XXXXXXXXXXXX",
        "XX.XXX.XXX.X",
        "X...X...X..X",
    ]
    return "#3b3f9e", pixels(grid, 20, 21, 5, {"X": "#f4f1ff", "E": NAVY, "P": "#ff9ecb"})


def turtle():
    s = '<path d="M6,82 Q24,90 30,76 Q36,63 45,63" stroke="#1d1d2b" stroke-width="2.6" stroke-linecap="round" fill="none"/>'
    s += '<g transform="translate(54 46) rotate(30)">'
    for x, y in [(-12, -10), (12, -10), (-12, 11), (12, 11)]:
        s += f'<ellipse cx="{x}" cy="{y}" rx="5" ry="6" fill="#8fd16a"/>'
    s += c(0, -21, 6.5, "#8fd16a") + c(-2.4, -23, 1.1, NAVY) + c(2.4, -23, 1.1, NAVY)
    s += p("M-2.5,17 L0,23 L2.5,17 Z", "#8fd16a")
    s += '<ellipse cx="0" cy="0" rx="14" ry="17.5" fill="#2f7a2a"/>'
    s += p("M0,-7 L6,-3.5 L6,3.5 L0,7 L-6,3.5 L-6,-3.5 Z", GREEN)
    for ang in range(0, 360, 60):
        s += f'<g transform="rotate({ang})">{p("M-4,-15.5 L4,-15.5 L5,-10 L0,-8.5 L-5,-10 Z", GREEN)}</g>'
    s += "</g>"
    return YELLOW, s


def red_led():
    s = c(50, 38, 24, RED, 'opacity="0.22"') + c(50, 36, 14, "#ff6a5f", 'opacity="0.35"')
    s += '<path d="M45,62 V92 M55,62 V72 L59,77 V92" stroke="#c9ced4" stroke-width="3" fill="none" stroke-linecap="round" stroke-linejoin="round"/>'
    body = "M38,60 V36 Q38,20 50,20 Q62,20 62,36 V60 Z"
    s += p(body, "#ff3b30")
    s += p("M43,58 V46 H49 L47,50 V58 Z", "#a8161a", 'opacity="0.55"')
    s += r(52, 44, 3, 14, "#a8161a", 0.8, 'opacity="0.55"')
    s += '<path d="M42,54 V36 Q42,26 48,24" stroke="#ffffff" stroke-width="2.4" fill="none" opacity="0.6" stroke-linecap="round"/>'
    s += r(35, 58, 30, 6, "#c4221f", 1.5)
    return BLUE, s


def vacuum_tube():
    s = c(50, 46, 28, ORANGE, 'opacity="0.16"')
    glass = "M35,72 V40 Q35,18 50,16 Q65,18 65,40 V72 Z"
    s += p(glass, "#bfe3f0", 'opacity="0.28"')
    s += '<ellipse cx="50" cy="22" rx="8" ry="3" fill="#c0c6cc"/>'
    s += r(41, 32, 18, 30, "#6b6b74", 1.5) + r(44, 34, 12, 26, "#4a4a52", 1)
    s += '<path d="M47,58 L47,40 L50,36 L53,40 L53,58" stroke="#FDB827" stroke-width="2" fill="none" stroke-linejoin="round"/>'
    s += c(50, 47, 9, "#FDB827", 'opacity="0.25"')
    s += p(glass, "none", 'stroke="#e6f6fc" stroke-width="1.6"')
    s += '<path d="M39,66 V40 Q39,25 46,21" stroke="#ffffff" stroke-width="2" fill="none" opacity="0.55" stroke-linecap="round"/>'
    s += r(33, 70, 34, 12, "#2b2b30", 3)
    for x in (40, 46.5, 53.5, 60):
        s += r(x - 1, 82, 2, 8, "#c0c6cc", 0.5)
    return NAVY, s


def ceramic_ic():
    s = '<g transform="rotate(-12 50 50)">'
    for i in range(8):
        x = 26.5 + i * 6.3
        s += r(x, 24, 3, 10, "#c0c6cc", 0.6) + r(x, 66, 3, 10, "#c0c6cc", 0.6)
    s += r(22, 31, 56, 38, "#e8e2d4", 3) + r(22, 64, 56, 5, "#cfc8b6", 2)
    s += c(22, 50, 4, "#cfc8b6")
    s += r(39, 39, 22, 22, "#c8952e", 1.5) + r(41, 41, 18, 18, "#e8b94a", 1)
    s += r(42.5, 42.5, 15, 3, "#f6d77d", 1)
    s += c(28, 60, 1.6, "#8a826e")
    s += "</g>"
    return BLUE, s


def transistor():
    s = '<path d="M42,58 V72 L36,90 M50,58 V90 M58,58 V72 L64,90" stroke="#c9ced4" stroke-width="3" fill="none" stroke-linecap="round" stroke-linejoin="round"/>'
    s += p("M34,60 V32 Q34,16 50,16 Q66,16 66,32 V60 Q66,62 64,62 H36 Q34,62 34,60 Z", "#1f1f24")
    s += r(38, 24, 24, 36, "#2e2e35", 3)
    for y, w in [(32, 16), (37, 12), (42, 14)]:
        s += r(42, y, w, 2, "#8a8a94", 1)
    return ORANGE, s


def classic_mac():
    s = r(28, 12, 44, 68, BEIGE, 6) + r(28, 74, 44, 6, BEIGE_D, 3)
    s += r(32, 16, 36, 34, BEIGE_D, 4)
    s += r(35, 19, 30, 27, "#f8f8f2", 2)
    s += r(35, 19, 30, 3, "#2b2b30", 1)
    s += r(40, 27, 18, 14, "#f8f8f2", 0.5, 'stroke="#2b2b30" stroke-width="1"')
    s += r(40, 27, 18, 3, "#2b2b30", 0.5)
    s += r(48, 59, 18, 2.6, "#5a5446", 1.3)
    for i, col in enumerate(RAINBOW):
        s += r(34, 57 + i * 1, 5, 1.05, col)
    return RED, s


def mac_mouse():
    s = '<path d="M50,30 C50,14 30,24 26,6" stroke="#2b2b30" stroke-width="2.6" fill="none" stroke-linecap="round"/>'
    s += r(34, 28, 34, 50, BEIGE_D, 7) + r(32, 28, 34, 48, BEIGE, 7)
    s += r(36, 32, 26, 15, BEIGE_D, 3) + r(37, 33, 24, 12, "#ddd0b0", 2.5)
    return PURPLE, s


def joystick():
    s = r(16, 56, 68, 28, "#151519", 5)
    s += r(16, 56, 68, 9, "#2b2b30", 5)
    s += r(16, 72, 68, 3.4, ORANGE)
    s += '<ellipse cx="28" cy="60" rx="7" ry="3.4" fill="#a8262a"/>'
    s += '<ellipse cx="28" cy="58.6" rx="7" ry="3.4" fill="#E03A3E"/>'
    s += '<ellipse cx="58" cy="60" rx="11" ry="4.2" fill="#3a3a42"/>'
    s += '<g transform="rotate(12 58 60)">'
    s += r(54.5, 20, 7, 41, "#1d1d22", 3.5) + r(56, 23, 1.8, 34, "#55555d", 0.9)
    s += "</g>"
    return YELLOW, s


PICTURES = [
    ("Compact computer (IIc style)", compact_ii), ("Rainbow-striped fruit", rainbow_fruit),
    ("Wedge keyboard computer", wedge), ("Breadbox computer", breadbox),
    ("Rubber-key computer", rubber_keys), ("Pocket calculator", calculator),
    ("Big blue mainframe", mainframe), ("Cassette tape", cassette),
    ("Game cartridge", cartridge), ("Punch card", punch_card),
    ("Space invader", alien), ("8-bit ghost", ghost),
    ("LOGO turtle", turtle), ("Red LED", red_led),
    ("Vacuum tube", vacuum_tube), ("Ceramic IC", ceramic_ic),
    ("Transistor", transistor), ("Classic Mac", classic_mac),
    ("Classic Mac mouse", mac_mouse), ("Joystick", joystick),
]


def svg(n, bg, body, size):
    cid = f"c{n}s{size}"
    body = body.replace('id="fruit"', f'id="fruit{cid}"').replace("url(#fruit)", f"url(#fruit{cid})")
    body = body.replace('id="slab"', f'id="slab{cid}"').replace("url(#slab)", f"url(#slab{cid})")
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100" width="{size}" height="{size}">'
            f'<clipPath id="{cid}"><circle cx="50" cy="50" r="48"/></clipPath>'
            f'<circle cx="50" cy="50" r="48" fill="{bg}"/><g clip-path="url(#{cid})">{body}</g></svg>')


cards = []
for n, (name, fn) in enumerate(PICTURES, 1):
    bg, body = fn()
    cards.append(f'<figure>{svg(n, bg, body, 150)}<div class="small">{svg(n, bg, body, 84)}</div>'
                 f'<figcaption>{n}. {name}</figcaption></figure>')

html = f"""<!DOCTYPE html><html lang="en-GB"><head><meta charset="utf-8"><title>User pictures</title>
<style>body{{background:#101016;color:#e6e6ee;font-family:Helvetica,Arial,sans-serif;margin:2rem auto;max-width:1100px;padding:0 1rem}}
.grid{{display:grid;grid-template-columns:repeat(auto-fill,minmax(240px,1fr));gap:1.5rem}}
figure{{margin:0;display:flex;align-items:center;gap:12px;flex-wrap:wrap}}figcaption{{width:100%;color:#a8a8b8}}
.small{{align-self:flex-end}}</style></head><body>
<h1>User pictures</h1><p style="color:#a8a8b8">Big, then the real login size (84 dots across).</p>
<div class="grid">{''.join(cards)}</div></body></html>"""

with open(os.path.join(OUT_DIR, "preview.html"), "w") as f:
    f.write(html)

for n, (name, fn) in enumerate(PICTURES, 1):
    bg, body = fn()
    slug = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")
    with open(os.path.join(OUT_DIR, f"{n:02d}-{slug}.svg"), "w") as f:
        f.write(svg(n, bg, body, 512).replace("<svg ", f"<svg role=\"img\" aria-label=\"{name}\" ", 1) + "\n")
print("wrote", len(PICTURES), "pictures to", OUT_DIR)
