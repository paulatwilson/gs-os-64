"""The show's two characters, as plain SVG.

Nibble: the host. Bald, round glasses, a teal Apple ][ FOREVER shirt.
Scout: GS/OS 64's file manager, the smiling system badge, now with arms,
gloved hands, legs and trainers.
"""
OUT = '#29283b'          # outline
SKIN, SKIN_SH, SKIN_HI = '#f2c39a', '#e2a57e', '#ffe2bd'
SHIRT, SHIRT_SH, SHIRT_DK = '#5fbfa8', '#4ca38f', '#397e72'
RAINBOW = ['#61BB46', '#FDB827', '#F5821F', '#E03A3E', '#963D97', '#009DDC']


# ------------------------------------------------------------------ Nibble

def nibble(pose='think', look='up', uid='n'):
    """A head-and-shoulders Nibble in a 360 by 345 box, centred on x 205.
    pose: 'think' (hand to chin), 'wave' (hand up), or 'none'.
    look: 'up' (thinking, to the upper left) or 'you'.
    The classes thinking-hand and thinking-eyes match the slides' animations."""
    o = f'stroke="{OUT}" stroke-width="3.5" stroke-linejoin="round" stroke-linecap="round"'
    p = []
    # shirt: rounded shoulders, cut off by the bottom of the box
    p.append(f'<path {o} fill="{SHIRT}" d="M116 352 Q112 262 150 238 Q172 226 186 222 L226 222 Q240 226 262 238 Q300 262 296 352 Z"/>')
    # shade the right side of the shirt
    p.append(f'<clipPath id="sh{uid}"><path d="M116 352 Q112 262 150 238 Q172 226 186 222 L226 222 Q240 226 262 238 Q300 262 296 352 Z"/></clipPath>')
    p.append(f'<g clip-path="url(#sh{uid})"><path fill="{SHIRT_SH}" d="M262 230 Q300 262 300 352 L268 352 Q272 290 252 240 Z"/></g>')
    # neck and collar
    p.append(f'<path {o} fill="{SKIN_SH}" d="M186 196 L186 226 Q206 240 226 226 L226 196 Z"/>')
    p.append(f'<path fill="none" stroke="{SHIRT_DK}" stroke-width="5" stroke-linecap="round" d="M182 224 Q206 246 230 224"/>')
    tx = 236 if pose == 'think' else 206
    # shirt print: the words, with a little six-stripe rainbow under them
    p.append(f'<g font-family="\'Ada.64 Mono\',ui-monospace,monospace" font-weight="bold" text-anchor="middle" fill="#173b36">'
             f'<text x="{tx}" y="288" font-size="25">Apple ][</text>'
             f'<text x="{tx}" y="310" font-size="17" letter-spacing="3">FOREVER</text></g>')
    for i, c in enumerate(RAINBOW):
        p.append(f'<rect x="{tx - 30}" y="{318 + i * 3}" width="60" height="3.2" fill="{c}"/>')
    # ears
    p.append(f'<g {o} fill="{SKIN}"><ellipse cx="142" cy="158" rx="11" ry="15"/><ellipse cx="270" cy="158" rx="11" ry="15"/></g>')
    p.append(f'<path d="M140 152 q-5 6 1 12 M272 152 q5 6 -1 12" fill="none" stroke="{SKIN_SH}" stroke-width="3" stroke-linecap="round"/>')
    # head: a broad dome, a softer jaw
    head = 'M206 76 C247 76 270 104 270 146 L270 160 C270 200 244 226 206 226 C168 226 142 200 142 160 L142 146 C142 104 165 76 206 76 Z'
    p.append(f'<path {o} fill="{SKIN}" d="{head}"/>')
    p.append(f'<clipPath id="hd{uid}"><path d="{head}"/></clipPath>')
    p.append(f'<g clip-path="url(#hd{uid})"><path fill="{SKIN_SH}" opacity="0.7" d="M246 82 C286 120 284 214 206 232 L280 232 L280 80 Z"/></g>')
    # the shine on top
    p.append(f'<path d="M166 106 Q176 88 198 84" fill="none" stroke="{SKIN_HI}" stroke-width="7" stroke-linecap="round"/>')
    p.append(f'<circle cx="160" cy="118" r="4" fill="{SKIN_HI}"/>')
    # eyebrows, raised a touch when thinking
    if look == 'up':
        p.append(f'<path d="M162 124 q11 -9 24 -5 M226 119 q13 -4 24 5" fill="none" stroke="{OUT}" stroke-width="4.5" stroke-linecap="round"/>')
    else:
        p.append(f'<path d="M162 128 q11 -6 24 -3 M226 125 q13 -3 24 3" fill="none" stroke="{OUT}" stroke-width="4.5" stroke-linecap="round"/>')
    # cheeks
    p.append('<g fill="#ef8f86" opacity="0.35"><ellipse cx="164" cy="184" rx="13" ry="8"/><ellipse cx="250" cy="184" rx="13" ry="8"/></g>')
    # glasses: two round rims, a bridge, arms to the ears, a glint each
    p.append(f'<g stroke="{OUT}" stroke-width="4" stroke-linecap="round"><circle cx="180" cy="154" r="22" fill="#fbe7cf" fill-opacity="0.55"/>'
             f'<circle cx="232" cy="154" r="22" fill="#fbe7cf" fill-opacity="0.55"/>'
             f'<path d="M202 152 q4 -5 8 0 M158 150 l-14 -4 M254 150 l14 -4" fill="none"/></g>')
    p.append('<path d="M168 144 l8 -6 M220 144 l8 -6" stroke="#fff" stroke-width="3.5" stroke-linecap="round" opacity="0.8"/>')
    # eyes
    if look == 'up':
        p.append(f'<g class="thinking-eyes" fill="{OUT}"><circle cx="173" cy="148" r="5"/><circle cx="225" cy="148" r="5"/></g>')
    else:
        p.append(f'<g fill="{OUT}"><circle cx="180" cy="156" r="5.5"/><circle cx="232" cy="156" r="5.5"/>'
                 f'<circle cx="182" cy="154" r="1.6" fill="#fff"/><circle cx="234" cy="154" r="1.6" fill="#fff"/></g>')
    # nose and mouth
    p.append(f'<path d="M206 166 q-8 12 2 14" fill="none" stroke="{OUT}" stroke-width="3.5" stroke-linecap="round"/>')
    if look == 'up':
        p.append(f'<path d="M196 196 q12 6 22 -2" fill="none" stroke="{OUT}" stroke-width="4" stroke-linecap="round"/>')
    else:
        p.append(f'<path stroke="{OUT}" stroke-width="3" stroke-linejoin="round" fill="#7a2f33" d="M190 192 q16 18 34 0 q-17 5 -34 0 Z"/>')
        p.append('<path d="M194 194 q13 4 26 0 l-1 3 q-12 3 -24 0 Z" fill="#fff"/>')
    # arms
    if pose == 'think':
        # forearm up from the bottom left, a loose fist at the jaw, one finger up the cheek
        p.append('<g class="thinking-hand">')
        p.append(f'<path {o} fill="{SKIN}" d="M118 312 L150 238 Q156 228 168 232 L180 240 Q186 250 180 258 L152 318 Z"/>')
        p.append(f'<path {o} fill="{SHIRT}" d="M100 352 L106 304 Q110 292 124 292 L150 298 Q160 302 156 316 L146 352 Z"/>')
        p.append(f'<path fill="none" stroke="{SHIRT_DK}" stroke-width="4" stroke-linecap="round" d="M112 302 Q132 300 152 310"/>')
        p.append(f'<path {o} fill="{SKIN}" d="M158 200 Q156 190 163 189 Q170 189 170 198 L171 224 L160 226 Z"/>')
        p.append(f'<path {o} fill="{SKIN}" d="M150 228 Q150 214 164 214 L182 216 Q194 218 192 230 Q190 246 176 248 L160 248 Q148 244 150 228 Z"/>')
        p.append(f'<path d="M168 224 q10 -2 18 2 M166 234 q10 -2 18 2" fill="none" stroke="{SKIN_SH}" stroke-width="3" stroke-linecap="round"/>')
        p.append('</g>')
    elif pose == 'wave':
        p.append(f'<path {o} fill="{SHIRT}" d="M266 236 Q300 240 306 270 L284 282 Q276 262 260 256 Z"/>')
        p.append(f'<path {o} fill="{SKIN}" d="M286 276 L304 268 L322 200 Q324 190 314 188 L304 190 Z"/>')
        # an open hand: palm and four fingers, thumb out
        p.append(f'<g {o} fill="{SKIN}"><ellipse cx="314" cy="178" rx="20" ry="22"/>'
                 f'<rect x="296" y="134" width="11" height="34" rx="5.5" transform="rotate(-14 301 151)"/>'
                 f'<rect x="308" y="128" width="11" height="38" rx="5.5" transform="rotate(-4 313 147)"/>'
                 f'<rect x="320" y="132" width="11" height="34" rx="5.5" transform="rotate(8 325 149)"/>'
                 f'<rect x="330" y="142" width="10" height="28" rx="5" transform="rotate(20 335 156)"/>'
                 f'<rect x="282" y="172" width="26" height="11" rx="5.5" transform="rotate(30 295 177)"/></g>')
        p.append(f'<ellipse cx="314" cy="182" rx="16" ry="16" fill="{SKIN}"/>')
    return ''.join(p)


