"""sheets2.py: the screens, the ghosts, the fish and the cast's extra
cycles, as pictures to look at.

    python3 sheets2.py OUT_FOLDER [rooms] [ghosts] [fish] [acts]

Needs cairosvg and Pillow. The game's own pictures are the SVGs
(rooms2.py, frames.py); these are only for the sheets."""
import io, os, sys
sys.path.insert(1, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cast'))
import cairosvg
from PIL import Image, ImageDraw
from svg import Svg
from figure import VIEWS
import sheets, rooms2, fish, ghosts
from cast import CAST

K = 4                                             # dots a room unit
SCALE = {1: (123, .6, 192, .94), 2: (113, .52, 192, .94), 3: (126, .56, 192, .92), 4: (119, .56, 192, .92),
         5: (118, .55, 192, .9), 6: (118, .86, 192, 1.12)}
BY = {p.key: p for p in CAST + ghosts.GHOSTS}
# who stands where in the "in play" pictures: (who, x, y, facing, phase, act, size)
PLAY = {1: [('evelyn', 150, 148, 45, .125, None, 1), ('hob', 143.5, 4.5, 0, None, None, .75)],
        2: [('pettigrew', 85, 129.5, 0, .3, 'talk', 1), ('evelyn', 128, 142, 315, .6, 'idle', 1)],
        3: [('evelyn', 140, 166, 270, .2, 'idle', 1), ('ringer', 284, 140, 315, .2, None, 1)],
        4: [('evelyn', 62, 162, 90, .375, None, 1), ('lady', 262, 152, 315, .3, None, 1)],
        5: [('evelyn', 100, 170, 90, .5, 'take', 1), ('hound', 232, 150, 270, .15, None, 1), ('postman', 60, 132, 45, .4, None, 1)],
        6: [('evelyn', 132, 152, 45, .1, 'idle', 1), ('hob', 232, 128, 315, .2, 'talk', 1)]}
PIECES = {1: ['fence'], 2: ['postdoor', 'signpost'], 3: ['oak', 'hands'], 4: ['sign', 'reeds'], 5: ['briars', 'beech'], 6: []}


def png(svg, w, h):
    return Image.open(io.BytesIO(cairosvg.svg2png(bytestring=svg.text().encode(), output_width=round(w), output_height=round(h)))).convert('RGBA')


def size_at(n, y):
    y0, s0, y1, s1 = SCALE[n]
    t = min(max((y - y0) / (y1 - y0), 0), 1.15)
    return s0 + (s1 - s0) * t


def figure_png(who, deg, phase, act, px):
    """A figure, feet at the bottom middle, px dots a cm."""
    p = BY[who]
    top = getattr(p, 'tall', 186) + 8
    s = Svg(150, top + 14, -75, -top)
    if not isinstance(p, (ghosts.Ghost, ghosts.Hound)):
        s.ellipse(4, 1.5, 20 * getattr(p, 'shadow', 1.0), 4.4, s.radial([(0, '#2a2050', .4), (1, '#2a2050', 0)]))
    p.draw(s, deg, phase, act)
    return png(s, 150 * px, (top + 14) * px), 75 * px, top * px


def room_pictures(out):
    for fn in rooms2.ROOMS:
        R = fn()
        n = R.number
        base = png(R.s, RW * K, RH * K)
        pieces = {name: (png(ps, w * K, h * K), x, y, b) for name, ps, x, y, w, h, b in R.pieces}
        plain = base.copy()
        for name in PIECES[n]:
            im, x, y, b = pieces[name]
            plain.alpha_composite(im, (round(x * K), round(y * K)))
        plain.convert('RGB').save(f'{out}/room{n}-{R.name}.png')
        play = base.copy()
        layers = [(b if b else 0.5, 'piece', name) for name in PIECES[n] for b in [pieces[name][3]]]
        layers += [(y, 'who', spec) for spec in PLAY[n] for y in [spec[2]]]
        for key, kind, what in sorted(layers, key=lambda q: q[0]):
            if kind == 'piece':
                im, x, y, b = pieces[what]
                play.alpha_composite(im, (round(x * K), round(y * K)))
            else:
                who, x, y, deg, ph, act, k = what
                px = K * .375 * size_at(n, y) * k
                im, ox, oy = figure_png(who, deg, ph, act, px)
                play.alpha_composite(im, (round(x * K - ox), round(y * K - oy)))
        if n == 4:
            f3 = png(fish.frame(3), 48 * K, 40 * K)
            play.alpha_composite(f3, (176 * K, (150 - 28) * K))
        if n in (3, 5):
            for i, (x, y) in enumerate(((176, 84), (214, 104), (330, 96)) if n == 5 else ((196, 76), (250, 60))):
                play.alpha_composite(png(ghosts.wisp_frame(i), 24 * K * .8, 32 * K * .8), (x * K, y * K))
        play.convert('RGB').save(f'{out}/room{n}-{R.name}-in-play.png')
        if n in (1, 6):                                # the door, opening
            doors = [pieces[f'door-{i}'] for i in range(4)]
            _, x, y, _ = doors[0]
            K2, pad = 10, 14
            big = png(R.s, RW * K2, RH * K2)
            dw, dh = [(w_, h_) for nm, ps, x_, y_, w_, h_, b_ in R.pieces if nm == 'door-0'][0]
            cw, chh = (dw + 2 * pad) * K2, (dh + 2 * pad) * K2
            strip = Image.new('RGB', (cw * 4, chh))
            for i in range(4):
                ps = [ps_ for nm, ps_, *_ in R.pieces if nm == f'door-{i}'][0]
                crop = big.crop(((x - pad) * K2, (y - pad) * K2, (x - pad) * K2 + cw, (y - pad) * K2 + chh))
                crop.alpha_composite(png(ps, dw * K2, dh * K2), (pad * K2, pad * K2))
                strip.paste(crop.convert('RGB'), (i * cw, 0))
            strip.save(f'{out}/room{n}-door.png')
            opened = base.copy()
            opened.alpha_composite(doors[3][0], (round(x * K), round(y * K)))
            if n == 6:
                lp = pieces['doorlight']
                opened.alpha_composite(lp[0], (round(lp[1] * K), round(lp[2] * K)))
            for name in PIECES[n]:
                im, px_, py_, b = pieces[name]
                opened.alpha_composite(im, (round(px_ * K), round(py_ * K)))
            opened.convert('RGB').save(f'{out}/room{n}-{R.name}-door-open.png')
        print('room', n, R.name, R.s.count, 'shapes', len(R.s.text()) // 1024, 'KB', flush=True)


RW, RH = 384, 192


def ghost_sheets(out):
    sheets.PAPER, sheets.INKC, sheets.SOFT = (38, 52, 62), (226, 238, 236), (150, 172, 176)
    for p in ghosts.GHOSTS:
        sheets.turnaround(p, f'{out}/{p.key}-turnaround.png', 4.0)
        print(p.name, sheets.walk(p, f'{out}/{p.key}-cycle-strip.jpg', f'{out}/{p.key}-cycles.jpg', 2.0), flush=True)
    im = Image.new('RGB', (24 * 12 * 12, 32 * 12), (38, 52, 62))
    for i in range(12):
        w = png(ghosts.wisp_frame(i % 4), 24 * 12, 32 * 12)
        im.paste(w, (i * 24 * 12, 0), w)
    im.save(f'{out}/name-wisps.png')
    sheets.PAPER, sheets.INKC, sheets.SOFT = (244, 236, 218), (58, 42, 34), (150, 128, 108)


def fish_sheet(out):
    k = 10
    im = Image.new('RGB', (48 * k * 6, 40 * k * 2), (86, 126, 140))
    strip = Image.new('RGB', (48 * k * 12, 40 * k), (86, 126, 140))
    d = ImageDraw.Draw(im)
    for i in range(12):
        p = png(fish.frame(i), 48 * k, 40 * k)
        im.paste(p, ((i % 6) * 48 * k, (i // 6) * 40 * k), p)
        strip.paste(p, (i * 48 * k, 0), p)
        d.text(((i % 6) * 48 * k + 16, (i // 6) * 40 * k + 12), str(i + 1), font=sheets.font(26, True), fill=(226, 238, 236))
    im.save(f'{out}/fish-jump.png')
    strip.save(f'{out}/fish-jump-strip.jpg', quality=90)


def act_strips(out, px=2.0):
    """Idle, talk and take, for each of the cast: 8 rows (the eight ways they face) of 8 frames."""
    for p in CAST:
        k, top = sheets.size(p)
        half, below = 64 / k, 12 / k
        for act in ('idle', 'talk', 'take'):
            cells = [[sheets.cell(p, d, i / 8, half, top, below, px * k) for i in range(8)] for nm, d in VIEWS] if False else None
            w = h = None
            strip = None
            for r, (nm, d) in enumerate(VIEWS):
                for i in range(8):
                    s = Svg(half * 2, top + below, -half, -top)
                    rr = 17 * getattr(p, 'shadow', 1.0)
                    s.ellipse(0, 1.5, rr, rr * .26, s.radial([(0, '#3a2a22', .34), (1, '#3a2a22', 0)]))
                    p.draw(s, d, i / 8, act)
                    c = png(s, half * 2 * px * k, (top + below) * px * k)
                    if strip is None:
                        w, h = c.size
                        strip = Image.new('RGB', (w * 8, h * 8), sheets.PAPER)
                    strip.paste(c, (i * w, r * h), c)
            strip.save(f'{out}/{p.key}-{act}-strip.jpg', quality=88)
        print(p.name, (w, h), flush=True)


if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    want = sys.argv[2:] or ['rooms', 'ghosts', 'fish', 'acts']
    if 'rooms' in want:
        room_pictures(out)
    if 'ghosts' in want:
        ghost_sheets(out)
    if 'fish' in want:
        fish_sheet(out)
    if 'acts' in want:
        act_strips(out)
