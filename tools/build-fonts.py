#!/usr/bin/env python3
"""Build our fonts (TrueType): Ada.64 and Ada.64 Mono from fonts/ada64,
Estridge.64 from fonts/estridge64, Kare.64 from fonts/kare64, Peddle.64 from
fonts/peddle64, and the dot fonts: Woz.40 and Woz.40
Inverse from fonts/woz40, and Estridge.86 from fonts/estridge86.

Usage: tools/build-fonts.py [output folder]   (default: build/fonts)

Needs fontTools and skia-pathops; `make fonts` sets them up.
The fonts have no hinting: the letters are drawn on a grid of whole
dots instead (see fonts/ada64/glyphs.py).
"""

import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "fonts", "ada64"))

import pathops                                               # noqa: E402
from fontTools.fontBuilder import FontBuilder                # noqa: E402
from fontTools.pens.ttGlyphPen import TTGlyphPen             # noqa: E402
from fontTools.pens.cu2quPen import Cu2QuPen                 # noqa: E402
from fontTools.pens.transformPen import TransformPen          # noqa: E402
from fontTools.ttLib import newTable                         # noqa: E402

import glyphs as G                                           # noqa: E402
from shapes import DOT, rect, cut                            # noqa: E402

VERSION = "0.1"
UPM = 13 * DOT          # 13 dots to the em: 1 dot = 1 screen dot at 13 points


def tt_glyph(path, dx):
    """Turn a joined shape into a TrueType glyph, moved dx units right."""
    pen = TTGlyphPen(None)
    if path is not None:
        clean = pathops.simplify(path, clockwise=True)
        clean.draw(Cu2QuPen(TransformPen(pen, (1, 0, 0, 1, dx, 0)), max_err=1.0, reverse_direction=False))
    return pen.glyph()


STRICT = ("Peddle.64", "Peddle.8", "Peddle.8 Inverse")   # fonts that must pass check_bounds


def check_bounds(font, family):
    """Find any glyph that pokes out of its box: left of 0, past its
    advance, or above or below the line. Stops the build for the fonts in
    STRICT; warns for the others. For the fonts in cells (Ada.64's j hangs
    left on purpose, so it isn't checked)."""
    glyf, hmtx, hhea = font["glyf"], font["hmtx"], font["hhea"]
    bad = []
    for name in font.getGlyphOrder():
        g = glyf[name]
        if g.numberOfContours == 0:
            continue
        g.recalcBounds(glyf)
        adv = hmtx[name][0]
        if g.xMin < 0 or g.xMax > adv or g.yMin < hhea.descent or g.yMax > hhea.ascent:
            bad.append(f"{name} ({g.xMin}, {g.yMin}) to ({g.xMax}, {g.yMax}), box (0, {hhea.descent}) to ({adv}, {hhea.ascent})")
    if bad:
        report = f"{family}: outside the box:\n  " + "\n  ".join(bad)
        if family in STRICT:
            sys.exit(report)
        print("warning: " + report)


def notdef():
    """The box shown for a character the font doesn't have."""
    return cut(rect(1, 0, 6, G.CAP), rect(2, 1, 5, G.CAP - 1))


