#!/usr/bin/env python3
"""GS/OS 64 desktop backgrounds: eleven SVGs at 1920 by 1080.

Only what Ink's SVG reader draws: shapes, paths, transforms, clip paths,
fill and stroke with opacity. No gradients, patterns, text, dashes,
filters or even-odd fills.

    python3 make_backgrounds.py OUTDIR
"""
import math
import os
import random
import sys

W, H = 1920, 1080
BG = "#1c1c24"
PANEL = "#2c2c38"
G, Y, O, R, P, B = "#61bb46", "#fdb827", "#f5821f", "#e03a3e", "#963d97", "#009ddc"
RAINBOW = [G, Y, O, R, P, B]


def f(n):
    """A number, short."""
    s = f"{n:.1f}"
    return s[:-2] if s.endswith(".0") else s


def mix(a, b, t):
    """Colour a mixed toward b by t."""
    a = [int(a[i:i + 2], 16) for i in (1, 3, 5)]
    b = [int(b[i:i + 2], 16) for i in (1, 3, 5)]
    return "#" + "".join(f"{round(x + (y - x) * t):02x}" for x, y in zip(a, b))


def svg(name, label, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" '
            f'width="{W}" height="{H}" aria-label="{label}">\n'
            f'<title>{label}</title>\n<rect width="{W}" height="{H}" fill="{BG}"/>\n'
            + "\n".join(body) + "\n</svg>\n")


def bands(top, bottom, y0, y1, steps):
    """A smooth-looking sky out of flat bands (no gradients)."""
    out = []
    h = (y1 - y0) / steps
    for i in range(steps):
        out.append(f'<rect x="0" y="{f(y0 + i * h)}" width="{W}" height="{f(h + 1)}" '
                   f'fill="{mix(top, bottom, i / (steps - 1))}"/>')
    return out


def stars(rng, n, y_max, colour="#ffffff", big=0.08):
    out = []
    for _ in range(n):
        r = 2.6 if rng.random() < big else rng.choice([0.8, 1.1, 1.5])
        out.append(f'<circle cx="{f(rng.uniform(0, W))}" cy="{f(rng.uniform(0, y_max))}" '
                   f'r="{r}" fill="{colour}" fill-opacity="{f(rng.uniform(0.3, 0.9))}"/>')
    return out


def pixel_path(rows, x, y, px, char):
    """One path of square pixels where rows has char."""
    d = []
    for j, row in enumerate(rows):
        i = 0
        while i < len(row):
            if row[i] == char:
                k = i
                while k < len(row) and row[k] == char:
                    k += 1
                d.append(f"M{f(x + i * px)} {f(y + j * px)}h{f((k - i) * px)}v{f(px)}h{f(-(k - i) * px)}z")
                i = k
            else:
                i += 1
    return "".join(d)


def pixels(rows, x, y, px, colours):
    return [f'<path d="{pixel_path(rows, x, y, px, ch)}" fill="{c}"/>'
            for ch, c in colours.items() if any(ch in r for r in rows)]


# ---- 1. Rainbow Sunset ----

def rainbow_sunset():
    rng = random.Random(1)
    hz = 640
    out = bands("#121218", "#3a2244", 0, hz, 24)
    out += stars(rng, 140, hz - 200)
    cx, cy, r = 960, 560, 270
    out.append(f'<defs><clipPath id="sun"><circle cx="{cx}" cy="{cy}" r="{r}"/></clipPath></defs>')
    out.append(f'<circle cx="{cx}" cy="{cy}" r="{r + 40}" fill="{Y}" fill-opacity="0.06"/>')
    out.append(f'<circle cx="{cx}" cy="{cy}" r="{r + 18}" fill="{Y}" fill-opacity="0.08"/>')
    g = [f'<g clip-path="url(#sun)">']
    sun = [Y, Y, O, O, R, R, P, B]
    top = cy - r
    step = 2 * r / len(sun)
    for i, c in enumerate(sun):
        g.append(f'<rect x="{cx - r}" y="{f(top + i * step)}" width="{2 * r}" height="{f(step + 1)}" fill="{c}"/>')
    # gaps that widen toward the bottom, the old way
    for i in range(7):
        gy = cy + 10 + i * 34
        gh = 4 + i * 3.2
        g.append(f'<rect x="{cx - r}" y="{f(gy)}" width="{2 * r}" height="{f(gh)}" fill="{mix("#3a2244", BG, 0.3)}"/>')
    g.append("</g>")
    out += g
    # mountains
    for layer, (colour, base, amp, seed) in enumerate([("#26202e", hz, 150, 3), ("#1f1b27", hz, 90, 7)]):
        lr = random.Random(seed)
        pts = [(0, hz)]
        x = 0
        while x < W:
            x += lr.uniform(60, 160)
            far = abs(x - cx) / W
            pts.append((min(x, W), base - lr.uniform(0.2, 1) * amp * (0.35 + far * 1.4)))
        pts.append((W, hz))
        out.append(f'<polygon points="{" ".join(f(a) + "," + f(b) for a, b in pts)}" fill="{colour}"/>')
    out.append(f'<rect x="0" y="{hz}" width="{W}" height="{H - hz}" fill="#15131c"/>')
    out.append(f'<rect x="0" y="{hz}" width="{W}" height="3" fill="{P}"/>')
    # perspective grid
    vx = cx
    for i in range(-24, 25):
        x2 = vx + i * 150
        out.append(f'<line x1="{vx + i * 14}" y1="{hz}" x2="{x2}" y2="{H}" stroke="{P}" stroke-width="2" stroke-opacity="0.75"/>')
    yy = 0
    for i in range(1, 15):
        yy = hz + (H - hz) * (i / 14) ** 2.1
        out.append(f'<line x1="0" y1="{f(yy)}" x2="{W}" y2="{f(yy)}" stroke="{P}" stroke-width="{f(1 + i * 0.18)}" stroke-opacity="0.75"/>')
    return svg("rainbow-sunset", "Rainbow Sunset", out)


