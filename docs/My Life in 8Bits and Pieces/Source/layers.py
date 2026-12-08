"""Separate layers of the logo (same 2000 canvas) and the intro's icons."""
import os
from brand import *
from logo import wordmark, write, OUT

D = os.path.join(OUT, 'intro')
os.makedirs(D, exist_ok=True)


def layer(name, body, size=2000):
    open(os.path.join(D, name), 'w').write(svg(size, size, body, bg=None))


k = 1
chip_nc = chip('C', w=900, h=320, crumbs=False)
layer('chip.svg', f'<g transform="translate(960,500) rotate(-21)">{chip_nc}</g>')
full = chip('X', w=900, h=320, crumbs=True)
crumbs = full[len(chip_nc.replace('C', 'X')) - 0:] if False else None
# crumbs alone: draw the chip with crumbs and mask out the chip by drawing only rects after the chip group
import re
cr = full[full.rindex('</g>') + 4:]
layer('crumbs.svg', f'<g transform="translate(960,500) rotate(-21)">{cr}</g>')
wm, _ = wordmark('W', 1000, 960, 1380)
layer('wordmark.svg', wm)

# icons, 600 square
def icon(name, body):
    open(os.path.join(D, name), 'w').write(svg(600, 600, body, bg=None))

# GS/OS 64 badge (from docs/designs/01-badge.svg), scaled up
badge = ('<defs><clipPath id="disk"><path d="M264,34 Q264,30 268,30 H310 A26,26 0 0 0 336,56 V106 Q336,110 332,110 H268 Q264,110 264,106 Z"/></clipPath></defs>'
         '<g transform="translate(300,300) scale(5.2) translate(-300,-70)">'
         f'<g clip-path="url(#disk)"><rect x="264" y="30" width="72" height="80" fill="{BODY}"/>'
         f'<rect x="282" y="30" width="36" height="20" fill="{PIN}"/><rect x="302" y="34" width="8" height="12" fill="{BODY}"/></g>'
         + ''.join(f'<rect x="270" y="{62 + i * 7}" width="60" height="7.3" fill="{c}"/>' for i, c in enumerate(RAINBOW)) + '</g>')
icon('badge.svg', badge)

# vintage microphone
mic = (f'<rect x="285" y="380" width="30" height="120" fill="{PIN_DK}"/>'
       f'<rect x="180" y="490" width="240" height="40" rx="20" fill="{BODY}"/>'
       f'<path d="M170 250 Q170 400 300 400 Q430 400 430 250" fill="none" stroke="{PIN}" stroke-width="22" stroke-linecap="round"/>'
       f'<rect x="200" y="60" width="200" height="300" rx="100" fill="{PIN}"/>'
       + ''.join(f'<rect x="214" y="{110 + i * 28}" width="172" height="10" rx="5" fill="{BODY}"/>' for i in range(8))
       + ''.join(f'<rect x="200" y="{232 + i * 8}" width="200" height="8.4" fill="{c}"/>' for i, c in enumerate(RAINBOW)))
icon('mic.svg', mic)

# joystick
joy = (f'<rect x="110" y="360" width="380" height="170" rx="28" fill="{BODY}"/>'
       f'<rect x="110" y="360" width="380" height="18" rx="9" fill="{BODY_HI}"/>'
       + ''.join(f'<rect x="110" y="{430 + i * 11}" width="380" height="11.4" fill="{c}"/>' for i, c in enumerate(RAINBOW))
       + f'<ellipse cx="300" cy="372" rx="80" ry="24" fill="#2a2a34"/>'
       f'<path d="M286 372 L262 150 L298 146 L314 372 Z" fill="{PIN}"/>'
       f'<circle cx="270" cy="130" r="62" fill="{RED}"/><circle cx="250" cy="110" r="18" fill="#fff" opacity="0.35"/>'
       f'<ellipse cx="430" cy="352" rx="34" ry="14" fill="#8a1d20"/><rect x="396" y="330" width="68" height="22" fill="{RED}"/><ellipse cx="430" cy="330" rx="34" ry="14" fill="#ff5a5e"/>')
icon('joystick.svg', joy)
print('ok')
