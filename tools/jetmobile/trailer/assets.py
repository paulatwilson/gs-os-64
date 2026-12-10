#!/usr/bin/env python3
"""The trailer's own pictures: the PLEASE STAND BY card, Hyper Dairy, his float."""
import math, subprocess
import characters as colin
import hyper

W, H = 1600, 1000


def save(name, body, w=W, h=H):
    open(f'{name}.svg', 'w').write(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}">{body}</svg>')
    subprocess.run(['rsvg-convert', f'{name}.svg', '-o', f'L/{name}.png'], check=True)


# ---------------------------------------------------------------- test card
def card():
    s = []
    a = s.append
    a('<defs><radialGradient id="bg" cx="50%" cy="48%" r="70%"><stop offset="0" stop-color="#1f3a26"/><stop offset="1" stop-color="#06120a"/></radialGradient>'
      '<radialGradient id="glo" cx="50%" cy="50%" r="50%"><stop offset="0" stop-color="#9dffb4" stop-opacity=".35"/><stop offset="1" stop-color="#9dffb4" stop-opacity="0"/></radialGradient></defs>')
    a('<rect width="1600" height="1000" fill="url(#bg)"/>')
    G, D = '#8dffa6', '#3c8a50'
    # the test pattern: blocks round the edge, wedges, rings
    for i in range(16):
        a(f'<rect x="{i * 100}" y="0" width="100" height="70" fill="{G if i % 2 else D}" opacity="{.55 if i % 2 else .35}"/>')
        a(f'<rect x="{i * 100}" y="930" width="100" height="70" fill="{D if i % 2 else G}" opacity="{.35 if i % 2 else .55}"/>')
    for i in range(9):
        a(f'<rect x="0" y="{70 + i * 96}" width="70" height="96" fill="{G if i % 2 else D}" opacity="{.5 if i % 2 else .3}"/>')
        a(f'<rect x="1530" y="{70 + i * 96}" width="70" height="96" fill="{D if i % 2 else G}" opacity="{.3 if i % 2 else .5}"/>')
    cx, cy = 800, 500
    for k in range(24):
        ang = k * 15
        a(f'<path d="M{cx} {cy} L{cx + 900 * math.cos(math.radians(ang)):.1f} {cy + 900 * math.sin(math.radians(ang)):.1f} '
          f'L{cx + 900 * math.cos(math.radians(ang + 7.5)):.1f} {cy + 900 * math.sin(math.radians(ang + 7.5)):.1f} Z" fill="{G}" opacity="0.07"/>')
    a(f'<circle cx="{cx}" cy="{cy}" r="300" fill="#0b1f11" stroke="{G}" stroke-width="10"/>')
    a(f'<circle cx="{cx}" cy="{cy}" r="274" fill="none" stroke="{D}" stroke-width="3"/>')
    for r in (350, 372):
        a(f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="none" stroke="{G}" stroke-width="2" opacity=".5" stroke-dasharray="14 10"/>')
    a(f'<line x1="{cx - 460}" y1="{cy}" x2="{cx + 460}" y2="{cy}" stroke="{G}" stroke-width="2" opacity=".35"/>')
    a(f'<line x1="{cx}" y1="{cy - 460}" x2="{cx}" y2="{cy + 460}" stroke="{G}" stroke-width="2" opacity=".35"/>')
    a(f'<circle cx="{cx}" cy="{cy - 40}" r="230" fill="url(#glo)"/>')
    # the atom
    for ang in (0, 60, 120):
        a(f'<ellipse cx="{cx}" cy="{cy - 40}" rx="200" ry="70" fill="none" stroke="{G}" stroke-width="8" transform="rotate({ang} {cx} {cy - 40})"/>')
    for ang, t in ((0, .3), (60, 2.2), (120, 4.1)):
        ex, ey = 200 * math.cos(t), 70 * math.sin(t)
        r = math.radians(ang)
        a(f'<circle cx="{cx + ex * math.cos(r) - ey * math.sin(r):.1f}" cy="{cy - 40 + ex * math.sin(r) + ey * math.cos(r):.1f}" r="13" fill="#eaffef"/>')
    # the milk bottle at its heart
    bx, by = cx, cy - 40
    a(f'<g transform="translate({bx} {by})">'
      '<path d="M-38 92 L-38 -6 Q-38 -30 -22 -44 L-22 -78 L22 -78 L22 -44 Q38 -30 38 -6 L38 92 Q38 100 30 100 L-30 100 Q-38 100 -38 92 Z" fill="#eaffef" stroke="#06120a" stroke-width="7"/>'
      '<rect x="-26" y="-94" width="52" height="18" rx="4" fill="#8dffa6" stroke="#06120a" stroke-width="6"/>'
      '<rect x="-38" y="14" width="76" height="40" fill="#3c8a50"/>'
      '<text x="0" y="44" font-family="Archivo Black" font-size="26" fill="#eaffef" text-anchor="middle">MILK</text></g>')
    # the words
    a(f'<rect x="300" y="790" width="1000" height="120" fill="#06120a" stroke="{G}" stroke-width="6"/>')
    a(f'<text x="800" y="876" font-family="Archivo Black" font-size="74" letter-spacing="6" fill="#eaffef" text-anchor="middle">PLEASE STAND BY</text>')
    a(f'<text x="800" y="128" font-family="Archivo Black" font-size="34" letter-spacing="10" fill="{G}" text-anchor="middle">CASCADEVILLE DAIRY BOARD</text>')
    a(f'<text x="800" y="176" font-family="DejaVu Sans Mono" font-weight="bold" font-size="22" letter-spacing="6" fill="{D}" text-anchor="middle">CHANNEL 3  ·  WCDB  ·  BROADCASTING AT DAWN</text>')
    save('card', ''.join(s))


# ---------------------------------------------------------------- Hyper Dairy
def hyper_shot():
    colin.out.clear()
    hyper.pose_arms_crossed(0, 0, 1.0)
    body = ''.join(colin.out)
    # placed in a 700 by 900 box, feet at the bottom
    save('hyper', f'<g transform="translate(350 860) scale(1.9)">{body}</g>', 700, 900)


# ---------------------------------------------------------------- his float
def hyper_float():
    P, N, K = '#7134a8', '#a4ff6e', '#22202e'
    s = ['<defs><linearGradient id="pf" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#9b5ad0"/><stop offset="1" stop-color="#4f2178"/></linearGradient></defs>']
    a = s.append
    # body: a long low box van, cab on the left
    a(f'<path d="M60 120 Q60 60 120 50 L300 40 Q340 38 350 70 L370 140 L370 330 L40 330 L40 160 Z" fill="url(#pf)" stroke="{K}" stroke-width="10" stroke-linejoin="round"/>')
    a(f'<rect x="360" y="60" width="760" height="270" rx="16" fill="url(#pf)" stroke="{K}" stroke-width="10"/>')
    a(f'<path d="M90 80 L300 66 Q320 66 326 90 L340 150 L80 150 Z" fill="#1a1426" stroke="{K}" stroke-width="8"/>')
    a(f'<path d="M110 90 L180 86 L150 140 L96 140 Z" fill="#5a4a7a" opacity=".6"/>')
    a(f'<rect x="40" y="230" width="1080" height="16" fill="{N}"/>')
    a(f'<rect x="40" y="262" width="1080" height="6" fill="{N}" opacity=".7"/>')
    a(f'<text x="740" y="172" font-family="Archivo Black" font-size="84" fill="{N}" text-anchor="middle" transform="skewX(-10) translate(30 0)">HYPER DAIRY</text>')
    a(f'<text x="740" y="214" font-family="DejaVu Sans Mono" font-weight="bold" font-size="22" letter-spacing="8" fill="#e8d8ff" text-anchor="middle">MILK. BUT MORE.</text>')
    for x in (200, 880, 1020):
        a(f'<circle cx="{x}" cy="330" r="62" fill="{K}"/><circle cx="{x}" cy="330" r="30" fill="#b4bacb" stroke="{K}" stroke-width="6"/>'
          f'<circle cx="{x}" cy="330" r="40" fill="none" stroke="{N}" stroke-width="4"/>')
    a(f'<rect x="20" y="270" width="40" height="30" rx="6" fill="#fff6b0" stroke="{K}" stroke-width="6"/>')
    a(f'<rect x="1110" y="250" width="26" height="40" rx="4" fill="#ff3a6a" stroke="{K}" stroke-width="6"/>')
    save('float', ''.join(s), 1160, 400)


if __name__ == '__main__':
    card()
    hyper_shot()
    hyper_float()