def thought_bubble():
    """Paul's thought cloud with the Apple IIGS in it, kept as he drew it."""
    return '''<g fill="#fff1d6" stroke="#53495b" stroke-width="3">
    <circle class="thought-puff" cx="138" cy="100" r="5" style="--delay:500ms"/>
    <circle class="thought-puff" cx="124" cy="88" r="8" style="--delay:1500ms"/>
    <g class="thought-puff" style="--delay:2750ms">
      <path d="M42 83q-24-1-23-21 0-14 14-20-3-20 18-24 10-15 30-8 22-10 36 7 25-1 28 20 19 12 8 29-6 13-23 13-15 16-35 8-16 7-29-1-15 7-24-3z"/>
      <g stroke="#38364a" stroke-width="1.6" stroke-linejoin="round">
        <rect x="58" y="16" width="59" height="39" rx="3" fill="#d7d2c1"/>
        <rect x="63" y="20" width="49" height="30" rx="1.5" fill="#526795"/>
        <path d="M65 22h45v3H65z" fill="#f2ebd8" stroke="none"/>
        <rect x="68" y="28" width="29" height="18" fill="#e5dfca" stroke-width=".9"/>
        <path d="M69 32h27" stroke-width="1"/>
        <path d="M73 35h4l1 1h4v5h-9z" fill="#d4ad64" stroke-width=".8"/>
        <use href="#gs-desktop-pointer" x="84" y="34" width="6" height="9"/>
        <path d="M53 54h69l5 4v8H49v-8z" fill="#cec8b8"/>
        <path d="M50 58h76m-65 3h21m-21 2h21" fill="none" stroke="#928e83" stroke-width="1"/>
        <path d="M54 60h3v4h-3z" fill="#bc796f" stroke="none"/>
        <path d="M53 70h56l3 7H48z" fill="#e5dfcf"/>
        <path d="M57 72h44m-47 2h43" stroke="#888578" stroke-width="1"/>
        <path d="M124 66q8 2 3 6" fill="none" stroke-width="1"/>
        <rect x="122" y="71" width="9" height="7" rx="3" fill="#dfd9c9"/>
      </g>
    </g>
  </g>'''