def build(mono, out_path):
    family = "Ada.64 Mono" if mono else "Ada.64"
    order = [".notdef"] + list(G.GLYPHS)
    cmap, glyf, hmtx = {}, {}, {}

    adv = 7 * DOT if not mono else G.MONO_ADVANCE * DOT
    glyf[".notdef"] = tt_glyph(notdef(), 0 if not mono else 0)
    hmtx[".notdef"] = adv

    for name, g in G.GLYPHS.items():
        cmap[g["code"]] = name
        if mono:
            b = g["mono"]
            lsb = (G.MONO_ADVANCE - b) // 2   # odd widths sit half a dot left
            advance = G.MONO_ADVANCE
        else:
            b = g["prop"]
            lsb = g["lsb"]
            advance = g["lsb"] + b + g["rsb"]
        if lsb != int(lsb) or advance != int(advance):
            sys.exit(f"{family}: '{name}' is off the dot grid (lsb {lsb}, advance {advance})")
        draw = g["mono_draw"] if mono else g["draw"]
        glyf[name] = tt_glyph(draw(b), lsb * DOT)
        hmtx[name] = advance * DOT

    fb = FontBuilder(UPM, isTTF=True)
    fb.setupGlyphOrder(order)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyf)
    glyf_table = fb.font["glyf"]
    fb.setupHorizontalMetrics({n: (hmtx[n], getattr(glyf_table[n], "xMin", 0)) for n in order})
    asc, desc = G.LINE_ASC * DOT, -G.LINE_DESC * DOT
    fb.setupHorizontalHeader(ascent=asc, descent=desc, lineGap=0)
    fb.setupNameTable({
        "familyName": family,
        "styleName": "Regular",
        "uniqueFontIdentifier": f"{family} Regular {VERSION}",
        "fullName": f"{family} Regular",
        "psName": family.replace(".", "").replace(" ", "") + "-Regular",
        "version": f"Version {VERSION}",
        "copyright": "Copyright 2026 Paul A.T. Wilson. Part of GS/OS 64.",
        "licenseDescription": "PolyForm Noncommercial License 1.0.0",
        "licenseInfoURL": "https://polyformproject.org/licenses/noncommercial/1.0.0",
    })
    fb.setupOS2(
        version=4,
        achVendID="GS64",
        fsType=0,
        usWeightClass=400,
        sTypoAscender=asc, sTypoDescender=desc, sTypoLineGap=0,
        usWinAscent=asc, usWinDescent=-desc,
        sxHeight=G.XH * DOT, sCapHeight=G.CAP * DOT,
        fsSelection=0x40 | 0x80,          # Regular, use the typo line spacing
        panose=_panose(mono),
    )
    fb.setupPost(isFixedPitch=1 if mono else 0)

    # No hinting: ask for smoothing at every size.
    gasp = newTable("gasp")
    gasp.version = 1
    gasp.gaspRange = {0xFFFF: 0x000A}
    fb.font["gasp"] = gasp

    fb.save(out_path)
    print(f"built {out_path} ({len(order)} glyphs)")


def _panose(mono):
    from fontTools.ttLib.tables.O_S_2f_2 import Panose
    p = Panose()
    p.bFamilyType = 2                    # Latin text
    p.bProportion = 9 if mono else 0     # 9 = monospaced
    return p


# ---- Estridge.64 and Kare.64 ------------------------------------------------------
# Smooth like Ada.64 and on its dot grid. Estridge.64 is in Ada.64 Mono's
# cell: 8 dots across, 16 down. Kare.64 is proportional: its glyphs.py
# gives each character's width (WIDTHS) and the clear columns after it
# (GAP). Each glyphs.py draws every character in place, so there is
# nothing to place.

def load_module(folder, name):
    """Load fonts/<folder>/<name>.py as its own module."""
    import importlib.util
    path = os.path.join(ROOT, "fonts", folder, name + ".py")
    spec = importlib.util.spec_from_file_location(f"{name}_{folder}", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def build_cells(src, family, out_path):
    proportional = getattr(src, "PROPORTIONAL", False)
    adv = src.CELL_W * DOT
    order, cmap, glyf, advances = [".notdef"], {}, {}, {".notdef": adv}
    glyf[".notdef"] = tt_glyph(cut(rect(0, 0, src.CELL_W - 1, src.CAP),
                                   rect(1, 1, src.CELL_W - 2, src.CAP - 1)), 0)
    names = {}
    for code, draw in sorted(src.CHARS.items()):
        if draw in names:                    # one drawing for several code points
            cmap[code] = names[draw]
            continue
        name = "uni%04X" % code if code <= 0xFFFF else "u%05X" % code
        names[draw] = name
        order.append(name)
        glyf[name] = tt_glyph(draw(), 0)
        advances[name] = round((src.WIDTHS[code] + src.GAP) * DOT) if proportional else adv
        cmap[code] = name

    fb = FontBuilder(UPM, isTTF=True)
    fb.setupGlyphOrder(order)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyf)
    glyf_table = fb.font["glyf"]
    fb.setupHorizontalMetrics({n: (advances[n], getattr(glyf_table[n], "xMin", 0)) for n in order})
    asc, desc = src.LINE_ASC * DOT, -src.LINE_DESC * DOT
    fb.setupHorizontalHeader(ascent=asc, descent=desc, lineGap=0)
    fb.setupNameTable({
        "familyName": family,
        "styleName": "Regular",
        "uniqueFontIdentifier": f"{family} Regular {VERSION}",
        "fullName": f"{family} Regular",
        "psName": family.replace(".", "").replace(" ", "") + "-Regular",
        "version": f"Version {VERSION}",
        "copyright": "Copyright 2026 Paul A.T. Wilson. Part of GS/OS 64.",
        "licenseDescription": PF_LICENCE[0],
        "licenseInfoURL": PF_LICENCE[1],
    })
    fb.setupOS2(
        version=4,
        achVendID="GS64",
        fsType=0,
        usWeightClass=400,
        sTypoAscender=asc, sTypoDescender=desc, sTypoLineGap=0,
        usWinAscent=asc, usWinDescent=-desc,
        sxHeight=src.XH * DOT, sCapHeight=src.CAP * DOT,
        fsSelection=0x40 | 0x80,          # Regular, use the typo line spacing
        panose=_panose(not proportional),
    )
    fb.setupPost(isFixedPitch=0 if proportional else 1)
    gasp = newTable("gasp")
    gasp.version = 1
    gasp.gaspRange = {0xFFFF: 0x000A}
    fb.font["gasp"] = gasp
    check_bounds(fb.font, family)
    fb.save(out_path)
    print(f"built {out_path} ({len(order)} glyphs)")


