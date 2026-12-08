#!/usr/bin/env python3
"""Rex Rocket's close-ups: big, shaded pictures of the characters and of
the stickers on Shrapnel's case, as SVG for GS/OS's own Ink (gradients,
see-through layers, rotation; no text, so names are drawn in our 5 by 7
letters, square by square).

    tools/rexrocket/closeups.py OUT-FOLDER

Our own art throughout: the band names in our letters, our own drawings
of a rose, glasses and a guitar, no logos and no album art."""
import math, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
GLYPHS = {}
for m in re.finditer(r'\[(\d+)\] = "([.#]{35})"', open(os.path.join(HERE, '../../userland/apps/common/letters.h')).read()):
    GLYPHS[chr(int(m.group(1)))] = m.group(2)

INK = '#16121c'

def letters(text, x, y, size, fill, gap=1, centre=False):
    """Our 5 by 7 letters as squares; one path, so one fill (or gradient)."""
    width = (len(text) * 6 - 1) * size
    if centre:
        x -= width / 2
    d = []
    for k, ch in enumerate(text):
        g = GLYPHS.get(ch)
        if not g:
            continue
        for i, c in enumerate(g):
            if c == '#':
                px, py = x + (k * 6 + i % 5) * size, y + (i // 5) * size
                d.append(f'M{px:.1f} {py:.1f}h{size - gap:.1f}v{size - gap:.1f}h{-(size - gap):.1f}z')
    return ' '.join(d)

def name_plate(text, w, h, fill):
    """The name in our letters, on a dark band across the bottom."""
    t = letters(text, w / 2, h - 92, 8, None, 1, True)
    return (f'<linearGradient id="band" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{INK}" stop-opacity="0"/>'
            f'<stop offset="0.35" stop-color="{INK}" stop-opacity="0.85"/><stop offset="1" stop-color="{INK}" stop-opacity="0.95"/></linearGradient>'
            f'<rect y="{h - 140}" width="{w}" height="140" fill="url(#band)"/>'
            f'<path d="{t}" fill="#000000" transform="translate(5 5)"/><path d="{t}" fill="{fill}"/>')

def cursor(x, baseline, height):
    """GS/OS's cursor, as in Ada.64 (U+F814): a checker of 5 by 5 square
    blocks, top left filled, as tall as a capital, on the baseline."""
    b = height / 5
    return ' '.join(f'M{x + i * b:.1f} {baseline - height + j * b:.1f}h{b:.1f}v{b:.1f}h{-b:.1f}z'
                    for j in range(5) for i in range(5) if (i + j) % 2 == 0)

def svg(w, h, label, defs, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" aria-label="{label}">\n'
            f'<title>{label}</title>\n<defs>\n{defs}\n</defs>\n{body}\n</svg>\n')

def _stops(stops):
    return ''.join(f'<stop offset="{t[0]}" stop-color="{t[1]}"' + (f' stop-opacity="{t[2]}"' if len(t) > 2 else '') + '/>'
                   for t in stops)

def _attrs(base, extra):
    """base settings, with any in `extra` (written as in SVG) taking their place."""
    given = dict(re.findall(r'(\w+)="([^"]*)"', extra))
    base.update(given)
    return ' '.join(f'{k}="{v}"' for k, v in base.items() if v is not None)

def lin(id, stops, x1=0, y1=0, x2=0, y2=1, extra=''):
    return f'<linearGradient {_attrs({"id": id, "x1": x1, "y1": y1, "x2": x2, "y2": y2}, extra)}>{_stops(stops)}</linearGradient>'

def rad(id, stops, cx=0.5, cy=0.5, r=0.5, fx=None, fy=None, extra=''):
    return f'<radialGradient {_attrs({"id": id, "cx": cx, "cy": cy, "r": r, "fx": fx, "fy": fy}, extra)}>{_stops(stops)}</radialGradient>'

def city(y0, w, h, seed, base='#140c26', lit=('#ff4fb0', '#ffd860', '#50e0ff')):
    """A row of buildings with lit windows."""
    out, x, k = [], -10, seed
    while x < w:
        k = (k * 1103515245 + 12345) & 0x7fffffff
        bw = 40 + k % 70
        bh = 90 + (k >> 8) % 220
        out.append(f'<rect x="{x}" y="{y0 + h - bh}" width="{bw}" height="{bh}" fill="{base}"/>')
        for wy in range(y0 + h - bh + 12, y0 + h - 8, 16):
            for wx in range(x + 8, x + bw - 8, 12):
                k = (k * 1103515245 + 12345) & 0x7fffffff
                if k % 5 == 0:
                    out.append(f'<rect x="{wx}" y="{wy}" width="5" height="7" fill="{lit[k % 3]}" opacity="0.8"/>')
        x += bw + 4
    return '\n'.join(out)

# ---- Rex ----

def rex():
    W, H = 600, 760
    defs = '\n'.join([
        rad('bg', [(0, '#5a1f86'), (0.55, '#2a1050'), (1, '#0c0618')], 0.5, 0.38, 0.75),
        rad('halo', [(0, '#ff3fa0', 0.75), (0.6, '#ff3fa0', 0.2), (1, '#ff3fa0', 0)]),
        rad('skin', [(0, '#ffe0bf'), (0.45, '#f6b483'), (1, '#b8653c')], 0.5, 0.5, 0.62, 0.36, 0.32),
        lin('neck', [(0, '#a8552e'), (0.5, '#e8a070'), (1, '#c07040')], 0, 0, 1, 0),
        lin('hair', [(0, '#fff7c2'), (0.35, '#ffd447'), (1, '#b97d12')]),
        lin('hair_side', [(0, '#e0aa30'), (1, '#8a5a10')]),
        lin('shades', [(0, '#1a1030'), (0.42, '#3a1a5c'), (0.47, '#ff3fa0'), (0.58, '#ffb0d8'), (0.6, '#40e0ff'),
                       (0.78, '#1a4a8a'), (1, '#0a0716')]),
        lin('tee', [(0, '#ffffff'), (1, '#b8b8cc')]),
        lin('vest_l', [(0, '#ff5a5f'), (0.6, '#d81c30'), (1, '#6a0c18')], 0, 0, 1, 1),
        lin('vest_r', [(0, '#6a0c18'), (0.5, '#c01428'), (1, '#ff4a52')], 0, 1, 1, 0),
        lin('name', [(0, '#fff7c2'), (0.5, '#ffd447'), (1, '#ff8a2a')], extra='gradientUnits="userSpaceOnUse" y1="668" y2="716"'),
        rad('cheek', [(0, '#ff6a5a', 0.35), (1, '#ff6a5a', 0)]),
    ])
    o = f'stroke="{INK}" stroke-width="6" stroke-linejoin="round"'
    body = f'''
<rect width="{W}" height="{H}" fill="url(#bg)"/>
<circle cx="300" cy="330" r="290" fill="url(#halo)"/>
{city(440, W, 240, 7)}
<rect y="640" width="{W}" height="120" fill="{INK}" opacity="0.55"/>
<!-- shoulders: white tee under the red vest -->
<path d="M36 760 C50 622 136 560 230 530 L370 530 C464 560 550 622 564 760 Z" fill="url(#tee)" {o}/>
<!-- neck -->
<path d="M240 430 L238 540 Q300 578 362 540 L360 430 Z" fill="url(#neck)" {o}/>
<path d="M240 468 Q300 522 360 468 L360 430 L240 430 Z" fill="#6a2a18" opacity="0.45"/>
<path d="M238 536 Q300 574 362 536" stroke="#9a9ab4" stroke-width="10" fill="none" opacity="0.8"/>
<path d="M36 760 C50 622 136 560 226 532 L262 624 L248 760 Z" fill="url(#vest_l)" {o}/>
<path d="M564 760 C550 622 464 560 374 532 L338 624 L352 760 Z" fill="url(#vest_r)" {o}/>
<path d="M96 640 C130 600 176 580 220 568" stroke="#ff9a9a" stroke-width="6" fill="none" opacity="0.7" stroke-linecap="round"/>
<path d="M262 624 L248 760 M338 624 L352 760" stroke="{INK}" stroke-width="3" opacity="0.4"/>
<!-- ears -->
<ellipse cx="198" cy="338" rx="24" ry="40" fill="#e09060" {o}/>
<ellipse cx="402" cy="338" rx="24" ry="40" fill="#c87850" {o}/>
<path d="M190 322 Q200 338 192 356 M410 322 Q400 338 408 356" stroke="#8a3a20" stroke-width="4" fill="none"/>
<!-- the head: a square hero's jaw -->
<path d="M206 236 C200 320 204 396 228 440 C252 478 282 494 300 494 C318 494 348 478 372 440 C396 396 400 320 394 236 Z" fill="url(#skin)" {o}/>
<path d="M394 250 C398 330 394 400 372 440 C352 472 326 488 304 492 C340 470 362 430 368 380 C374 330 372 280 366 248 Z" fill="#7a2a14" opacity="0.32"/>
<path d="M378 300 C388 360 382 420 362 450" stroke="#46e0ff" stroke-width="7" fill="none" opacity="0.75" stroke-linecap="round"/>
<ellipse cx="250" cy="400" rx="34" ry="22" fill="url(#cheek)"/>
<ellipse cx="352" cy="400" rx="30" ry="20" fill="url(#cheek)"/>
<!-- nose, smirk, chin -->
<path d="M300 352 C296 380 290 392 284 400 Q298 410 316 402" stroke="#9a4a28" stroke-width="5" fill="none" stroke-linecap="round" stroke-linejoin="round"/>
<path d="M292 356 C290 372 288 384 286 392" stroke="#ffe8d0" stroke-width="4" fill="none" opacity="0.8" stroke-linecap="round"/>
<path d="M258 432 Q298 446 344 420" stroke="#6a2418" stroke-width="6" fill="none" stroke-linecap="round"/>
<path d="M340 412 L350 424" stroke="#6a2418" stroke-width="5" stroke-linecap="round"/>
<path d="M276 448 Q300 456 322 446" stroke="#ffd0b0" stroke-width="4" fill="none" opacity="0.7" stroke-linecap="round"/>
<path d="M300 470 L300 486" stroke="#9a4a28" stroke-width="4" stroke-linecap="round"/>
<!-- one eyebrow up, over the shades -->
<path d="M330 278 Q356 262 384 272" stroke="#b97d12" stroke-width="9" fill="none" stroke-linecap="round"/>
<!-- wraparound shades, the city in them -->
<path d="M200 296 L400 296 L396 342 Q366 374 322 356 L300 340 L278 356 Q234 374 204 342 Z" fill="url(#shades)" stroke="#07050e" stroke-width="7" stroke-linejoin="round"/>
<path d="M216 306 L268 306 L236 350 Q220 346 212 336 Z" fill="#ffffff" opacity="0.28"/>
<path d="M330 306 L346 306 L320 350 L310 346 Z" fill="#ffffff" opacity="0.22"/>
<path d="M286 300 L314 300" stroke="#ffffff" stroke-width="3" opacity="0.5"/>
<!-- the flat-top -->
<path d="M205 232 L203 306 L216 300 L222 244 Z" fill="url(#hair_side)" {o}/>
<path d="M395 232 L397 306 L384 300 L378 244 Z" fill="url(#hair_side)" {o}/>
<path d="M198 246 L194 140 Q196 118 222 116 L378 116 Q404 118 406 140 L402 246 Q300 226 198 246 Z" fill="url(#hair)" {o}/>
{''.join(f'<path d="M{x} 128 L{x + 1} 232" stroke="#c9901a" stroke-width="3" opacity="0.45"/>' for x in range(216, 394, 14))}
<path d="M210 124 L390 124 L389 138 L211 138 Z" fill="#ffffff" opacity="0.45"/>
<path d="M398 140 L395 236" stroke="#46e0ff" stroke-width="6" opacity="0.6" stroke-linecap="round"/>
{name_plate('REX ROCKET', W, H, 'url(#name)')}
'''
    return svg(W, H, 'Rex Rocket', defs, body)

# ---- Maddox Grim ----

def records(y0, h, w, seed):
    """Racks of record sleeves behind him, soft."""
    out, k, x = [], seed, 0
    colours = ['#c0303a', '#2f6fd6', '#ffcc33', '#39c46a', '#8a5cf0', '#f0ece0', '#ff8a3a', '#2a2a34', '#e05a9a']
    while x < w:
        k = (k * 1103515245 + 12345) & 0x7fffffff
        sw = 10 + k % 14
        sh = h - (k >> 7) % 30
        out.append(f'<rect x="{x}" y="{y0 + h - sh}" width="{sw}" height="{sh}" fill="{colours[k % len(colours)]}" opacity="0.55"/>')
        x += sw + 2
    return '\n'.join(out)

MADDOX_FACE = """
<path d="M244 228 Q300 216 356 228 M252 246 Q300 236 348 246" stroke="#a06a5a" stroke-width="3" fill="none" opacity="0.7"/>
<path d="M226 330 l-14 -6 M226 340 l-16 2 M374 330 l14 -6 M374 340 l16 2" stroke="#9a5a4a" stroke-width="3" stroke-linecap="round" opacity="0.8"/>
<path d="M252 400 Q246 430 258 452 M348 400 Q354 430 342 452" stroke="#9a5a4a" stroke-width="4" fill="none" opacity="0.6" stroke-linecap="round"/>
<!-- grey hair swept back, a high forehead -->
<path d="M214 300 C200 220 220 160 280 148 C340 140 392 170 392 250 L384 300 C380 240 366 210 340 200 C310 192 300 210 300 210 C290 200 240 196 226 240 Z" fill="url(#hair)" stroke="#16121c" stroke-width="6" stroke-linejoin="round"/>
<path d="M240 200 Q280 170 340 180 M232 230 Q270 196 330 196" stroke="#ffffff" stroke-width="3" fill="none" opacity="0.6"/>
<!-- brows, heavy lids, liner gone soft -->
<path d="M240 290 Q264 276 288 288 M312 288 Q336 276 360 290" stroke="#d8dce4" stroke-width="8" fill="none" stroke-linecap="round"/>
<path d="M246 314 Q266 302 286 314 Q266 324 246 314 Z M314 314 Q334 302 354 314 Q334 324 314 314 Z" fill="#2a1a2a"/>
<path d="M244 312 Q266 298 288 312 M312 312 Q334 298 356 312" stroke="#4a2a4a" stroke-width="5" fill="none" opacity="0.8"/>
<circle cx="268" cy="314" r="5" fill="#8ac0e0"/><circle cx="336" cy="314" r="5" fill="#8ac0e0"/>
<!-- the long nose -->
<path d="M302 320 C300 360 296 384 288 400 Q300 412 318 402" stroke="#9a5a4a" stroke-width="5" fill="none" stroke-linecap="round" stroke-linejoin="round"/>
<!-- the monocle, in his left eye, on its gold chain -->
<path d="M358 326 C380 380 372 460 404 540" stroke="url(#gold_line)" stroke-width="3" fill="none"/>
<circle cx="336" cy="314" r="27" fill="url(#lens)"/>
<circle cx="336" cy="314" r="27" fill="none" stroke="#3a2408" stroke-width="9"/>
<circle cx="336" cy="314" r="27" fill="none" stroke="url(#gold)" stroke-width="5"/>
<path d="M318 302 Q326 292 340 292" stroke="#ffffff" stroke-width="4" fill="none" stroke-linecap="round" opacity="0.8"/>
<!-- a wry, thin smile -->
<path d="M266 442 Q300 452 338 436" stroke="#7a3a3a" stroke-width="5" fill="none" stroke-linecap="round"/>
<path d="M336 434 L344 428" stroke="#7a3a3a" stroke-width="4" stroke-linecap="round"/>
<path d="M286 474 Q300 480 314 474" stroke="#9a5a4a" stroke-width="3" fill="none" opacity="0.6"/>
"""

def maddox():
    W, H = 600, 760
    defs = '\n'.join([
        rad('bg', [(0, '#7a4a2a'), (0.6, '#3a1e14'), (1, '#140a08')], 0.5, 0.35, 0.8),
        rad('lamp', [(0, '#ffd890', 0.55), (1, '#ffd890', 0)]),
        rad('skin', [(0, '#ffe6d6'), (0.5, '#eab8a0'), (1, '#9a6050')], 0.5, 0.45, 0.62, 0.4, 0.3),
        lin('neck', [(0, '#8a5040'), (0.5, '#e0a890'), (1, '#9a6050')], 0, 0, 1, 0),
        lin('hair', [(0, '#f4f4f8'), (0.5, '#b8bcc8'), (1, '#6c7080')]),
        lin('tail', [(0, '#d8dce4'), (1, '#5a5e6c')], 0, 0, 1, 0),
        lin('jacket', [(0, '#3060c8'), (0.55, '#1a3478'), (1, '#0a1430')], 0, 0, 0.4, 1),
        lin('gold', [(0, '#fff2b0'), (0.4, '#e8b440'), (1, '#8a5a14')]),
        lin('gold_line', [(0, '#fff2b0'), (0.5, '#e8b440'), (1, '#8a5a14')], extra='gradientUnits="userSpaceOnUse" y1="300" y2="380" spreadMethod="reflect"'),
        lin('frill', [(0, '#ffffff'), (1, '#a8a8b8')]),
        lin('name', [(0, '#fff2b0'), (0.5, '#e8b440'), (1, '#c06a20')], extra='gradientUnits="userSpaceOnUse" y1="668" y2="716"'),
        lin('lens', [(0, '#ffffff', 0.6), (1, '#c0e0ff', 0.25)]),
    ])
    o = f'stroke="{INK}" stroke-width="6" stroke-linejoin="round"'
    braid = []
    for i in range(5):
        y = 590 + i * 30
        for side in (-1, 1):
            x0 = 300 + side * 34
            x1 = 300 + side * (120 - i * 6)
            braid.append(f'<path d="M{x0} {y} L{x1} {y}" stroke="url(#gold_line)" stroke-width="9" stroke-linecap="round"/>')
            braid.append(f'<circle cx="{x1}" cy="{y}" r="9" fill="none" stroke="url(#gold)" stroke-width="6"/>')
            braid.append(f'<circle cx="{x0 - side * 4}" cy="{y}" r="7" fill="url(#gold)" stroke="{INK}" stroke-width="2"/>')
    fringe = ''.join(f'<path d="M{x} 556 L{x + 2} 590" stroke="url(#gold_line)" stroke-width="5" stroke-linecap="round"/>'
                     for x in list(range(96, 176, 9)) + list(range(428, 508, 9)))
    frills = ''.join(f'<path d="M{300 - w} {y} Q300 {y + 26} {300 + w} {y} Q{300 + w - 6} {y + 16} 300 {y + 30} Q{300 - w + 6} {y + 16} {300 - w} {y} Z" '
                     f'fill="url(#frill)" stroke="#6a6a7a" stroke-width="3"/>'
                     for y, w in [(560, 46), (592, 42), (624, 38), (656, 34), (688, 30)])
    body = f'''
<rect width="{W}" height="{H}" fill="url(#bg)"/>
{records(380, 120, W, 3)}
<rect x="0" y="498" width="{W}" height="10" fill="#2a160c"/>
{records(250, 110, W, 11)}
<rect x="0" y="358" width="{W}" height="10" fill="#2a160c"/>
<circle cx="180" cy="160" r="260" fill="url(#lamp)"/>
<!-- the ponytail, down over his shoulder -->
<path d="M376 300 C430 330 440 420 420 520 C412 560 400 590 392 610 C380 600 386 560 388 520 C396 430 384 360 360 330 Z" fill="url(#tail)" {o}/>
<path d="M398 470 L432 478" stroke="#2a1a3a" stroke-width="12" stroke-linecap="round"/>
<!-- the hussar jacket -->
<path d="M40 760 C50 620 130 556 236 534 L364 534 C470 556 550 620 560 760 Z" fill="url(#jacket)" {o}/>
<path d="M90 560 Q130 540 180 552 L176 590 Q130 584 96 596 Z M510 560 Q470 540 420 552 L424 590 Q470 584 504 596 Z" fill="url(#gold)" stroke="{INK}" stroke-width="4"/>
{fringe}
{''.join(braid)}
<path d="M250 534 L300 760 L350 534 Z" fill="#e8e8f0" {o}/>
{frills}
<!-- his reading glasses, on their chain -->
<path d="M246 540 Q230 640 262 690 M354 540 Q372 640 338 690" stroke="url(#gold)" stroke-width="3" fill="none"/>
<path d="M262 690 Q262 712 286 712 Q298 712 300 700 Q302 712 314 712 Q338 712 338 690 Z" fill="url(#lens)" stroke="url(#gold)" stroke-width="5" stroke-linejoin="round"/>
<!-- neck -->
<path d="M258 440 L254 548 Q300 570 346 548 L342 440 Z" fill="url(#neck)" {o}/>
<path d="M276 470 L282 540 M324 470 L318 540" stroke="#8a5040" stroke-width="3" opacity="0.6"/>
<!-- ears -->
<ellipse cx="214" cy="340" rx="20" ry="36" fill="#d8a090" {o}/>
<ellipse cx="386" cy="340" rx="20" ry="36" fill="#c09080" {o}/>
<!-- the face: long, gaunt, theatrical -->
<path d="M220 240 C214 320 218 400 240 450 C260 492 284 508 300 508 C316 508 340 492 360 450 C382 400 386 320 380 240 C370 170 230 170 220 240 Z" fill="url(#skin)" {o}/>
<path d="M380 260 C384 330 380 410 360 450 C344 484 322 500 306 506 C336 480 352 440 356 390 C360 340 360 290 352 256 Z" fill="#6a3028" opacity="0.3"/>
{MADDOX_FACE}
{name_plate('MADDOX GRIM', W, H, 'url(#name)')}
'''
    return svg(W, H, 'Maddox Grim', defs, body)

# ---- Shrapnel ----

AMBER, AMBER_HI, AMBER_LO, AMBER_DARK = '#ffa62a', '#ffe0a0', '#b05a00', '#2a1000'

SHRAPNEL_FACE = f"""
<circle cx="300" cy="350" r="200" fill="url(#glow)"/>
<!-- neck, and the studded collar -->
<path d="M252 432 L246 502 L354 502 L348 432 Z" fill="{AMBER_LO}"/>
<path d="M252 440 Q300 480 348 440 L348 432 L252 432 Z" fill="{AMBER_DARK}" opacity="0.5"/>
<path d="M226 494 Q300 516 374 494 L376 516 Q300 538 224 516 Z" fill="{AMBER_DARK}" stroke="{AMBER}" stroke-width="3"/>
{''.join(f'<circle cx="{x}" cy="{505 + abs(x - 300) // 14}" r="5" fill="{AMBER_HI}"/>' for x in range(238, 370, 16))}
<!-- the face: wide cheekbones, a pointed chin -->
<path d="M204 298 C200 356 214 402 244 434 C266 458 286 468 302 468 C318 468 338 458 360 434 C390 402 402 356 398 298 C390 226 212 226 204 298 Z" fill="url(#face)" stroke="{AMBER_DARK}" stroke-width="5"/>
<path d="M396 300 C400 360 388 404 360 434 C342 454 324 464 308 466 C342 434 362 398 368 352 C370 322 370 300 364 276 Z" fill="{AMBER_DARK}" opacity="0.38"/>
<path d="M226 384 Q250 404 280 398 M322 398 Q352 404 376 382" stroke="{AMBER_LO}" stroke-width="5" fill="none" stroke-linecap="round" opacity="0.8"/>
<path d="M232 300 Q236 330 250 350" stroke="{AMBER_HI}" stroke-width="4" fill="none" opacity="0.5" stroke-linecap="round"/>
<path d="M286 452 Q302 460 318 452" stroke="{AMBER_HI}" stroke-width="4" fill="none" opacity="0.7" stroke-linecap="round"/>
<!-- the shaved side: lines cut in -->
<path d="M368 246 C392 268 400 300 398 336 L380 336 C382 300 374 274 358 256 Z" fill="{AMBER_LO}"/>
{''.join(f'<path d="M{366 + i * 6} {256 + i * 4} L{362 + i * 7} 334" stroke="{AMBER_DARK}" stroke-width="2"/>' for i in range(5))}
<!-- her ear and its hoops -->
<path d="M206 322 C192 318 190 352 204 362" fill="{AMBER}" stroke="{AMBER_DARK}" stroke-width="4"/>
<circle cx="200" cy="366" r="9" fill="none" stroke="{AMBER_HI}" stroke-width="3"/>
<circle cx="202" cy="388" r="7" fill="none" stroke="{AMBER_HI}" stroke-width="3"/>
<!-- the spiky fringe, swept across -->
<path d="M196 330 L184 252 L212 270 L206 212 L244 240 L252 186 L284 226 L306 176 L324 224 L360 190 L356 238 L392 226 L370 262 L354 270 C324 262 300 282 284 304 C262 292 236 302 222 336 Z" fill="url(#hair)" stroke="{AMBER_DARK}" stroke-width="5" stroke-linejoin="round"/>
<path d="M214 256 L240 292 M250 214 L272 272 M296 204 L302 262 M334 222 L322 262 M362 236 L340 262" stroke="{AMBER_LO}" stroke-width="4" stroke-linecap="round"/>
<path d="M236 228 L246 248 M288 196 L290 214 M330 206 L326 224" stroke="#ffffff" stroke-width="3" stroke-linecap="round" opacity="0.6"/>
<!-- brows, sharp -->
<path d="M236 314 L286 320 M318 318 L366 306" stroke="{AMBER_DARK}" stroke-width="7" stroke-linecap="round"/>
<!-- eyes: whites, irises, heavy winged liner -->
<path d="M240 344 Q262 328 288 342 Q264 356 240 344 Z M314 342 Q340 328 364 344 Q340 356 314 342 Z" fill="{AMBER_HI}"/>
<circle cx="266" cy="343" r="8" fill="{AMBER_DARK}"/><circle cx="338" cy="343" r="8" fill="{AMBER_DARK}"/>
<circle cx="269" cy="340" r="3" fill="#ffffff"/><circle cx="341" cy="340" r="3" fill="#ffffff"/>
<path d="M236 344 Q262 324 292 340 L302 332 M312 340 Q340 324 366 344 L384 334" stroke="{AMBER_DARK}" stroke-width="7" fill="none" stroke-linecap="round" stroke-linejoin="round"/>
<path d="M244 352 Q264 360 286 348 M318 348 Q340 360 360 352" stroke="{AMBER_DARK}" stroke-width="3" fill="none"/>
<!-- nose, and its ring -->
<path d="M302 350 C300 370 296 382 290 390 Q302 398 314 390" stroke="{AMBER_DARK}" stroke-width="4" fill="none" stroke-linecap="round"/>
<path d="M298 352 L294 378" stroke="{AMBER_HI}" stroke-width="3" opacity="0.6" stroke-linecap="round"/>
<circle cx="292" cy="396" r="6" fill="none" stroke="{AMBER_HI}" stroke-width="3"/>
<!-- lips and the grin -->
<path d="M254 412 Q280 404 302 410 Q324 404 352 410 Q330 418 302 416 Q276 420 254 412 Z" fill="{AMBER_LO}"/>
<path d="M256 412 Q302 452 352 408 Q302 424 256 412 Z" fill="{AMBER_HI}" stroke="{AMBER_DARK}" stroke-width="5" stroke-linejoin="round"/>
<path d="M276 434 Q302 446 330 432" stroke="{AMBER_LO}" stroke-width="3" fill="none"/>
<path d="M350 406 L360 398" stroke="{AMBER_DARK}" stroke-width="4" stroke-linecap="round"/>
"""

def stud(x, y, r=9):
    return f'<circle cx="{x}" cy="{y}" r="{r}" fill="url(#stud)" stroke="#0a080c" stroke-width="2"/>'

def shrapnel():
    W, H = 600, 760
    defs = '\n'.join([
        rad('bg', [(0, '#1e4a5a'), (0.6, '#10202e'), (1, '#06080e')], 0.5, 0.4, 0.8),
        lin('arm', [(0, '#b8653c'), (0.4, '#f6b483'), (1, '#9a4a28')]),
        lin('strap', [(0, '#3a3440'), (0.5, '#1c1822'), (1, '#0a080c')]),
        rad('stud', [(0, '#ffffff'), (0.4, '#c8d0dc'), (1, '#4a5260')], 0.5, 0.5, 0.5, 0.35, 0.3),
        lin('case', [(0, '#7a7c88'), (0.12, '#4c4e58'), (0.85, '#2c2c34'), (1, '#18181e')]),
        lin('bezel', [(0, '#16161c'), (1, '#3c3c46')]),
        rad('screen', [(0, '#4a2200'), (0.7, '#220e00'), (1, '#0e0500')], 0.5, 0.45, 0.65),
        rad('glow', [(0, '#ff9a20', 0.35), (1, '#ff9a20', 0)]),
        rad('face', [(0, '#ffc060'), (0.6, '#ff9a20'), (1, '#c86800')], 0.45, 0.4, 0.6),
        lin('hair', [(0, '#fff0c8'), (1, '#ffb040')]),
        lin('lines', [(0, '#000000', 0.45), (0.5, '#000000', 0.45), (0.5, '#000000', 0), (1, '#000000', 0)],
            extra='gradientUnits="userSpaceOnUse" y1="0" y2="6" spreadMethod="repeat"'),
        lin('glass', [(0, '#ffffff', 0.18), (0.4, '#ffffff', 0.04), (1, '#ffffff', 0)], 0, 0, 1, 1),
        lin('tape', [(0, '#b8b8c0'), (1, '#8a8a94')]),
        lin('pin', [(0, '#ffffff'), (1, '#8a92a0')]),
        lin('name', [(0, '#ffe0a0'), (0.5, '#ffa62a'), (1, '#ff6a00')], extra='gradientUnits="userSpaceOnUse" y1="668" y2="716"'),
    ])
    straps = ''.join(stud(x, y) for y in (96, 696) for x in range(130, 480, 44))
    body = f'''
<rect width="{W}" height="{H}" fill="url(#bg)"/>
<!-- Rex's arm, and the studded strap -->
<path d="M150 0 L450 0 L450 760 L150 760 Z" fill="url(#arm)"/>
<rect x="110" y="40" width="380" height="112" rx="14" fill="url(#strap)" stroke="#06050a" stroke-width="5"/>
<rect x="110" y="640" width="380" height="112" rx="14" fill="url(#strap)" stroke="#06050a" stroke-width="5"/>
{straps}
<!-- a safety pin through the strap -->
<path d="M150 128 L262 128 Q276 128 276 138 Q276 148 262 148 L160 148" fill="none" stroke="url(#pin)" stroke-width="5" stroke-linecap="round"/>
<circle cx="152" cy="138" r="13" fill="none" stroke="url(#pin)" stroke-width="5"/>
<!-- the case: chunky, home-made -->
<rect x="70" y="130" width="460" height="530" rx="40" fill="url(#case)" stroke="#0a0a0e" stroke-width="7"/>
<rect x="84" y="142" width="432" height="10" rx="5" fill="#ffffff" opacity="0.25"/>
{''.join(f'<circle cx="{x}" cy="{y}" r="11" fill="url(#stud)" stroke="#0a0a0e" stroke-width="3"/><path d="M{x - 6} {y} h12" stroke="#2a2a32" stroke-width="3"/>' for x, y in [(104, 166), (496, 166), (104, 624), (496, 624)])}
<rect x="530" y="250" width="22" height="50" rx="6" fill="#d02830" stroke="#0a0a0e" stroke-width="4"/>
<rect x="530" y="320" width="22" height="50" rx="6" fill="#e8b020" stroke="#0a0a0e" stroke-width="4"/>
<!-- the screen -->
<rect x="112" y="186" width="376" height="420" rx="26" fill="url(#bezel)"/>
<rect x="130" y="204" width="340" height="384" rx="18" fill="url(#screen)"/>
<g clip-path="url(#in_screen)">
{SHRAPNEL_FACE}
<path d="{letters('HI REX.', 150, 548, 5, None, 1)}" fill="{AMBER}"/>
<path d="{cursor(366, 583, 35)}" fill="{AMBER}"/>
<rect x="130" y="204" width="340" height="384" fill="url(#lines)"/>
</g>
<rect x="130" y="204" width="340" height="384" rx="18" fill="url(#glass)"/>
<!-- gaffer tape over a corner, and over the crack in the case -->
<path d="M58 222 L188 118 L214 150 L84 254 Z" fill="url(#tape)" opacity="0.95"/>
{''.join(f'<path d="M{70 + i * 13} {236 - i * 10} l8 -6" stroke="#6a6a74" stroke-width="2"/>' for i in range(9))}
<path d="M420 650 L544 560 L560 586 L436 676 Z" fill="url(#tape)" opacity="0.95"/>
{name_plate('SHRAPNEL', W, H, 'url(#name)')}
'''
    clip = '<clipPath id="in_screen"><rect x="130" y="204" width="340" height="384" rx="18"/></clipPath>'
    return svg(W, H, 'Shrapnel', defs + '\n' + clip, body)

# ---- The stickers on the back of Shrapnel's case ----

def sticker(x, y, w, h, angle, face, content, peel=True, r=14):
    """One sticker: shadow, white edge, its face, its picture, a shine,
    and (often) a corner coming up."""
    curl = (f'<path d="M{w - 46} 0 L{w} 0 L{w} 46 Z" fill="#141018" opacity="0.35" transform="translate(-6 6)"/>'
            f'<path d="M{w - 46} -1 L{w + 1} -1 L{w + 1} 46 Z" fill="#3a3c44"/>'
            f'<path d="M{w - 46} 0 Q{w - 30} 30 {w} 46 L{w - 46} 0 Z" fill="url(#curl)" stroke="#b8b0a0" stroke-width="2"/>') if peel else ''
    return (f'<g transform="translate({x} {y}) rotate({angle} {w / 2} {h / 2})">'
            f'<rect x="8" y="10" width="{w}" height="{h}" rx="{r}" fill="#000000" opacity="0.45"/>'
            f'<rect width="{w}" height="{h}" rx="{r}" fill="#f6f2e8"/>'
            f'<rect x="8" y="8" width="{w - 16}" height="{h - 16}" rx="{r - 6}" fill="{face}"/>'
            f'{content}'
            f'<rect x="8" y="8" width="{w - 16}" height="{h - 16}" rx="{r - 6}" fill="url(#shine)"/>'
            f'{curl}</g>')

def rose(cx, cy, s):
    """Our own rose: petals round a tight heart, a stem, a leaf."""
    out = [f'<path d="M{cx} {cy + 30 * s} C{cx - 6 * s} {cy + 70 * s} {cx + 8 * s} {cy + 100 * s} {cx - 4 * s} {cy + 140 * s}" '
           f'stroke="url(#stem)" stroke-width="{7 * s}" fill="none" stroke-linecap="round"/>',
           f'<path d="M{cx - 2 * s} {cy + 84 * s} C{cx - 40 * s} {cy + 60 * s} {cx - 60 * s} {cy + 84 * s} {cx - 64 * s} {cy + 100 * s} '
           f'C{cx - 40 * s} {cy + 104 * s} {cx - 14 * s} {cy + 100 * s} {cx - 2 * s} {cy + 84 * s} Z" fill="url(#leaf)" stroke="#0e3a14" stroke-width="2"/>',
           f'<path d="M{cx - 2 * s} {cy + 84 * s} Q{cx - 34 * s} {cy + 86 * s} {cx - 58 * s} {cy + 98 * s}" stroke="#0e3a14" stroke-width="2" fill="none"/>']
    for k, (dx, dy) in enumerate([(6, 116), (-2, 60), (4, 128)]):
        out.append(f'<path d="M{cx + dx * s} {cy + dy * s} l{8 * s} {-4 * s} l{-6 * s} {8 * s} Z" fill="#1e5a20"/>')
    for i in range(7):
        a = i * 360 / 7
        out.append(f'<ellipse cx="{cx}" cy="{cy - 18 * s}" rx="{22 * s}" ry="{30 * s}" fill="url(#petal)" stroke="#4a0010" stroke-width="2" '
                   f'transform="rotate({a} {cx} {cy})"/>')
    out.append(f'<circle cx="{cx}" cy="{cy}" r="{28 * s}" fill="url(#heart)" stroke="#4a0010" stroke-width="2"/>')
    out.append(f'<path d="M{cx - 14 * s} {cy + 4 * s} C{cx - 16 * s} {cy - 16 * s} {cx + 14 * s} {cy - 20 * s} {cx + 14 * s} {cy} '
               f'C{cx + 14 * s} {cy + 12 * s} {cx - 4 * s} {cy + 14 * s} {cx - 4 * s} {cy + 2 * s} C{cx - 4 * s} {cy - 6 * s} {cx + 6 * s} {cy - 6 * s} {cx + 5 * s} {cy}" '
               f'stroke="#4a0010" stroke-width="{3 * s}" fill="none" stroke-linecap="round"/>')
    out.append(f'<path d="M{cx - 22 * s} {cy - 10 * s} Q{cx - 12 * s} {cy - 26 * s} {cx + 6 * s} {cy - 26 * s}" stroke="#ff9aaa" stroke-width="{3 * s}" fill="none" opacity="0.8" stroke-linecap="round"/>')
    return ''.join(out)

def glasses(cx, cy, s):
    """Dark glasses with white stripes along the lenses."""
    out = []
    for side in (-1, 1):
        lx = cx + side * 62 * s
        lens = (f'M{lx - 52 * s} {cy - 30 * s} Q{lx - 54 * s} {cy - 34 * s} {lx - 46 * s} {cy - 34 * s} L{lx + 46 * s} {cy - 34 * s} '
                f'Q{lx + 54 * s} {cy - 34 * s} {lx + 52 * s} {cy - 26 * s} L{lx + 44 * s} {cy + 22 * s} Q{lx + 40 * s} {cy + 34 * s} {lx + 24 * s} {cy + 34 * s} '
                f'L{lx - 26 * s} {cy + 34 * s} Q{lx - 42 * s} {cy + 34 * s} {lx - 46 * s} {cy + 20 * s} Z')
        out.append(f'<clipPath id="lens{side + 1}"><path d="{lens}"/></clipPath>')
        out.append(f'<path d="{lens}" fill="url(#dark_lens)"/>')
        out.append(f'<g clip-path="url(#lens{side + 1})">' +
                   ''.join(f'<rect x="{lx - 60 * s}" y="{cy + (-26 + k * 14) * s}" width="{120 * s}" height="{6 * s}" fill="#ffffff"/>' for k in range(5)) +
                   '</g>')
        out.append(f'<path d="{lens}" fill="none" stroke="#0a0a10" stroke-width="{6 * s}" stroke-linejoin="round"/>')
    out.append(f'<path d="M{cx - 12 * s} {cy - 24 * s} Q{cx} {cy - 34 * s} {cx + 12 * s} {cy - 24 * s}" stroke="#0a0a10" stroke-width="{7 * s}" fill="none"/>')
    out.append(f'<path d="M{cx - 114 * s} {cy - 28 * s} L{cx - 132 * s} {cy - 22 * s} M{cx + 114 * s} {cy - 28 * s} L{cx + 132 * s} {cy - 22 * s}" stroke="#0a0a10" stroke-width="{6 * s}" stroke-linecap="round"/>')
    return ''.join(out)

def guitar(x, y, angle, s):
    """Our own electric guitar: a double cutaway, a red guard, three pickups."""
    body = ('M0 40 C-4 4 30 -6 46 14 C52 6 62 4 70 12 L78 22 C96 2 128 18 122 52 C118 74 130 94 116 112 '
            'C92 138 28 142 8 112 C-6 92 4 66 0 40 Z')
    guard = 'M40 40 C60 30 80 40 84 60 C88 84 76 104 52 112 C36 116 20 104 30 86 C38 72 30 54 40 40 Z'
    return (f'<g transform="translate({x} {y}) rotate({angle}) scale({s})">'
            f'<rect x="96" y="44" width="150" height="20" rx="4" fill="url(#neck)" stroke="#2a1a0a" stroke-width="3"/>'
            + ''.join(f'<path d="M{110 + k * 14} 44 V64" stroke="#d8d8e0" stroke-width="2"/>' for k in range(10)) +
            f'<path d="M244 40 L290 32 Q300 34 298 46 L296 64 Q294 76 284 74 L244 68 Z" fill="url(#neck)" stroke="#2a1a0a" stroke-width="3"/>'
            + ''.join(f'<circle cx="{256 + k * 12}" cy="{38 + k}" r="4" fill="#d8d8e0"/><circle cx="{256 + k * 12}" cy="{70 - k}" r="4" fill="#d8d8e0"/>' for k in range(3)) +
            f'<path d="{body}" fill="url(#gbody)" stroke="#1a1010" stroke-width="4"/>'
            f'<path d="{guard}" fill="#c01e2a" stroke="#1a1010" stroke-width="2"/>'
            + ''.join(f'<rect x="{50 + k * 16}" y="44" width="9" height="30" rx="3" fill="#1a1a20"/>' for k in range(3)) +
            f'<rect x="102" y="44" width="6" height="30" fill="#c8c8d0"/>'
            + ''.join(f'<circle cx="{70 + k * 12}" cy="{100 - k * 6}" r="6" fill="#e8e0c8" stroke="#1a1010" stroke-width="2"/>' for k in range(3)) +
            f'<path d="M110 54 H292" stroke="#f0f0f0" stroke-width="1" opacity="0.8"/>'
            f'</g>')

def floppy(cx, cy, s):
    """A stylised 5 1/4 inch disk: the sleeve, its label, the hub, the
    long window onto the disk, the index hole and the write notch."""
    x0, y0, w = cx - 60 * s, cy - 60 * s, 120 * s
    return (f'<rect x="{x0 + 5 * s}" y="{y0 + 6 * s}" width="{w}" height="{w}" rx="{6 * s}" fill="#000000" opacity="0.35"/>'
            f'<path d="M{x0 + 6 * s} {y0} H{x0 + w - 6 * s} Q{x0 + w} {y0} {x0 + w} {y0 + 6 * s} V{y0 + 30 * s} H{x0 + w - 8 * s} V{y0 + 42 * s} '
            f'H{x0 + w} V{y0 + w - 6 * s} Q{x0 + w} {y0 + w} {x0 + w - 6 * s} {y0 + w} H{x0 + 6 * s} Q{x0} {y0 + w} {x0} {y0 + w - 6 * s} '
            f'V{y0 + 6 * s} Q{x0} {y0} {x0 + 6 * s} {y0} Z" fill="url(#sleeve)" stroke="#06060a" stroke-width="{3 * s}"/>'
            f'<rect x="{x0 + 14 * s}" y="{y0 + 8 * s}" width="{w - 36 * s}" height="{26 * s}" rx="{2 * s}" fill="url(#label)"/>'
            + ''.join(f'<path d="M{x0 + 20 * s} {y0 + (16 + k * 7) * s} H{x0 + w - 30 * s}" stroke="#8a8aa0" stroke-width="{1.5 * s}"/>' for k in range(3)) +
            f'<path d="M{x0 + 18 * s} {y0 + 14 * s} H{x0 + 50 * s}" stroke="#e0283c" stroke-width="{2.5 * s}"/>'
            f'<circle cx="{cx}" cy="{cy + 6 * s}" r="{19 * s}" fill="url(#disk)"/>'
            f'<circle cx="{cx}" cy="{cy + 6 * s}" r="{11 * s}" fill="url(#no_face)" stroke="#c8c8d8" stroke-width="{2.5 * s}"/>'
            f'<rect x="{cx - 7 * s}" y="{cy + 30 * s}" width="{14 * s}" height="{26 * s}" rx="{7 * s}" fill="url(#disk)"/>'
            f'<circle cx="{cx - 30 * s}" cy="{cy + 8 * s}" r="{3.5 * s}" fill="url(#disk)"/>'
            f'<path d="M{x0 + 10 * s} {y0 + 4 * s} L{x0 + w - 40 * s} {y0 + 4 * s}" stroke="#ffffff" stroke-width="{2 * s}" opacity="0.35"/>')

def stickers():
    W, H = 900, 640
    defs = '\n'.join([
        lin('metal', [(0, '#9aa0ac'), (0.5, '#6c727e'), (1, '#4a4e58')], 0, 0, 1, 1),
        lin('brushed', [(0, '#ffffff', 0.10), (0.5, '#ffffff', 0), (1, '#000000', 0.08)],
            extra='gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="0" y2="4" spreadMethod="repeat"'),
        rad('screw', [(0, '#e8ecf2'), (0.6, '#8a909c'), (1, '#3a3e48')], 0.5, 0.5, 0.5, 0.35, 0.3),
        lin('shine', [(0, '#ffffff', 0.35), (0.35, '#ffffff', 0.05), (0.5, '#ffffff', 0), (1, '#ffffff', 0)], 0, 0, 1, 1),
        lin('curl', [(0, '#ffffff'), (1, '#c8c0b0')], 0, 0, 1, 1),
        rad('petal', [(0, '#ff5a6a'), (0.6, '#d0182c'), (1, '#6a0014')], 0.5, 0.7, 0.7),
        rad('heart', [(0, '#ff4a5a'), (0.7, '#a00c20'), (1, '#5a0010')], 0.45, 0.4, 0.6),
        lin('stem', [(0, '#3ca040'), (1, '#1a5a1e')], 0, 0, 1, 0),
        lin('leaf', [(0, '#7ad070'), (1, '#1e6a24')], 0, 0, 1, 1),
        rad('dm_face', [(0, '#2a2630'), (1, '#0a080c')], 0.3, 0.4, 0.8),
        lin('psb_face', [(0, '#ffb43a'), (1, '#ff7a1a')], 0, 0, 1, 1),
        lin('dark_lens', [(0, '#3a3a48'), (1, '#0a0a10')]),
        lin('no_face', [(0, '#ff7ab8'), (1, '#c02a78')], 0, 0, 1, 1),
        lin('sleeve', [(0, '#3a3848'), (1, '#121018')], 0, 0, 1, 1),
        lin('label', [(0, '#ffffff'), (1, '#d8d4e4')]),
        rad('disk', [(0, '#6a5a48'), (1, '#2a2018')]),
        lin('clash_face', [(0, '#8a9a4a'), (1, '#4a5a24')], 0, 0, 1, 1),
        lin('gbody', [(0, '#fff6dc'), (0.5, '#f0d8a0'), (1, '#b08a50')], 0, 0, 1, 1),
        lin('neck', [(0, '#d09050'), (1, '#7a4a1a')]),
        lin('tape', [(0, '#c4c4cc'), (1, '#8e8e98')]),
    ])
    dm = (rose(78, 92, 0.75) +
          f'<path d="{letters("DEPECHE", 238, 64, 4.4, None, 1, True)}" fill="#f0f0f6"/>'
          f'<path d="{letters("MODE", 238, 110, 4.4, None, 1, True)}" fill="#e0283c"/>')
    psb = (glasses(170, 82, 0.95) +
           f'<path d="{letters("PET SHOP BOYS", 170, 148, 4, None, 1, True)}" fill="#1a1020"/>')
    no = (floppy(115, 78, 0.8) +
          f'<path d="{letters("NEW", 115, 146, 4.5, None, 1, True)}" fill="#ffffff"/>'
          f'<path d="{letters("ORDER", 115, 186, 4.5, None, 1, True)}" fill="#ffffff"/>')
    clash = ('<clipPath id="clash_in"><rect x="8" y="8" width="364" height="214" rx="8"/></clipPath><g clip-path="url(#clash_in)">' +
             guitar(36, 168, -38, 0.58) + '</g>' +
             f'<path d="{letters("THE", 270, 56, 6, None, 1, True)}" fill="#141410"/>'
             f'<path d="{letters("CLASH", 270, 112, 6, None, 1, True)}" fill="#f4ecd0"/>')
    screws = ''.join(f'<circle cx="{x}" cy="{y}" r="14" fill="url(#screw)" stroke="#2a2c34" stroke-width="3"/>'
                     f'<path d="M{x - 8} {y - 3} L{x + 8} {y + 3}" stroke="#2a2c34" stroke-width="4"/>'
                     for x, y in [(44, 44), (856, 44), (44, 596), (856, 596)])
    body = f'''
<rect width="{W}" height="{H}" rx="40" fill="url(#metal)"/>
<rect width="{W}" height="{H}" rx="40" fill="url(#brushed)"/>
<rect x="6" y="6" width="{W - 12}" height="{H - 12}" rx="36" fill="none" stroke="#ffffff" stroke-width="3" opacity="0.3"/>
{screws}
{sticker(470, 330, 380, 230, -6, 'url(#clash_face)', clash)}
{sticker(70, 60, 360, 200, -9, 'url(#dm_face)', dm)}
{sticker(500, 50, 340, 200, 7, 'url(#psb_face)', psb, peel=False)}
{sticker(300, 250, 230, 250, 14, 'url(#no_face)', no)}
<path d="M60 470 L300 420 L310 462 L70 512 Z" fill="url(#tape)" opacity="0.95"/>
{''.join(f'<path d="M{80 + i * 22} {474 - i * 4.6} l4 30" stroke="#6e6e78" stroke-width="2" opacity="0.7"/>' for i in range(10))}
'''
    return svg(W, H, 'Shrapnel stickers', defs, body)

def cast():
    """All three side by side, for a desktop picture: GS/OS showing off."""
    W, H = 1920, 1080
    parts, defs = [], []
    for i, (name, make) in enumerate([('rex', rex), ('shrapnel', shrapnel), ('maddox', maddox)]):
        text = make()
        inner = text[text.index('<defs>') + 6:text.rindex('</svg>')]
        inner = re.sub(r'id="([^"]+)"', lambda m: f'id="{name}_{m.group(1)}"', inner)
        inner = re.sub(r'url\(#([^)]+)\)', lambda m: f'url(#{name}_{m.group(1)})', inner)
        inner = inner.replace('</defs>', '', 1)
        parts.append(f'<g transform="translate({60 + i * 610} 160)">{inner}</g>')
    defs.append(rad('cast_bg', [(0, '#2a1a4a'), (1, '#06040c')], 0.5, 0.5, 0.8))
    title = letters('NEON CITY, 1993', W / 2, 60, 9, None, 1, True)
    body = (f'<rect width="{W}" height="{H}" fill="url(#cast_bg)"/>' + ''.join(parts) +
            f'<path d="{title}" fill="#ff3fa0"/>')
    return svg(W, H, 'Rex Rocket cast', '\n'.join(defs), body)

# ---- Maddox and the Reapers: the poster on his wall ----

def jagged(points, seed, rough=8):
    """A torn edge through the given points: small random zigzags."""
    k, out = seed, []
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        n = max(2, int(math.hypot(x1 - x0, y1 - y0) / 10))
        for i in range(n):
            k = (k * 1103515245 + 12345) & 0x7fffffff
            t = i / n
            j = (k % (2 * rough)) - rough
            dx, dy = x1 - x0, y1 - y0
            l = math.hypot(dx, dy) or 1
            out.append((x0 + dx * t - dy / l * j, y0 + dy * t + dx / l * j))
    out.append(points[-1])
    return ' '.join(f'L{x:.1f} {y:.1f}' for x, y in out)

def silhouette(cx, base, s, hat=False, tail=False):
    """A New Romantic in black against the light: hussar shoulders, a
    frill, the hair up; the leader in a tricorn."""
    out = [f'<path d="M{cx - 46 * s} {base} C{cx - 44 * s} {base - 70 * s} {cx - 30 * s} {base - 96 * s} {cx - 16 * s} {base - 104 * s} '
           f'L{cx + 16 * s} {base - 104 * s} C{cx + 30 * s} {base - 96 * s} {cx + 44 * s} {base - 70 * s} {cx + 46 * s} {base} Z" fill="#07040c"/>',
           f'<path d="M{cx - 40 * s} {base - 90 * s} q{-10 * s} {6 * s} {-12 * s} {16 * s} h{22 * s} Z M{cx + 40 * s} {base - 90 * s} q{10 * s} {6 * s} {12 * s} {16 * s} h{-22 * s} Z" fill="#07040c"/>',
           f'<rect x="{cx - 8 * s}" y="{base - 120 * s}" width="{16 * s}" height="{20 * s}" fill="#07040c"/>',
           f'<ellipse cx="{cx}" cy="{base - 136 * s}" rx="{16 * s}" ry="{20 * s}" fill="#07040c"/>']
    if hat:
        out.append(f'<path d="M{cx - 34 * s} {base - 146 * s} Q{cx} {base - 182 * s} {cx + 34 * s} {base - 146 * s} Q{cx} {base - 156 * s} {cx - 34 * s} {base - 146 * s} Z" fill="#07040c"/>')
    else:
        out.append(f'<path d="M{cx - 18 * s} {base - 144 * s} L{cx - 10 * s} {base - 176 * s} L{cx - 2 * s} {base - 150 * s} L{cx + 8 * s} {base - 180 * s} L{cx + 12 * s} {base - 150 * s} L{cx + 22 * s} {base - 168 * s} L{cx + 18 * s} {base - 140 * s} Z" fill="#07040c"/>')
    if tail:
        out.append(f'<path d="M{cx + 10 * s} {base - 130 * s} C{cx + 30 * s} {base - 120 * s} {cx + 32 * s} {base - 96 * s} {cx + 24 * s} {base - 80 * s} L{cx + 18 * s} {base - 82 * s} C{cx + 24 * s} {base - 100 * s} {cx + 20 * s} {base - 116 * s} {cx + 6 * s} {base - 124 * s} Z" fill="#07040c"/>')
    return ''.join(out)

def reapers():
    W, H = 640, 880
    PW, PH = 560, 800                          # the poster, on the shop's wall
    cx, cy = PW / 2, 300
    defs = '\n'.join([
        lin('wall', [(0, '#2a1838'), (0.5, '#2a1838'), (0.5, '#321e42'), (1, '#321e42')],
            extra='gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="16" y2="0" spreadMethod="repeat"'),
        lin('paper', [(0, '#1a0a26'), (0.55, '#2a0a2a'), (1, '#0a0410')]),
        rad('burst', [(0, '#ffd860', 0.9), (0.25, '#ff7a2a', 0.55), (0.6, '#c0185a', 0.25), (1, '#c0185a', 0)],
            extra=f'gradientUnits="userSpaceOnUse" cx="{cx}" cy="{cy}" r="420"'),
        lin('ray', [(0, '#ffe08a', 0.55), (1, '#ffe08a', 0)], 0, 0, 1, 0),
        rad('gold', [(0, '#fff6c8'), (0.25, '#ffd65a'), (0.55, '#c8901a'), (0.8, '#ffe28a'), (1, '#8a5a10')], 0.5, 0.5, 0.5, 0.38, 0.32),
        rad('label', [(0, '#ff5a6a'), (1, '#8a0a20')], 0.5, 0.5, 0.5, 0.4, 0.35),
        lin('shine', [(0, '#ffffff', 0.8), (1, '#ffffff', 0)], 0, 0, 1, 0),
        lin('blade', [(0, '#ffffff'), (0.4, '#b8c4d4'), (1, '#4a5260')], 0, 0, 0, 1),
        lin('pole', [(0, '#6a4022'), (1, '#2a160a')], 0, 0, 1, 0),
        lin('title', [(0, '#fff6c8'), (0.5, '#ffc83a'), (1, '#c8701a')], extra='gradientUnits="userSpaceOnUse" y1="562" y2="646"'),
        lin('reapers_title', [(0, '#ff8aa0'), (0.5, '#ff2a4a'), (1, '#8a0a20')], extra='gradientUnits="userSpaceOnUse" y1="700" y2="770"'),
        rad('stage', [(0, '#ff3fa0', 0.6), (1, '#ff3fa0', 0)]),
        lin('tape', [(0, '#c4c4cc', 0.95), (1, '#8e8e98', 0.95)]),
    ])
    rays = ''.join(f'<path d="M{cx} {cy} L{cx + 900 * math.cos(math.radians(a - 4)):.0f} {cy + 900 * math.sin(math.radians(a - 4)):.0f} '
                   f'L{cx + 900 * math.cos(math.radians(a + 4)):.0f} {cy + 900 * math.sin(math.radians(a + 4)):.0f} Z" fill="url(#ray)" '
                   f'transform="rotate({a} {cx} {cy})" opacity="0.5"/>' for a in range(0, 360, 22))
    grooves = ''.join(f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="none" stroke="#6a4208" stroke-width="1.5" opacity="0.35"/>'
                      for r in range(70, 186, 7))
    record = (f'<circle cx="{cx + 8}" cy="{cy + 12}" r="190" fill="#000000" opacity="0.5"/>'
              f'<circle cx="{cx}" cy="{cy}" r="190" fill="url(#gold)" stroke="#5a3a08" stroke-width="4"/>'
              f'{grooves}'
              f'<path d="M{cx} {cy} L{cx - 56} {cy - 181} A190 190 0 0 1 {cx + 10} {cy - 190} Z" fill="url(#shine)" opacity="0.45"/>'
              f'<path d="M{cx} {cy} L{cx + 66} {cy + 177} A190 190 0 0 1 {cx + 10} {cy + 190} Z" fill="url(#shine)" opacity="0.3"/>'
              f'<circle cx="{cx}" cy="{cy}" r="62" fill="url(#label)" stroke="#3a0008" stroke-width="3"/>'
              f'<path d="{letters("MR", cx, cy - 30, 4, None, 0.5, True)}" fill="#ffe08a"/>'
              f'<path d="{letters("33 1/3", cx, cy + 14, 2.5, None, 0.4, True)}" fill="#ffe08a"/>'
              f'<circle cx="{cx}" cy="{cy}" r="7" fill="#0a0410"/>')
    scythe = (f'<g transform="rotate(-38 {cx} {cy})">'
              f'<rect x="{cx - 8}" y="{cy - 280}" width="16" height="560" rx="6" fill="url(#pole)" stroke="#120804" stroke-width="3"/>'
              f'<path d="M{cx} {cy - 270} C{cx + 90} {cy - 300} {cx + 200} {cy - 250} {cx + 250} {cy - 150} '
              f'C{cx + 190} {cy - 210} {cx + 100} {cy - 236} {cx} {cy - 230} Z" fill="url(#blade)" stroke="#20242c" stroke-width="3"/>'
              f'<path d="M{cx + 20} {cy - 262} C{cx + 110} {cy - 280} {cx + 190} {cy - 230} {cx + 236} {cy - 160}" stroke="#ffffff" stroke-width="3" fill="none" opacity="0.8"/>'
              f'</g>')
    stage = 528                                # the band, in front of the record
    band = (f'<ellipse cx="{cx}" cy="{stage - 10}" rx="290" ry="60" fill="url(#stage)"/>' +
            silhouette(cx - 172, stage, 0.62) + silhouette(cx + 172, stage, 0.62) +
            silhouette(cx - 90, stage + 4, 0.7) + silhouette(cx + 90, stage + 4, 0.7) +
            silhouette(cx, stage + 8, 0.8, hat=True, tail=True) +
            f'<rect x="0" y="{stage}" width="{PW}" height="14" fill="#07040c"/>')
    title = (f'<path d="{letters("MADDOX", cx, 562, 12, None, 1, True)}" fill="#000000" transform="translate(6 6)"/>'
             f'<path d="{letters("MADDOX", cx, 562, 12, None, 1, True)}" fill="url(#title)"/>'
             f'<path d="{letters("AND THE", cx, 654, 5, None, 1, True)}" fill="#f4f0e6"/>'
             f'<path d="{letters("REAPERS", cx, 700, 10, None, 1, True)}" fill="#000000" transform="translate(5 5)"/>'
             f'<path d="{letters("REAPERS", cx, 700, 10, None, 1, True)}" fill="url(#reapers_title)"/>')
    # The poster's own outline, torn at the bottom right and nicked at the top left.
    edge = (f'M30 0 {jagged([(30, 0), (0, 34)], 3, 5)} L0 {PH} L{PW - 110} {PH} '
            f'{jagged([(PW - 110, PH), (PW - 40, PH - 46), (PW, PH - 80)], 7, 8)} L{PW} 0 Z')
    poster = (f'<clipPath id="torn"><path d="{edge}"/></clipPath>'
              f'<path d="{edge}" fill="#000000" opacity="0.5" transform="translate(10 12)"/>'
              f'<g clip-path="url(#torn)">'
              f'<rect width="{PW}" height="{PH}" fill="url(#paper)"/>'
              f'<rect width="{PW}" height="{PH}" fill="url(#burst)"/>'
              f'{rays}{scythe}{record}{band}{title}'
              f'<path d="{letters("1981", PW - 60, 30, 4, None, 1, True)}" fill="#ffd860"/>'
              f'<path d="M{PW * 0.62} 0 {jagged([(PW * 0.62, 0), (PW * 0.66, 120)], 11, 4)}" stroke="#d8d0c0" stroke-width="3" fill="none" opacity="0.8"/>'
              f'</g>'
              f'<path d="{edge}" fill="none" stroke="#e8e0d0" stroke-width="3" opacity="0.7"/>'
              f'<path d="M{PW - 110} {PH} {jagged([(PW - 110, PH), (PW - 40, PH - 46), (PW, PH - 80)], 7, 8)}" fill="none" stroke="#f4ecdc" stroke-width="5"/>')
    body = (f'<rect width="{W}" height="{H}" fill="url(#wall)"/>'
            f'<g transform="translate(40 36) rotate(-2 {PW / 2} {PH / 2})">{poster}'
            f'<rect x="{PW / 2 - 40}" y="-14" width="80" height="30" fill="url(#tape)" transform="rotate(4 {PW / 2} 0)"/>'
            f'<rect x="-20" y="{PH - 40}" width="70" height="28" fill="url(#tape)" transform="rotate(-30 0 {PH - 30})"/>'
            f'</g>')
    return svg(W, H, 'Maddox and the Reapers', defs, body)

# ---- The band posters on Maddox's wall ----

def gig_poster(px, py, angle, uid, face, art, top, top_fill, bottom, bottom_fill, venue, tear, seed):
    """One gig poster, 320 by 460: the band's picture, its name in our
    letters, a made-up date in Neon City, a torn corner (tear: which one,
    0 top left to 3 bottom left), a slit, and tape holding it up."""
    W, H, k = 320, 460, 44
    corners = [(0, 0), (W, 0), (W, H), (0, H)]
    pts = []
    for i, (x, y) in enumerate(corners):
        if i == tear:
            nx, ny = corners[(i + 1) % 4]
            lx, ly = corners[(i - 1) % 4]
            a = (x + (lx - x) * k / max(abs(lx - x), abs(ly - y)), y + (ly - y) * k / max(abs(lx - x), abs(ly - y)))
            b = (x + (nx - x) * k / max(abs(nx - x), abs(ny - y)), y + (ny - y) * k / max(abs(nx - x), abs(ny - y)))
            pts.append(('L', a))
            pts.append(('J', b))
        else:
            pts.append(('L', (x, y)))
    d, cur = '', None
    for kind, (x, y) in pts:
        if not d:
            d = f'M{x:.1f} {y:.1f}'
        elif kind == 'J':
            d += ' ' + jagged([cur, (x, y)], seed, 6)
        else:
            d += f' L{x:.1f} {y:.1f}'
        cur = (x, y)
    edge = d + ' Z'
    slit = f'M{W * 0.7:.0f} {H} {jagged([(W * 0.7, H), (W * 0.74, H - 70)], seed + 5, 4)}'
    return (f'<g transform="translate({px} {py}) rotate({angle} {W / 2} {H / 2})">'
            f'<clipPath id="gig{uid}"><path d="{edge}"/></clipPath>'
            f'<path d="{edge}" fill="#000000" opacity="0.5" transform="translate(9 11)"/>'
            f'<g clip-path="url(#gig{uid})">'
            f'<rect width="{W}" height="{H}" fill="{face}"/>'
            f'<rect width="{W}" height="{H}" fill="url(#gig_age)"/>'
            f'{art}'
            f'<path d="{letters(top[0], W / 2, 26, top[2], None, 1, True)}" fill="#000000" opacity="0.5" transform="translate(4 4)"/>'
            f'<path d="{letters(top[0], W / 2, 26, top[2], None, 1, True)}" fill="{top_fill}"/>'
            + (f'<path d="{letters(top[1], W / 2, 26 + top[2] * 8, top[2], None, 1, True)}" fill="#000000" opacity="0.5" transform="translate(4 4)"/>'
               f'<path d="{letters(top[1], W / 2, 26 + top[2] * 8, top[2], None, 1, True)}" fill="{top_fill}"/>' if top[1] else '') +
            f'<rect x="20" y="{H - 92}" width="{W - 40}" height="3" fill="{bottom_fill}" opacity="0.7"/>'
            f'<path d="{letters(bottom, W / 2, H - 78, 3.4, None, 0.6, True)}" fill="{bottom_fill}"/>'
            f'<path d="{letters(venue, W / 2, H - 44, 2.6, None, 0.5, True)}" fill="{bottom_fill}" opacity="0.85"/>'
            f'<path d="{slit}" stroke="#e8e0d0" stroke-width="3" fill="none" opacity="0.75"/>'
            f'</g>'
            f'<path d="{edge}" fill="none" stroke="#f0e8d8" stroke-width="3" opacity="0.55"/>'
            f'<rect x="{W / 2 - 36}" y="-12" width="72" height="26" fill="url(#tape)" transform="rotate({5 - angle} {W / 2} 0)"/>'
            f'</g>')

def bands():
    """The four band posters, side by side on the shop's wall (the shop's
    wall shows through round them): the same pictures as the stickers."""
    W, H = 1520, 760
    defs = '\n'.join([
        rad('petal', [(0, '#ff5a6a'), (0.6, '#d0182c'), (1, '#6a0014')], 0.5, 0.7, 0.7),
        rad('heart', [(0, '#ff4a5a'), (0.7, '#a00c20'), (1, '#5a0010')], 0.45, 0.4, 0.6),
        lin('stem', [(0, '#3ca040'), (1, '#1a5a1e')], 0, 0, 1, 0),
        lin('leaf', [(0, '#7ad070'), (1, '#1e6a24')], 0, 0, 1, 1),
        rad('dm_face', [(0, '#3a3440'), (1, '#0a080c')], 0.5, 0.45, 0.8),
        lin('psb_face', [(0, '#ffc04a'), (1, '#ff6a10')], 0, 0, 1, 1),
        lin('dark_lens', [(0, '#3a3a48'), (1, '#0a0a10')]),
        lin('no_face', [(0, '#ff8ac4'), (1, '#b01e6a')], 0, 0, 1, 1),
        lin('sleeve', [(0, '#3a3848'), (1, '#121018')], 0, 0, 1, 1),
        lin('label', [(0, '#ffffff'), (1, '#d8d4e4')]),
        rad('disk', [(0, '#6a5a48'), (1, '#2a2018')]),
        lin('clash_face', [(0, '#9aaa52'), (1, '#3e4a1c')], 0, 0, 1, 1),
        lin('gbody', [(0, '#fff6dc'), (0.5, '#f0d8a0'), (1, '#b08a50')], 0, 0, 1, 1),
        lin('neck', [(0, '#d09050'), (1, '#7a4a1a')]),
        lin('tape', [(0, '#d4d4dc', 0.9), (1, '#9e9ea8', 0.9)]),
        rad('gig_age', [(0, '#ffffff', 0.06), (0.7, '#000000', 0), (1, '#000000', 0.35)], 0.45, 0.4, 0.75),
        rad('spot', [(0, '#ffffff', 0.25), (1, '#ffffff', 0)]),
    ])
    dm_art = (f'<ellipse cx="160" cy="236" rx="120" ry="110" fill="url(#spot)"/>' + rose(160, 214, 0.95))
    psb_art = (f'<g transform="rotate(-8 160 236)">' +
               ''.join(f'<rect x="-40" y="{150 + i * 34}" width="400" height="14" fill="#ffffff" opacity="0.18"/>' for i in range(6)) +
               '</g>' + glasses(160, 240, 1.0))
    no_art = (''.join(f'<circle cx="160" cy="246" r="{r}" fill="none" stroke="#ffffff" stroke-width="2" opacity="0.2"/>'
                      for r in range(60, 160, 18)) + floppy(160, 240, 1.4))
    clash_art = ('<path d="M0 330 L320 150 L320 200 L0 380 Z" fill="#141410" opacity="0.25"/>' +
                 guitar(40, 300, -36, 0.86))
    body = (gig_poster(30, 150, -3, 1, 'url(#dm_face)', dm_art, ('DEPECHE', 'MODE', 6.2), '#f0f0f6',
                       'LIVE TONIGHT', '#e0283c', 'NEON CITY ARENA', 0, 11) +
            gig_poster(410, 120, 2.5, 2, 'url(#psb_face)', psb_art, ('PET SHOP', 'BOYS', 6.2), '#1a1020',
                       'ONE NIGHT ONLY', '#1a1020', 'THE CHROME ROOMS', 1, 23) +
            gig_poster(790, 160, -1.5, 3, 'url(#no_face)', no_art, ('NEW', 'ORDER', 7), '#ffffff',
                       'ALL NIGHT LONG', '#ffffff', 'WAREHOUSE 9, NEON CITY', 2, 37) +
            gig_poster(1170, 130, 3.5, 4, 'url(#clash_face)', clash_art, ('THE', 'CLASH', 7), '#f4ecd0',
                       'LIVE AND LOUD', '#141410', 'DOCKSIDE, NEON CITY', 3, 51))
    return svg(W, H, 'Band posters', defs, body)

PICTURES = {'rex': rex, 'shrapnel': shrapnel, 'maddox': maddox, 'stickers': stickers, 'reapers': reapers, 'bands': bands, 'cast': cast}

if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for name, make in PICTURES.items():
        open(os.path.join(out, name + '.svg'), 'w').write(make())
        print(name)