# ---- 2. Ribbon ----

def ribbon():
    out = []
    for gx in range(24, W, 48):
        for gy in range(24, H, 48):
            out.append(f'<circle cx="{gx}" cy="{gy}" r="1.6" fill="#ffffff" fill-opacity="0.06"/>')
    sw = 46
    for i, c in enumerate(RAINBOW):
        off = (i - 2.5) * sw
        d = (f"M-100 {f(980 + off)} C 400 {f(1000 + off)}, 700 {f(380 + off)}, 1060 {f(520 + off)} "
             f"S 1700 {f(120 + off)}, 2040 {f(140 + off)}")
        out.append(f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{sw + 1}"/>')
    # a faint echo behind
    for i, c in enumerate(RAINBOW):
        off = (i - 2.5) * 12
        d = (f"M-100 {f(300 + off)} C 300 {f(200 + off)}, 600 {f(560 + off)}, 1000 {f(240 + off)} "
             f"S 1600 {f(780 + off)}, 2040 {f(620 + off)}")
        out.insert(0, f'<path d="{d}" fill="none" stroke="{c}" stroke-width="13" stroke-opacity="0.22"/>')
    return svg("ribbon", "Ribbon", out)


# ---- 3. Night Shift ----

def night_shift():
    rng = random.Random(3)
    out = bands("#0f0f16", "#262036", 0, H, 30)
    out += stars(rng, 180, 560)
    # moon with a bite
    out.append(f'<circle cx="1560" cy="210" r="110" fill="{Y}" fill-opacity="0.08"/>')
    out.append('<circle cx="1560" cy="210" r="78" fill="#f3ecd2"/>')
    out.append('<circle cx="1595" cy="185" r="70" fill="#141320"/>')
    # three rows of buildings, back to front
    for row, (colour, low, high, lit, seed) in enumerate([
            ("#23202f", 300, 560, 0.10, 11), ("#2a2738", 220, 470, 0.18, 12), ("#1c1a26", 140, 380, 0.25, 13)]):
        lr = random.Random(seed)
        x = -20
        wins = {c: [] for c in RAINBOW + ["#f6e7a8"]}
        while x < W:
            bw = lr.choice([90, 110, 130, 150, 180])
            bh = lr.uniform(low, high)
            top = H - bh
            out.append(f'<rect x="{f(x)}" y="{f(top)}" width="{bw}" height="{f(bh)}" fill="{colour}"/>')
            if lr.random() < 0.3:      # a roof hut or aerial
                out.append(f'<rect x="{f(x + bw * 0.3)}" y="{f(top - 24)}" width="{f(bw * 0.3)}" height="24" fill="{colour}"/>')
            if lr.random() < 0.25:
                out.append(f'<rect x="{f(x + bw * 0.7)}" y="{f(top - 70)}" width="3" height="70" fill="{colour}"/>')
                out.append(f'<circle cx="{f(x + bw * 0.7 + 1.5)}" cy="{f(top - 72)}" r="4" fill="{R}"/>')
            for wy in range(int(top) + 18, H - 20, 30):
                for wx in range(int(x) + 14, int(x + bw) - 18, 24):
                    if lr.random() < lit:
                        c = lr.choice(["#f6e7a8"] * 5 + RAINBOW)
                        wins[c].append(f"M{wx} {wy}h12v16h-12z")
            x += bw + lr.choice([0, 0, 8, 16])
        for c, d in wins.items():
            if d:
                out.append(f'<path d="{"".join(d)}" fill="{c}" fill-opacity="{0.55 + row * 0.2}"/>')
    return svg("night-shift", "Night Shift", out)


# ---- 4. Floppy Shower ----

def floppy(x, y, s, angle, colour, opacity):
    # 90 by 94 disk, drawn around its centre
    o = f' fill-opacity="{opacity}"' if opacity < 1 else ""
    parts = [
        f'<path d="M-45 -47 H37 L45 -39 V47 H-45 Z" fill="{colour}"{o}/>',
        f'<rect x="-22" y="-47" width="44" height="30" fill="#c9ced6"{o}/>',
        f'<rect x="6" y="-42" width="9" height="20" fill="{colour}"{o}/>',
        f'<rect x="-32" y="-2" width="64" height="44" rx="2" fill="#f2f2ee"{o}/>',
        f'<rect x="-32" y="6" width="64" height="5" fill="{colour}"{o}/>',
        f'<rect x="-26" y="20" width="40" height="3" fill="#9aa0a8"{o}/>',
        f'<rect x="-26" y="29" width="30" height="3" fill="#9aa0a8"{o}/>',
        f'<rect x="-40" y="38" width="5" height="5" fill="{BG}"{o}/>',
    ]
    return (f'<g transform="translate({f(x)} {f(y)}) rotate({f(angle)}) scale({f(s)})">'
            + "".join(parts) + "</g>")


def floppy_shower():
    rng = random.Random(4)
    out = []
    placed = []
    for depth, (scale_lo, scale_hi, opacity, count) in enumerate(
            [(0.45, 0.6, 0.25, 40), (0.7, 0.9, 0.55, 24), (1.1, 1.5, 1.0, 14)]):
        for _ in range(count):
            for _try in range(40):
                x, y = rng.uniform(40, W - 40), rng.uniform(40, H - 40)
                s = rng.uniform(scale_lo, scale_hi)
                if all(math.hypot(x - a, y - b) > (s + t) * 62 for a, b, t in placed):
                    break
            placed.append((x, y, s))
            ang = rng.uniform(-35, 35)
            out.append(floppy(x, y, s, ang, rng.choice(RAINBOW), opacity))
            if depth == 2:              # motion streaks above the near ones
                for k in range(3):
                    out.append(f'<line x1="{f(x - 30 + k * 30)}" y1="{f(y - 80 * s - 20)}" '
                               f'x2="{f(x - 30 + k * 30)}" y2="{f(y - 80 * s - 70 - k * 10)}" '
                               f'stroke="#ffffff" stroke-opacity="0.18" stroke-width="3" stroke-linecap="round"/>')
    return svg("floppy-shower", "Floppy Shower", out)


# ---- 5. Circuit Board ----

def circuit_board():
    rng = random.Random(5)
    out = []
    step = 40
    cols, rows = W // step, H // step
    used = set()
    chips = []
    for _ in range(9):
        for _t in range(50):
            cw, ch = rng.choice([(4, 3), (5, 3), (6, 4), (3, 3), (8, 3)])
            cx, cy = rng.randrange(2, cols - cw - 2), rng.randrange(2, rows - ch - 2)
            cells = {(cx + i, cy + j) for i in range(-1, cw + 2) for j in range(-1, ch + 2)}
            if not cells & used:
                used |= cells
                chips.append((cx, cy, cw, ch))
                break
    traces = {"#353542": [], "lit": []}
    lit_traces = []
    leds = []
    for n in range(110):
        x, y = rng.randrange(1, cols), rng.randrange(1, rows)
        if (x, y) in used:
            continue
        pts = [(x, y)]
        d = rng.choice([(1, 0), (-1, 0), (0, 1), (0, -1)])
        for _ in range(rng.randrange(4, 22)):
            if rng.random() < 0.25:
                if d[0] == 0:
                    d = (rng.choice([1, -1]), d[1]) if rng.random() < 0.5 else (rng.choice([1, -1]), 0)
                else:
                    d = (d[0], rng.choice([1, -1])) if rng.random() < 0.5 else (0, rng.choice([1, -1]))
            nx, ny = x + d[0], y + d[1]
            if not (0 < nx < cols and 0 < ny < rows) or (nx, ny) in used:
                break
            x, y = nx, ny
            used.add((x, y))
            pts.append((x, y))
        if len(pts) < 3:
            continue
        p = "M" + " L".join(f"{a * step} {b * step}" for a, b in pts)
        if rng.random() < 0.16:
            lit_traces.append((p, rng.choice(RAINBOW), pts[-1]))
        else:
            traces["#353542"].append((p, pts[0], pts[-1]))
    for p, a, b in traces["#353542"]:
        out.append(f'<path d="{p}" fill="none" stroke="#353542" stroke-width="5" stroke-linejoin="round" stroke-linecap="round"/>')
    for p, a, b in traces["#353542"]:
        for (cx, cy) in (a, b):
            out.append(f'<circle cx="{cx * step}" cy="{cy * step}" r="8" fill="#353542"/>')
            out.append(f'<circle cx="{cx * step}" cy="{cy * step}" r="3.5" fill="{BG}"/>')
    for p, c, end in lit_traces:
        out.append(f'<path d="{p}" fill="none" stroke="{c}" stroke-width="12" stroke-opacity="0.12" stroke-linejoin="round" stroke-linecap="round"/>')
        out.append(f'<path d="{p}" fill="none" stroke="{c}" stroke-width="4" stroke-linejoin="round" stroke-linecap="round"/>')
        ex, ey = end[0] * step, end[1] * step
        for rr, op in ((26, 0.08), (17, 0.16), (10, 1)):
            out.append(f'<circle cx="{ex}" cy="{ey}" r="{rr}" fill="{c}" fill-opacity="{op}"/>')
        out.append(f'<circle cx="{ex - 3}" cy="{ey - 3}" r="3" fill="#ffffff" fill-opacity="0.8"/>')
    for cx, cy, cw, ch in chips:
        x, y, w, h = cx * step, cy * step, cw * step, ch * step
        pins = []
        for i in range(cw * 2 - 1):
            px = x + 12 + i * (w - 24) / max(1, cw * 2 - 2)
            pins.append(f"M{f(px - 4)} {y - 12}h8v12h-8z M{f(px - 4)} {y + h}h8v12h-8z")
        out.append(f'<path d="{"".join(pins)}" fill="#9aa0a8"/>')
        out.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="4" fill="#0f0f14"/>')
        out.append(f'<rect x="{x + 3}" y="{y + 3}" width="{w - 6}" height="3" fill="#ffffff" fill-opacity="0.06"/>')
        out.append(f'<circle cx="{x + 14}" cy="{y + 14}" r="4" fill="#2c2c38"/>')
        if rng.random() < 0.6:         # a little six-colour stripe on the lid
            for i, c in enumerate(RAINBOW):
                out.append(f'<rect x="{x + w - 46}" y="{y + h - 28 + i * 3}" width="30" height="3" fill="{c}"/>')
    return svg("circuit-board", "Circuit Board", out)


# ---- 6. Ringed Planets ----

def ringed_planets():
    rng = random.Random(6)
    out = stars(rng, 380, H, big=0.04)
    # a faint band of the galaxy
    for i in range(5):
        out.append(f'<ellipse cx="900" cy="420" rx="{1300 - i * 180}" ry="{140 - i * 22}" '
                   f'transform="rotate(-18 900 420)" fill="{P}" fill-opacity="0.05"/>')
    cx, cy, r = 1380, 690, 250
    tilt = -16
    out.append(f'<defs><clipPath id="front"><rect x="0" y="{cy}" width="{W}" height="{H}" '
               f'transform="rotate({tilt} {cx} {cy})"/></clipPath>'
               f'<clipPath id="ball"><circle cx="{cx}" cy="{cy}" r="{r}"/></clipPath></defs>')
    rings = []
    for i, c in enumerate(reversed(RAINBOW)):
        rx, ry = 520 - i * 24, 120 - i * 5.5
        rings.append(f'<ellipse cx="{cx}" cy="{cy}" rx="{f(rx)}" ry="{f(ry)}" fill="none" '
                     f'stroke="{c}" stroke-width="18" transform="rotate({tilt} {cx} {cy})"/>')
    out += rings
    out.append(f'<circle cx="{cx}" cy="{cy}" r="{r + 26}" fill="{B}" fill-opacity="0.07"/>')
    out.append(f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="#2f3f8a"/>')
    ball = [f'<g clip-path="url(#ball)">']
    for i, (c, yy, hh) in enumerate([("#3a52a8", -170, 60), ("#25336e", -80, 34), ("#4a64c0", -20, 70),
                                     ("#25336e", 80, 28), ("#3a52a8", 140, 50)]):
        ball.append(f'<rect x="{cx - r}" y="{cy + yy}" width="{2 * r}" height="{hh}" '
                    f'transform="rotate({tilt} {cx} {cy})" fill="{c}"/>')
    ball.append(f'<circle cx="{cx + 90}" cy="{cy + 90}" r="{r}" fill="#000000" fill-opacity="0.35"/>')
    ball.append("</g>")
    out += ball
    out.append(f'<g clip-path="url(#front)">' + "".join(rings) + "</g>")
    # little moons and a far planet
    out.append(f'<circle cx="420" cy="260" r="70" fill="{O}"/>')
    out.append('<circle cx="445" cy="285" r="70" fill="#000000" fill-opacity="0.3"/>')
    out.append(f'<circle cx="395" cy="240" r="14" fill="#ffffff" fill-opacity="0.18"/>')
    out.append(f'<circle cx="860" cy="860" r="34" fill="{G}"/>')
    out.append('<circle cx="872" cy="872" r="34" fill="#000000" fill-opacity="0.3"/>')
    out.append(f'<circle cx="1000" cy="200" r="14" fill="{R}"/>')
    # a little rocket, flat, heading off
    out.append('<g transform="translate(300 820) rotate(35)">'
               f'<path d="M0 -60 C18 -40 18 0 14 30 H-14 C-18 0 -18 -40 0 -60 Z" fill="#e8e8ee"/>'
               f'<circle cx="0" cy="-20" r="8" fill="{B}"/>'
               f'<path d="M-14 10 L-28 36 L-12 30 Z M14 10 L28 36 L12 30 Z" fill="{R}"/>'
               f'<path d="M-9 32 L0 70 L9 32 Z" fill="{Y}"/><path d="M-5 32 L0 54 L5 32 Z" fill="{O}"/>'
               '</g>')
    return svg("ringed-planets", "Ringed Planets", out)


# ---- 7. Desktop Quilt ----

MOTIFS = [
    ["..##..##..", ".########.", "##########", "##########", ".########.", "..######..", "...####...", "....##...."],
    ["....##....", "....##....", "...####...", "##########", ".########.", "..######..", ".###..###.", ".##....##."],
    ["##..##..##", "##..##..##", "..##..##..", "..##..##..", "##..##..##", "##..##..##", "..##..##..", "..##..##.."],
    ["....##....", "...####...", "..######..", ".########.", ".########.", "..######..", "...####...", "....##...."],
    [".########.", "##......##", "#.##..##.#", "#........#", "#.#....#.#", "#..####..#", "##......##", ".########."],
    ["##########", "#........#", "#.######.#", "#.#....#.#", "#.#....#.#", "#.######.#", "#........#", "##########"],
    ["...####...", "..#....#..", ".#.#..#.#.", ".#......#.", ".#.####.#.", "..#....#..", "...####...", "..........", ],
    ["#.#.#.#.#.", ".#.#.#.#.#", "#.#.#.#.#.", ".#.#.#.#.#", "#.#.#.#.#.", ".#.#.#.#.#", "#.#.#.#.#.", ".#.#.#.#.#"],
]


def desktop_quilt():
    rng = random.Random(7)
    out = []
    t = 120
    for j in range(H // t + 1):
        for i in range(W // t):
            c = RAINBOW[(i + j * 2) % 6]
            base = mix(c, BG, 0.78)
            out.append(f'<rect x="{i * t}" y="{j * t}" width="{t}" height="{t}" fill="{base}"/>')
            m = MOTIFS[(i * 7 + j * 3 + rng.randrange(3)) % len(MOTIFS)]
            px = 8
            ox = i * t + (t - len(m[0]) * px) / 2
            oy = j * t + (t - len(m) * px) / 2
            out.append(f'<path d="{pixel_path(m, ox, oy, px, "#")}" fill="{c}"/>')
    for i in range(W // t + 1):
        out.append(f'<rect x="{i * t - 2}" y="0" width="4" height="{H}" fill="{BG}"/>')
    for j in range(H // t + 1):
        out.append(f'<rect x="0" y="{j * t - 2}" width="{W}" height="4" fill="{BG}"/>')
    return svg("desktop-quilt", "Desktop Quilt", out)


# ---- 8. Rolling Hills ----

def rolling_hills():
    rng = random.Random(8)
    out = bands("#101018", "#2b2440", 0, 700, 24)
    out += stars(rng, 120, 420)
    out.append(f'<circle cx="420" cy="230" r="60" fill="{Y}" fill-opacity="0.08"/>')
    out.append('<circle cx="420" cy="230" r="42" fill="#f3ecd2"/>')
    layers = [B, P, R, O, Y, G]
    for i, c in enumerate(layers):
        base = 520 + i * 95
        amp = 60 + i * 8
        ph = rng.uniform(0, 6.28)
        wl = rng.uniform(380, 620)
        pts = []
        for x in range(-40, W + 81, 40):
            y = base - amp * math.sin(x / wl * 2 * math.pi + ph) - 0.4 * amp * math.sin(x / (wl * 0.47) + ph * 2)
            pts.append((x, y))
        d = f"M-40 {H} " + " ".join(f"L{f(a)} {f(b)}" for a, b in pts) + f" L{W + 80} {H} Z"
        dim = 0.55 - i * 0.09
        out.append(f'<path d="{d}" fill="{mix(c, BG, max(dim, 0))}"/>')
        # a thin bright edge on each ridge
        ridge = "M" + " L".join(f"{f(a)} {f(b)}" for a, b in pts)
        out.append(f'<path d="{ridge}" fill="none" stroke="{c}" stroke-width="3" stroke-opacity="0.5"/>')
        if i == 5:                      # trees and a house on the nearest
            for tx in range(80, W, 170):
                ty = min(y for a, y in pts if abs(a - tx) < 40) + 6
                out.append(f'<path d="M{tx} {f(ty - 70)} L{tx + 22} {f(ty)} H{tx - 22} Z" fill="{mix(G, BG, 0.65)}"/>')
            hx = 1320
            hy = min(y for a, y in pts if abs(a - hx) < 40) + 8
            out.append(f'<rect x="{hx}" y="{f(hy - 60)}" width="80" height="60" fill="#e8e8ee"/>')
            out.append(f'<path d="M{hx - 10} {f(hy - 60)} L{hx + 40} {f(hy - 100)} L{hx + 90} {f(hy - 60)} Z" fill="{R}"/>')
            out.append(f'<rect x="{hx + 14}" y="{f(hy - 46)}" width="20" height="18" fill="{Y}"/>')
            out.append(f'<rect x="{hx + 48}" y="{f(hy - 40)}" width="18" height="40" fill="{PANEL}"/>')
            out.append(f'<rect x="{hx + 60}" y="{f(hy - 98)}" width="12" height="28" fill="#e8e8ee"/>')
    return svg("rolling-hills", "Rolling Hills", out)


# ---- 9. Clockwork ----

def cog(cx, cy, r, teeth, colour, hole, angle, spokes=0):
    pts = []
    th = 2 * math.pi / teeth
    depth = r * 0.16 + 6
    for k in range(teeth):
        a = k * th + math.radians(angle)
        for frac, rr in ((0.0, r - depth), (0.18, r - depth), (0.3, r), (0.7, r), (0.82, r - depth)):
            pts.append((cx + rr * math.cos(a + frac * th), cy + rr * math.sin(a + frac * th)))
    out = [f'<polygon points="{" ".join(f(a) + "," + f(b) for a, b in pts)}" fill="{colour}"/>']
    out.append(f'<circle cx="{f(cx)}" cy="{f(cy)}" r="{f(r - depth - 10)}" fill="#000000" fill-opacity="0.18"/>')
    if spokes:
        inner = r - depth - 18
        out.append(f'<circle cx="{f(cx)}" cy="{f(cy)}" r="{f(inner)}" fill="{BG}"/>')
        for k in range(spokes):
            a = math.radians(angle) + k * 2 * math.pi / spokes
            out.append(f'<line x1="{f(cx)}" y1="{f(cy)}" x2="{f(cx + inner * math.cos(a))}" '
                       f'y2="{f(cy + inner * math.sin(a))}" stroke="{colour}" stroke-width="{f(r * 0.12)}"/>')
        out.append(f'<circle cx="{f(cx)}" cy="{f(cy)}" r="{f(r * 0.24)}" fill="{colour}"/>')
    out.append(f'<circle cx="{f(cx)}" cy="{f(cy)}" r="{f(hole)}" fill="{BG}"/>')
    return out


def clockwork():
    out = []
    metal = ["#3a3a46", "#464654", "#30303c"]
    gears = [  # x, y, radius, teeth, colour, spokes
        (300, 300, 230, 24, metal[0], 6), (610, 520, 120, 13, Y, 0), (520, 840, 180, 19, metal[1], 5),
        (860, 330, 150, 16, metal[2], 4), (1080, 620, 210, 22, R, 6), (1380, 330, 130, 14, metal[0], 0),
        (1600, 600, 190, 20, metal[1], 5), (1400, 930, 140, 15, B, 0), (1820, 260, 160, 17, G, 4),
        (900, 960, 100, 11, P, 0), (130, 820, 120, 13, O, 0), (1850, 950, 110, 12, metal[2], 0),
    ]
    for i, (x, y, r, t, c, s) in enumerate(gears):
        out += cog(x, y, r, t, c, r * 0.12, i * 7, s)
    # a couple of bolts on the dark
    rng = random.Random(9)
    for _ in range(26):
        x, y = rng.uniform(0, W), rng.uniform(0, H)
        out.append(f'<circle cx="{f(x)}" cy="{f(y)}" r="5" fill="#2c2c38"/>')
        out.append(f'<line x1="{f(x - 3)}" y1="{f(y)}" x2="{f(x + 3)}" y2="{f(y)}" stroke="{BG}" stroke-width="1.5"/>')
    return svg("clockwork", "Clockwork", out)


# ---- 10. Deep Sea ----

FISH = ["..####....#", ".######..##", "#.#######.#", "##########.", "########...", ".######..##", "..####....#"]


def deep_sea():
    rng = random.Random(10)
    out = bands("#0f4a74", "#0a0a14", 0, H, 30)
    for i in range(7):                 # light shafts
        x = 200 + i * 260 + rng.uniform(-60, 60)
        out.append(f'<polygon points="{f(x)},0 {f(x + 70)},0 {f(x + 260)},{H} {f(x + 150)},{H}" '
                   f'fill="#ffffff" fill-opacity="0.035"/>')
    out.append(f'<path d="M0 0 H{W} V30 ' + " ".join(
        f"Q{f(x + 30)} {50 if (x // 60) % 2 else 14} {x + 60} 30" for x in range(W, -1, -60)) +
               ' Z" fill="#ffffff" fill-opacity="0.07"/>')
    # seabed
    pts = [(x, 980 - 30 * math.sin(x / 220) - 14 * math.sin(x / 70)) for x in range(0, W + 41, 40)]
    out.append(f'<path d="M0 {H} ' + " ".join(f"L{a} {f(b)}" for a, b in pts) + f' L{W} {H} Z" fill="#2a2433"/>')
    # seaweed
    for k in range(14):
        x = rng.uniform(30, W - 30)
        hgt = rng.uniform(140, 320)
        c = rng.choice([G, G, mix(G, BG, 0.3), P])
        base = 990
        d = f"M{f(x)} {base} " + " ".join(
            f"Q{f(x + (20 if i % 2 else -20))} {f(base - (i + 0.5) * hgt / 5)} {f(x)} {f(base - (i + 1) * hgt / 5)}"
            for i in range(5))
        out.append(f'<path d="{d}" fill="none" stroke="{c}" stroke-width="9" stroke-linecap="round"/>')
    # bubbles
    for _ in range(60):
        x, y, r = rng.uniform(0, W), rng.uniform(80, 950), rng.choice([4, 6, 9, 13])
        out.append(f'<circle cx="{f(x)}" cy="{f(y)}" r="{r}" fill="none" stroke="#ffffff" stroke-opacity="0.35" stroke-width="2"/>')
    # pixel fish
    for k in range(16):
        c = RAINBOW[k % 6]
        px = rng.choice([5, 6, 8, 10])
        x, y = rng.uniform(60, W - 140), rng.uniform(120, 860)
        flip = rng.random() < 0.5
        rows = [r[::-1] for r in FISH] if flip else FISH
        out.append(f'<path d="{pixel_path(rows, x, y, px, "#")}" fill="{c}"/>')
        ex = x + (2 if flip else 8) * px
        out.append(f'<rect x="{f(ex)}" y="{f(y + 2 * px)}" width="{px}" height="{px}" fill="{BG}"/>')
    # a little chest
    out.append('<rect x="1500" y="900" width="120" height="70" rx="6" fill="#7a4a24"/>'
               '<path d="M1500 905 C1500 860 1620 860 1620 905 Z" fill="#8f5a2e"/>'
               f'<rect x="1550" y="905" width="20" height="24" fill="{Y}"/>'
               f'<circle cx="1530" cy="880" r="7" fill="{Y}"/><circle cx="1595" cy="876" r="5" fill="{Y}"/>')
    return svg("deep-sea", "Deep Sea", out)



# ---- 11. Flying Disk ----

def flying_disk():
    """The system badge flying up out of the bottom-left on a rainbow trail,
    pieces of its bite spraying ahead of it. Kept clear of the right-hand edge,
    where the disks and the Bin sit."""
    rng = random.Random(64)
    out = []
    # a faint dot grid, as one path of tiny squares
    d = []
    for gy in range(24, H, 48):
        for gx in range(24, W, 48):
            d.append(f"M{gx - 1.5} {gy - 1.5}h3v3h-3z")
    out.append(f'<path d="{"".join(d)}" fill="#2a2a3a"/>')
    # twinkles: little plus signs of pixels
    for _ in range(46):
        x, y = rng.uniform(40, W - 260), rng.uniform(40, H - 40)
        p = rng.choice([3, 3, 4, 5])
        o = f(rng.uniform(0.25, 0.7))
        out.append(f'<path d="M{f(x)} {f(y - p)}h{p}v{p}h{p}v{p}h{-p}v{p}h{-p}v{-p}h{-p}v{-p}h{p}z" '
                   f'fill="#ffffff" fill-opacity="{o}"/>')
    # the trail: six stripes, a lazy wave from off the bottom-left up to the disk
    cx, cy, ang = 1040, 450, -24
    sw = 26
    for i, c in enumerate(RAINBOW):
        off = (i - 2.5) * sw
        # offsets at right angles to the line of flight
        nx, ny = math.sin(math.radians(-ang)) * off, math.cos(math.radians(-ang)) * off
        x0, y0 = -120 + nx, 1220 + ny
        x3, y3 = cx - 80 + nx, cy + 40 + ny
        out.append(f'<path d="M{f(x0)} {f(y0)} C{f(220 + nx)} {f(760 + ny)} {f(560 + nx)} {f(1010 + ny)} {f(x3)} {f(y3)}" '
                   f'fill="none" stroke="{c}" stroke-width="{sw + 1}"/>')
    # speed lines beside the trail
    for _ in range(26):
        t = rng.uniform(0.15, 0.85)
        x = -120 + (cx - 80 + 120) * t + rng.uniform(-120, 120)
        y = 1220 + (cy + 40 - 1220) * t + rng.uniform(-150, 150)
        ln = rng.uniform(60, 180)
        dx, dy = math.cos(math.radians(ang)) * ln, math.sin(math.radians(ang)) * ln
        out.append(f'<line x1="{f(x)}" y1="{f(y)}" x2="{f(x + dx)}" y2="{f(y + dy)}" stroke="#ffffff" '
                   f'stroke-opacity="{f(rng.uniform(0.1, 0.35))}" stroke-width="3" stroke-linecap="round"/>')
    # the pieces: rainbow crumbs spraying out of the bite, big near it, small and faint further off
    bx, by = cx + 150, cy - 170
    for k in range(56):
        dist = rng.uniform(0.04, 1) ** 1.05
        a = math.radians(rng.uniform(-60, 10))
        x = bx + math.cos(a) * dist * 520 + rng.uniform(-20, 20)
        y = by + math.sin(a) * dist * 420 + rng.uniform(-20, 20)
        if x > W - 240:
            continue
        s = 38 * (1 - dist) + 9
        out.append(f'<rect x="{f(x - s / 2)}" y="{f(y - s / 2)}" width="{f(s)}" height="{f(s)}" rx="{f(s * 0.14)}" '
                   f'fill="{rng.choice(RAINBOW)}" fill-opacity="{f(1 - dist * 0.75)}" '
                   f'transform="rotate({f(rng.uniform(-40, 40))} {f(x)} {f(y)})"/>')
    # the disk: the badge's shape and bite, scaled up and tilted
    k = 4.6
    disk = "M264,34 Q264,30 268,30 H310 A26,26 0 0 0 336,56 V106 Q336,110 332,110 H268 Q264,110 264,106 Z"
    out.append(f'<defs><clipPath id="fd"><path d="{disk}"/></clipPath></defs>')
    out.append(f'<g transform="translate({cx} {cy}) rotate({ang}) scale({k}) translate(-300 -70)">')
    # a soft glow behind
    out.append(f'<path d="{disk}" fill="#ffffff" fill-opacity="0.06" transform="translate(300 70) scale(1.12) translate(-300 -70)"/>')
    out.append('<g clip-path="url(#fd)">'
               '<rect x="264" y="30" width="72" height="80" fill="#3a3a46"/>'
               '<rect x="264" y="30" width="72" height="3" fill="#4a4a58"/>'
               '<rect x="282" y="30" width="36" height="20" fill="#9aa0a8"/>'
               '<rect x="302" y="34" width="8" height="12" fill="#3a3a46"/></g>')
    for i, c in enumerate(RAINBOW):
        out.append(f'<rect x="270" y="{62 + i * 7}" width="60" height="7.3" fill="{c}"/>')
    out.append("</g>")
    return svg("flying-disk", "Flying Disk", out)

ALL = [
    ("01-rainbow-sunset", rainbow_sunset), ("02-ribbon", ribbon), ("03-night-shift", night_shift),
    ("04-floppy-shower", floppy_shower), ("05-circuit-board", circuit_board),
    ("06-ringed-planets", ringed_planets), ("07-desktop-quilt", desktop_quilt),
    ("08-rolling-hills", rolling_hills), ("09-clockwork", clockwork), ("10-deep-sea", deep_sea),
    ("11-flying-disk", flying_disk),
]

if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out, exist_ok=True)
    for name, fn in ALL:
        text = fn()
        with open(os.path.join(out, name + ".svg"), "w") as fh:
            fh.write(text)
        print(f"{name}: {len(text) // 1024} KB, {text.count('<') - 1} tags")