# ---- Dot fonts: Woz.40, Estridge.86, Kare.12, Peddle.8 -----------------------
# Old text screen fonts, copied dot for dot. Each dot is a square; the em
# is one cell high, so a line is exactly one cell and inverse cells join
# up with no gaps. Each font's dots.py gives the cell size, the baseline,
# the heights of capitals and small letters, and every character.

def load_dots(folder):
    """Load fonts/<folder>/dots.py (each dot font has its own)."""
    return load_module(folder, "dots")


def dot_size(src):
    """Font units per dot: the em is one cell high, unless the font sets EM."""
    return getattr(src, "UPM", DOTS_UPM) // getattr(src, "EM", src.HEIGHT)


def dot_shape(src, rows, inverse):
    """The outline of one cell: its dots, or for inverse the cell less its dots."""
    d = dot_size(src)
    dots = pathops.Path()
    for r, row in enumerate(rows):
        top = (src.BASELINE - r) * d
        x = 0
        while x < len(row):                        # one rectangle per run of dots
            if row[x] != "#":
                x += 1
                continue
            end = x
            while end < len(row) and row[end] == "#":
                end += 1
            dots.moveTo(x * d, top - d)
            dots.lineTo(end * d, top - d)
            dots.lineTo(end * d, top)
            dots.lineTo(x * d, top)
            dots.close()
            x = end
    dots = pathops.simplify(dots, clockwise=True)  # joins touching runs
    return invert(src, dots) if inverse else dots


def invert(src, path):
    """The whole cell less the given outline, for the Inverse faces."""
    d = dot_size(src)
    cell = pathops.Path()
    lo, hi = (src.BASELINE - src.HEIGHT) * d, src.BASELINE * d
    cell.moveTo(0, lo)
    cell.lineTo(src.WIDTH * d, lo)
    cell.lineTo(src.WIDTH * d, hi)
    cell.lineTo(0, hi)
    cell.close()
    return pathops.op(cell, path, pathops.PathOp.DIFFERENCE)


DOTS_UPM = 1024
PF_LICENCE = ("PolyForm Noncommercial License 1.0.0",
              "https://polyformproject.org/licenses/noncommercial/1.0.0")


