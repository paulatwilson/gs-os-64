#!/usr/bin/env python3
"""Draw sample text in Ada.64 as a picture, to check the letters.

Usage: tools/font-preview.py [--woz | --estridge | --kare | --kare64 | --peddle | --peddle64] out.png "text" [more lines...]

--woz draws Woz.40 and Woz.40 Inverse instead, at 16 and 32 pixels
(each dot 2 and 4 pixels square). --estridge draws Estridge.64, at
13 and 26 points. --kare draws Kare.12, at 12 and 24 points. --kare64 draws Kare.64,
at 13 and 26 points. --peddle draws Peddle.8 and Peddle.8 Inverse, at 16 and
32 pixels (each dot 2 and 4 pixels square). --peddle64 draws Peddle.64, at 13
and 26 points.

Draws each line in both faces at 13 and 26 points, on the desktop's
dark grey, without hinting (as GS/OS will). Each sample is shown at
real size and blown up (6 times at 13 points, 3 at 26), so single dots can be seen.
"""

import os
import sys

import freetype
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONTS = os.path.join(ROOT, "build", "fonts")
BG = (0x1C, 0x1C, 0x24)
FG = (0xF2, 0xF2, 0xF6)
LABEL = (0x80, 0x80, 0x90)


def draw_text(face_path, px, text):
    face = freetype.Face(face_path)
    face.set_pixel_sizes(px, px)
    asc = face.size.ascender // 64
    height = (face.size.ascender - face.size.descender) // 64
    pen, glyphs = 0, []
    for ch in text:
        face.load_char(ch, freetype.FT_LOAD_RENDER | freetype.FT_LOAD_NO_HINTING)
        g = face.glyph
        bm = g.bitmap
        glyphs.append((pen + g.bitmap_left, asc - g.bitmap_top, bm.width, bm.rows, bytes(bm.buffer), bm.pitch))
        pen += g.advance.x / 64
    img = Image.new("RGB", (max(1, int(pen + 0.999)), height), BG)
    px_ = img.load()
    for x0, y0, w, h, buf, pitch in glyphs:
        for y in range(h):
            for x in range(w):
                a = buf[y * pitch + x] / 255
                X, Y = int(x0 + x), y0 + y
                if a and 0 <= X < img.width and 0 <= Y < img.height:
                    old = px_[X, Y]
                    px_[X, Y] = tuple(round(o + (f - o) * a) for o, f in zip(old, FG))
    return img


def main():
    args = sys.argv[1:]
    woz = args[:1] == ["--woz"]
    estridge = args[:1] == ["--estridge"]
    kare = args[:1] == ["--kare"]
    kare64 = args[:1] == ["--kare64"]
    peddle = args[:1] == ["--peddle"]
    peddle64 = args[:1] == ["--peddle64"]
    if woz or estridge or kare or kare64 or peddle or peddle64:
        args = args[1:]
    out, lines = args[0], args[1:]
    faces = (("Woz.40", "Woz.40 Inverse") if woz else ("Peddle.8", "Peddle.8 Inverse") if peddle else ("Estridge.64",) if estridge
             else ("Peddle.64",) if peddle64
             else ("Kare.12",) if kare else ("Kare.64",) if kare64 else ("Ada.64", "Ada.64 Mono"))
    sizes = (16, 32) if woz or peddle else (12, 24) if kare else (13, 26)
    rows = []
    for face_name in faces:
        path = os.path.join(FONTS, face_name + ".ttf")
        for px in sizes:
            for text in lines:
                rows.append((f"{face_name}, {px} {'px' if woz or peddle else 'pt'}", draw_text(path, px, text)))
    pad = 16
    zoom = lambda r: 6 if r.height <= 16 else 3
    width = max(r.width * (zoom(r) + 1) for _, r in rows) + 3 * pad
    height = sum(r.height * zoom(r) + 14 + pad for _, r in rows) + pad
    sheet = Image.new("RGB", (width, height), BG)
    d = ImageDraw.Draw(sheet)
    y = pad
    for label, r in rows:
        d.text((pad, y), label, fill=LABEL)
        y += 14
        sheet.paste(r, (pad, y))
        big = r.resize((r.width * zoom(r), r.height * zoom(r)), Image.NEAREST)
        sheet.paste(big, (2 * pad + r.width, y))
        y += r.height * zoom(r) + pad
    sheet.save(out)
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
