#!/usr/bin/env python3
"""Build our fonts (TrueType): Ada.64 and Ada.64 Mono from fonts/ada64,
and Woz.40 and Woz.40 Inverse from fonts/woz40.

Usage: tools/build-fonts.py [output folder]   (default: build/fonts)

Needs fontTools and skia-pathops; `make fonts` sets them up.
The fonts have no hinting: the letters are drawn on a grid of whole
dots instead (see fonts/ada64/glyphs.py).
"""

import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "fonts", "ada64"))
sys.path.insert(0, os.path.join(ROOT, "fonts", "woz40"))

import pathops                                               # noqa: E402
from fontTools.fontBuilder import FontBuilder                # noqa: E402
from fontTools.pens.ttGlyphPen import TTGlyphPen             # noqa: E402
from fontTools.pens.cu2quPen import Cu2QuPen                 # noqa: E402
from fontTools.pens.transformPen import TransformPen          # noqa: E402
from fontTools.ttLib import newTable                         # noqa: E402

import glyphs as G                                           # noqa: E402
import dots as WOZ                                           # noqa: E402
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


# ---- Woz.40 -----------------------------------------------------------------
# Square dots, 128 font units each; the em is one 8-dot cell, so a line
# is exactly one cell tall and inverse cells join up with no gaps.

WOZ_DOT = 128


def woz_shape(rows, inverse):
    """The outline of one cell: its dots, or for inverse the cell less its dots."""
    d = WOZ_DOT
    dots = pathops.Path()
    for r, row in enumerate(rows):
        top = (WOZ.BASELINE - r) * d
        x = 0
        while x < WOZ.WIDTH:                       # one rectangle per run of dots
            if row[x] != "#":
                x += 1
                continue
            end = x
            while end < WOZ.WIDTH and row[end] == "#":
                end += 1
            dots.moveTo(x * d, top - d)
            dots.lineTo(end * d, top - d)
            dots.lineTo(end * d, top)
            dots.lineTo(x * d, top)
            dots.close()
            x = end
    dots = pathops.simplify(dots, clockwise=True)  # joins touching runs
    if not inverse:
        return dots
    cell = pathops.Path()
    lo, hi = (WOZ.BASELINE - WOZ.HEIGHT) * d, WOZ.BASELINE * d
    cell.moveTo(0, lo)
    cell.lineTo(WOZ.WIDTH * d, lo)
    cell.lineTo(WOZ.WIDTH * d, hi)
    cell.lineTo(0, hi)
    cell.close()
    return pathops.op(cell, dots, pathops.PathOp.DIFFERENCE)


def build_woz(inverse, out_path):
    family = "Woz.40 Inverse" if inverse else "Woz.40"
    d = WOZ_DOT
    upm = WOZ.HEIGHT * d
    adv = WOZ.WIDTH * d
    notdef = ["#######"] + ["#.....#"] * 5 + ["#######", "......."]
    order, cmap, glyf = [".notdef"], {}, {".notdef": tt_glyph(woz_shape(notdef, inverse), 0)}
    for codes, rows in WOZ.CHARS:
        name = "uni%04X" % codes[0] if codes[0] <= 0xFFFF else "u%05X" % codes[0]
        if name in glyf:
            sys.exit(f"{family}: U+{codes[0]:04X} is drawn twice")
        order.append(name)
        glyf[name] = tt_glyph(woz_shape(rows, inverse), 0)
        for c in codes:
            if c in cmap:
                sys.exit(f"{family}: U+{c:04X} is drawn twice")
            cmap[c] = name

    fb = FontBuilder(upm, isTTF=True)
    fb.setupGlyphOrder(order)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyf)
    glyf_table = fb.font["glyf"]
    fb.setupHorizontalMetrics({n: (adv, getattr(glyf_table[n], "xMin", 0)) for n in order})
    asc, desc = WOZ.BASELINE * d, (WOZ.BASELINE - WOZ.HEIGHT) * d
    fb.setupHorizontalHeader(ascent=asc, descent=desc, lineGap=0)
    fb.setupNameTable({
        "familyName": family,
        "styleName": "Regular",
        "uniqueFontIdentifier": f"{family} Regular {VERSION}",
        "fullName": f"{family} Regular",
        "psName": family.replace(".", "").replace(" ", "") + "-Regular",
        "version": f"Version {VERSION}",
        "copyright": "Copyright 2026 Paul A.T. Wilson. Part of GS/OS 64. "
                     "Letter shapes from the Apple IIe text screen.",
    })
    fb.setupOS2(
        version=4,
        achVendID="GS64",
        fsType=0,
        usWeightClass=400,
        sTypoAscender=asc, sTypoDescender=desc, sTypoLineGap=0,
        usWinAscent=asc, usWinDescent=-desc,
        sxHeight=5 * d, sCapHeight=7 * d,
        fsSelection=0x40 | 0x80,          # Regular, use the typo line spacing
        panose=_panose(True),
    )
    fb.setupPost(isFixedPitch=1)
    gasp = newTable("gasp")
    gasp.version = 1
    gasp.gaspRange = {0xFFFF: 0x000A}
    fb.font["gasp"] = gasp
    fb.save(out_path)
    print(f"built {out_path} ({len(order)} glyphs)")


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "fonts")
    os.makedirs(out, exist_ok=True)
    build(False, os.path.join(out, "Ada.64.ttf"))
    build(True, os.path.join(out, "Ada.64 Mono.ttf"))
    build_woz(False, os.path.join(out, "Woz.40.ttf"))
    build_woz(True, os.path.join(out, "Woz.40 Inverse.ttf"))


if __name__ == "__main__":
    main()