def build_dots(src, family, inverse, out_path, copyright, licence=None):
    upm, em = getattr(src, "UPM", DOTS_UPM), getattr(src, "EM", src.HEIGHT)
    d = dot_size(src)
    if d * em != upm:
        sys.exit(f"{family}: {em} dots to the em don't divide {upm}")
    proportional = getattr(src, "PROPORTIONAL", False)
    adv = src.WIDTH * d
    advances = {".notdef": adv}
    # The box shown for a character the font doesn't have: from the top of
    # the cell to the baseline, one dot clear on the right.
    notdef = (["#" * (src.WIDTH - 1) + "."]
              + ["#" + "." * (src.WIDTH - 3) + "#."] * (src.BASELINE - 2)
              + ["#" * (src.WIDTH - 1) + "."]
              + ["." * src.WIDTH] * (src.HEIGHT - src.BASELINE))
    order, cmap = [".notdef"], {}
    glyf = {".notdef": tt_glyph(dot_shape(src, notdef, inverse), 0)}
    for codes, rows in src.CHARS:
        name = "uni%04X" % codes[0] if codes[0] <= 0xFFFF else "u%05X" % codes[0]
        if name in glyf:
            sys.exit(f"{family}: U+{codes[0]:04X} is drawn twice")
        order.append(name)
        glyf[name] = tt_glyph(dot_shape(src, rows, inverse), 0)
        advances[name] = len(rows[0]) * d if proportional else adv
        for c in codes:
            if c in cmap:
                sys.exit(f"{family}: U+{c:04X} is drawn twice")
            cmap[c] = name
    for code, rects in getattr(src, "SHAPES", {}).items():   # shapes off the dot grid
        name = "uni%04X" % code
        if code in cmap:
            sys.exit(f"{family}: U+{code:04X} is drawn twice")
        p = pathops.Path()
        for x0, y0, x1, y1 in rects:
            p.moveTo(x0 * d, y0 * d)
            p.lineTo(x1 * d, y0 * d)
            p.lineTo(x1 * d, y1 * d)
            p.lineTo(x0 * d, y1 * d)
            p.close()
        p = pathops.simplify(p, clockwise=True)
        if inverse:
            p = invert(src, p)
        order.append(name)
        glyf[name] = tt_glyph(p, 0)
        advances[name] = round(getattr(src, "SHAPE_ADVANCE", {}).get(code, adv / d) * d)
        cmap[code] = name

    fb = FontBuilder(upm, isTTF=True)
    fb.setupGlyphOrder(order)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyf)
    glyf_table = fb.font["glyf"]
    fb.setupHorizontalMetrics({n: (advances[n], getattr(glyf_table[n], "xMin", 0)) for n in order})
    asc, desc = src.BASELINE * d, (src.BASELINE - src.HEIGHT) * d
    fb.setupHorizontalHeader(ascent=asc, descent=desc, lineGap=0)
    names = {
        "familyName": family,
        "styleName": "Regular",
        "uniqueFontIdentifier": f"{family} Regular {VERSION}",
        "fullName": f"{family} Regular",
        "psName": family.replace(".", "").replace(" ", "") + "-Regular",
        "version": f"Version {VERSION}",
        "copyright": copyright,
    }
    if licence:
        names["licenseDescription"], names["licenseInfoURL"] = licence
    fb.setupNameTable(names)
    fb.setupOS2(
        version=4,
        achVendID="GS64",
        fsType=0,
        usWeightClass=400,
        sTypoAscender=asc, sTypoDescender=desc, sTypoLineGap=0,
        usWinAscent=asc, usWinDescent=-desc,
        sxHeight=src.XH * d, sCapHeight=src.CAP * d,
        fsSelection=0x40 | 0x80,          # Regular, use the typo line spacing
        panose=_panose(not proportional),
    )
    fb.setupPost(isFixedPitch=0 if proportional else 1)
    gasp = newTable("gasp")
    gasp.version = 1
    gasp.gaspRange = {0xFFFF: 0x000A}
    fb.font["gasp"] = gasp
    check_bounds(fb.font, family)
    fb.save(out_path)
    print(f"built {out_path} ({len(order)} glyphs)")


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "fonts")
    os.makedirs(out, exist_ok=True)
    build(False, os.path.join(out, "Ada.64.ttf"))
    build(True, os.path.join(out, "Ada.64 Mono.ttf"))
    woz = load_dots("woz40")
    woz_c = "Copyright 2026 Paul A.T. Wilson. Part of GS/OS 64."
    build_dots(woz, "Woz.40", False, os.path.join(out, "Woz.40.ttf"), woz_c, PF_LICENCE)
    build_dots(woz, "Woz.40 Inverse", True, os.path.join(out, "Woz.40 Inverse.ttf"), woz_c, PF_LICENCE)
    build_dots(load_dots("estridge86"), "Estridge.86", False, os.path.join(out, "Estridge.86.ttf"),
               "Copyright 2026 Paul A.T. Wilson. Part of GS/OS 64.", PF_LICENCE)
    build_cells(load_module("estridge64", "glyphs"), "Estridge.64", os.path.join(out, "Estridge.64.ttf"))
    build_dots(load_dots("kare12"), "Kare.12", False, os.path.join(out, "Kare.12.ttf"),
               "Copyright 2026 Paul A.T. Wilson. Part of GS/OS 64.", PF_LICENCE)
    build_cells(load_module("kare64", "glyphs"), "Kare.64", os.path.join(out, "Kare.64.ttf"))
    build_cells(load_module("peddle64", "glyphs"), "Peddle.64", os.path.join(out, "Peddle.64.ttf"))
    peddle = load_dots("peddle8")
    peddle_c = "Copyright 2026 Paul A.T. Wilson. Part of GS/OS 64."
    build_dots(peddle, "Peddle.8", False, os.path.join(out, "Peddle.8.ttf"), peddle_c, PF_LICENCE)
    build_dots(peddle, "Peddle.8 Inverse", True, os.path.join(out, "Peddle.8 Inverse.ttf"), peddle_c, PF_LICENCE)


if __name__ == "__main__":
    main()
