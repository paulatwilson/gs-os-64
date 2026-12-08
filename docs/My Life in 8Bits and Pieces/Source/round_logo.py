"""The round logo: the whole lockup in a disc with a rainbow ring, for
profile pictures, stickers and anywhere a circle suits."""
import asyncio
from logo import *


def logo_round(size=2000):
    k = size / 2000
    c = 1000 * k
    parts = [f'<circle cx="{c}" cy="{c}" r="{990*k}" fill="#181822"/>']
    sw = 15 * k
    for i, col in enumerate(RAINBOW):
        r = 990 * k - 18 * k - i * sw - sw / 2
        parts.append(f'<circle cx="{c}" cy="{c}" r="{r:.1f}" fill="none" stroke="{col}" stroke-width="{sw+0.6:.1f}"/>')
    # faint dot grid inside, like the intro's backdrop
    inner = 990 * k - 18 * k - 6 * sw
    parts.append(f'<clipPath id="disc"><circle cx="{c}" cy="{c}" r="{inner - 4*k:.1f}"/></clipPath>')
    dots = []
    step = 64 * k
    n = int(size / step) + 1
    for i in range(n):
        for j in range(n):
            dots.append(f'<circle cx="{i*step + step/2:.1f}" cy="{j*step + step/2:.1f}" r="{5*k:.1f}"/>')
    parts.append(f'<g clip-path="url(#disc)" fill="#26263c">{"".join(dots)}</g>')
    chip_svg = chip('R', w=760 * k, h=270 * k)
    parts.append(f'<g transform="translate({1000*k},{640*k}) rotate(-21)">{chip_svg}</g>')
    wm, hgt = wordmark("R", 1000 * k, 970 * k, 1120 * k)
    parts.append(wm)
    return svg(size, size, ''.join(parts), bg=None, title='My Life in 8-Bits and Pieces')


if __name__ == '__main__':
    p = write('logo-round.svg', logo_round(2000))
    asyncio.run(render([(p, os.path.join(OUT, 'logo-round.png'), 2000, 2000, True)]))
    print(p)