# ------------------------------------------------------------------ Scout

DISK = 'M264,34 Q264,30 268,30 H310 A26,26 0 0 0 336,56 V106 Q336,110 332,110 H268 Q264,110 264,106 Z'


def glove(x, y, r=9, flip=False):
    s = -1 if flip else 1
    return (f'<g stroke="{OUT}" stroke-width="3" fill="#fbfaf4">'
            f'<circle cx="{x}" cy="{y}" r="{r}"/>'
            f'<ellipse cx="{x + s * r * 0.85}" cy="{y - r * 0.55}" rx="{r * 0.42}" ry="{r * 0.55}" transform="rotate({s * 30} {x + s * r * 0.85} {y - r * 0.55})"/>'
            f'<circle cx="{x}" cy="{y}" r="{r - 1.6}" stroke="none"/></g>'
            f'<path d="M{x - r * 0.4} {y + r * 0.3} h{r * 0.8}" stroke="#c9c6bb" stroke-width="2" stroke-linecap="round"/>')


def shoe(x, y, flip=False):
    """A chunky retro trainer, toe pointing out."""
    s = -1 if flip else 1
    return (f'<g transform="translate({x} {y}) scale({s} 1)">'
            f'<path d="M-6 -6 Q-8 -14 2 -14 L8 -14 Q22 -12 24 -2 L24 4 L-8 4 Z" fill="#E03A3E" stroke="{OUT}" stroke-width="3" stroke-linejoin="round"/>'
            f'<path d="M-9 2 H25 Q26 8 22 8 H-6 Q-10 8 -9 2 Z" fill="#f4f1e8" stroke="{OUT}" stroke-width="3" stroke-linejoin="round"/>'
            f'<path d="M4 -10 l6 0 M6 -6 l7 0" stroke="#fff" stroke-width="2" stroke-linecap="round"/></g>')


