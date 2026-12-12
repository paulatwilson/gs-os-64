"""sheets.py: character sheets and cycle sheets for Little Foxcroft's cast,
as PNGs, from the same drawings the game's frames come from.

    python3 sheets.py OUT_FOLDER [name ...]

Needs cairosvg and Pillow (pip install cairosvg pillow). Only the sheets
need them: the frames themselves are plain SVG (frames.py)."""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))   # svg.py is next door
import io, os, sys
import cairosvg
from PIL import Image, ImageDraw, ImageFont
from svg import Svg
from figure import VIEWS
from cast import CAST

PAPER, INKC, SOFT = (244, 236, 218), (58, 42, 34), (150, 128, 108)
NAMES = {'front': 'Front', 'front-right': 'Front three-quarter, right', 'right': 'Right side',
         'back-right': 'Back three-quarter, right', 'back': 'Back', 'back-left': 'Back three-quarter, left',
         'left': 'Left side', 'front-left': 'Front three-quarter, left'}


def font(size, bold=False):
    for p in ('/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf' % ('-Bold' if bold else ''),
              '/System/Library/Fonts/Supplemental/Arial%s.ttf' % (' Bold' if bold else ''),
              '/Library/Fonts/Arial.ttf'):
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def cell(person, deg, phase, half, top, below, px, shadow=True):
    """One drawing: 'half' cm either side of the feet, 'top' cm above, at px dots a cm."""
    s = Svg(half * 2, top + below, -half, -top)
    if shadow:
        r = 17 * getattr(person, 'shadow', 1.0)
        s.ellipse(0, 1.5, r, r * .26, s.radial([(0, '#3a2a22', .34), (1, '#3a2a22', 0)]))
    person.draw(s, deg, phase)
    w, h = round(half * 2 * px), round((top + below) * px)
    png = cairosvg.svg2png(bytestring=s.text().encode(), output_width=w, output_height=h)
    return Image.open(io.BytesIO(png)).convert('RGBA')


def size(person):
    k = getattr(person, 'show', 1.0)
    return k, getattr(person, 'tall', 186) / k


def turnaround(person, out, px=4.6):
    k, top = size(person)
    half, below = getattr(person, 'turn_half', 44 / k), 12 / k
    cells = [cell(person, d, None, half, top, below, px * k) for n, d in VIEWS]
    w, h = cells[0].size
    im = Image.new('RGB', (w * 8, h + 70), PAPER)
    d = ImageDraw.Draw(im)
    for i, c in enumerate(cells):
        im.paste(c, (i * w, 0), c)
        t = NAMES[VIEWS[i][0]]
        d.text((i * w + w / 2, h + 26), t, font=font(22), fill=INKC, anchor='mm')
    im.save(out)


def heads(person, out, px=11):
    k, _ = size(person)
    hy, hh = person.head_y, getattr(person, 'head_h', 24)
    views = [('front', 0), ('front-right', 45), ('right', 90), ('back-right', 135), ('front-left', 315), ('left', 270)]
    cells = [cell(person, d, None, hh * .95, hy + hh, -(hy - hh), px * 24 / hh, False) for n, d in views]
    w, h = cells[0].size
    im = Image.new('RGB', (w * len(cells), h), PAPER)
    for i, c in enumerate(cells):
        im.paste(c, (i * w, 0), c)
    im.save(out)


def walk(person, out_strip, out_sheet, px=2.4):
    """The strip: 8 rows (the eight ways she can face), 8 frames each, nothing else,
    for playing back. The sheet: the same with the standing frame and labels."""
    k, top = size(person)
    half, below = 60 / k, 12 / k
    n = person.frames
    rows = [[cell(person, d, i / n, half, top, below, px * k) for i in range(n)] for nm, d in VIEWS]
    stands = [cell(person, d, None, half, top, below, px * k) for nm, d in VIEWS]
    w, h = rows[0][0].size
    strip = Image.new('RGB', (w * n, h * 8), PAPER)
    for r, row in enumerate(rows):
        for i, c in enumerate(row):
            strip.paste(c, (i * w, r * h), c)
    strip.convert('RGB').save(out_strip, quality=90)
    left, head = 250, 60
    sheet = Image.new('RGB', (left + w * (n + 1) + 20, head + (h + 36) * 8), PAPER)
    d = ImageDraw.Draw(sheet)
    for i in range(n + 1):
        d.text((left + i * w + w / 2, 30), 'Stand' if i == 0 else f'Step {i}', font=font(20, True), fill=INKC, anchor='mm')
    for r in range(8):
        y = head + r * (h + 36)
        d.text((20, y + h / 2), NAMES[VIEWS[r][0]].replace(', ', ',\n'), font=font(20), fill=INKC, anchor='lm')
        for i, c in enumerate([stands[r]] + rows[r]):
            sheet.paste(c, (left + i * w, y), c)
        d.line((left, y + h + 16, left + w * (n + 1), y + h + 16), fill=(226, 214, 190), width=2)
    sheet.save(out_sheet, quality=90)
    return w, h


def lineup(out, px=4.4):
    cells = [cell(p, 25 if i % 2 == 0 else 335, None, 42, 192, 12, px) for i, p in enumerate(CAST)]
    w, h = cells[0].size
    im = Image.new('RGB', (w * len(cells) + 120, h + 80), PAPER)
    d = ImageDraw.Draw(im)
    for cm in range(0, 181, 30):                         # a height rule behind them
        y = round((192 - cm) * px)
        d.line((90, y, im.size[0] - 20, y), fill=(226, 214, 190), width=2)
        d.text((80, y), f'{cm} cm', font=font(18), fill=SOFT, anchor='rm')
    for i, c in enumerate(cells):
        im.paste(c, (110 + i * w, 0), c)
        d.text((110 + i * w + w / 2, h + 34), CAST[i].name, font=font(26, True), fill=INKC, anchor='mm')
    im.save(out)


if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    want = sys.argv[2:]
    lineup(f'{out}/cast-line-up.png')
    for p in CAST:
        if want and p.key not in want:
            continue
        print(p.name, flush=True)
        turnaround(p, f'{out}/{p.key}-turnaround.png')
        heads(p, f'{out}/{p.key}-heads.png')
        print('  ', walk(p, f'{out}/{p.key}-walk-strip.jpg', f'{out}/{p.key}-walk-cycles.jpg'), flush=True)
