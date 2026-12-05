#!/usr/bin/env python3
"""Build Ada.64 and Ada.64 Mono (TrueType) from fonts/ada64.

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


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "fonts")
    os.makedirs(out, exist_ok=True)
    build(False, os.path.join(out, "Ada.64.ttf"))
    build(True, os.path.join(out, "Ada.64 Mono.ttf"))


if __name__ == "__main__":
    main()