def scout(pose='wave', uid='s', face='happy', part='all'):
    """Scout in a 120 by 140 box. pose: 'wave', 'cheer' (both arms up), 'stand'.
    face: 'happy' or 'wow'."""
    p = []
    LIMB = '#c4c8d2'

    class _L(str):
        pass
    o = 'LIMB'
    # shadow
    p.append('<ellipse cx="58" cy="134" rx="36" ry="5" fill="#000" opacity="0.25"/>')
    # legs and trainers (behind the body)
    p.append(f'<path {o} d="M46 96 Q44 112 42 122 M70 96 Q72 112 74 122"/>')
    p.append(shoe(40, 126, flip=True) + shoe(76, 126))
    # arms, then gloves
    if pose == 'wave':
        # the waving arm can be drawn on its own (part='arm') or left off
        # (part='body'), so an animation can swing it from the shoulder
        arm = f'<path {o} d="M92 62 Q108 52 110 36"/>'
        if part == 'arm':
            import re
            a = re.sub(r'<path LIMB d="([^"]+)"/>', lambda m: (
                f'<path d="{m.group(1)}" fill="none" stroke="{OUT}" stroke-width="9" stroke-linecap="round"/>'
                f'<path d="{m.group(1)}" fill="none" stroke="#c4c8d2" stroke-width="4.5" stroke-linecap="round"/>'), arm)
            return a + glove(110, 30)
        p.append(f'<path {o} d="M24 66 Q12 74 10 86"/>' + ('' if part == 'body' else arm))
        hands = glove(10, 90, flip=True) + ('' if part == 'body' else glove(110, 30))
    elif pose == 'cheer':
        p.append(f'<path {o} d="M24 60 Q12 50 10 34"/><path {o} d="M96 60 Q108 50 110 34"/>')
        hands = glove(10, 28, flip=True) + glove(110, 28)
    else:
        p.append(f'<path {o} d="M24 66 Q14 76 14 90"/><path {o} d="M96 66 Q106 76 106 90"/>')
        hands = glove(14, 94, flip=True) + glove(106, 94)
    # the body: the system badge, a little lighter so it reads on the dark slides
    p.append(f'<clipPath id="sb{uid}"><path d="{DISK}"/></clipPath>')
    p.append('<g transform="translate(-240 -18)">')
    p.append(f'<g clip-path="url(#sb{uid})"><rect x="264" y="30" width="72" height="80" fill="#55586e"/>'
             f'<rect x="264" y="30" width="72" height="5" fill="#5d6076"/>'
             f'<rect x="282" y="30" width="36" height="20" fill="#b3b8c0"/><rect x="302" y="34" width="8" height="12" fill="#4d4f63"/></g>')
    p.append(f'<path d="{DISK}" fill="none" stroke="{OUT}" stroke-width="3.5" stroke-linejoin="round"/>')
    # label with the face, and the rainbow
    p.append('<rect x="270" y="57" width="60" height="35" rx="3.5" fill="#f3f2ec"/>')
    if face == 'wow':
        p.append(f'<g fill="{OUT}"><ellipse cx="290" cy="67" rx="3.5" ry="5"/><ellipse cx="310" cy="67" rx="3.5" ry="5"/></g>'
                 f'<ellipse cx="300" cy="81" rx="5" ry="6" fill="#7a2f33" stroke="{OUT}" stroke-width="2.5"/>')
    else:
        p.append(f'<rect x="287.5" y="61" width="5" height="8.5" rx="2.5" fill="{OUT}"/>'
                 f'<rect x="307.5" y="61" width="5" height="8.5" rx="2.5" fill="{OUT}"/>'
                 f'<circle cx="289.5" cy="63" r="1.2" fill="#fff"/><circle cx="309.5" cy="63" r="1.2" fill="#fff"/>'
                 f'<path d="M285,75 Q300,89 315,75" fill="none" stroke="{OUT}" stroke-width="4" stroke-linecap="round"/>')
    p.append('<g fill="#ef8f86" opacity="0.5"><ellipse cx="280" cy="76" rx="4" ry="2.6"/><ellipse cx="320" cy="76" rx="4" ry="2.6"/></g>')
    for i, c in enumerate(RAINBOW):
        p.append(f'<rect x="270" y="{92 + i * 2.33:.2f}" width="60" height="2.4" fill="{c}"/>')
    p.append('</g>')
    p.append(hands)
    out = ''.join(p)
    # each limb drawn twice: a dark edge, then the light grey
    import re
    def limb(m):
        d = m.group(1)
        return (f'<path d="{d}" fill="none" stroke="{OUT}" stroke-width="9" stroke-linecap="round"/>'
                f'<path d="{d}" fill="none" stroke="{LIMB}" stroke-width="4.5" stroke-linecap="round"/>')
    return re.sub(r'<path LIMB d="([^"]+)"/>', limb, out)


def svg(w, h, body, vb=None):
    vb = vb or f'0 0 {w} {h}'
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="{vb}">{body}</svg>'


if __name__ == '__main__':
    import os
    d = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out', 'characters')
    os.makedirs(d, exist_ok=True)
    files = {
        'nibble-think.svg': svg(360, 345, nibble('think', 'up') + thought_bubble()),
        'nibble-wave.svg': svg(360, 345, nibble('wave', 'you', 'w')),
        'nibble.svg': svg(360, 345, nibble('none', 'you', 'p')),
        'scout-wave.svg': svg(120, 140, scout('wave')),
        'scout-cheer.svg': svg(120, 140, scout('cheer', 'c')),
        'scout-stand.svg': svg(120, 140, scout('stand', 't')),
    }
    for k, v in files.items():
        open(os.path.join(d, k), 'w').write(v)
    print('ok')
