#!/usr/bin/env python3
"""Pack the pictures svgcheck draws inside GS/OS into a C header.

    tools/themespeed/make_checks.py HEADER.h

Run from the top of the source tree. Each picture: a name, its SVG, and
for a stretched one its edges (ink_draw_picture_stretched)."""
import sys

CHECKS = [   # name, file, stretched size in points and edges (or None)
    ('text', 'tools/themespeed/checks/text.svg', None),
    ('blur', 'tools/themespeed/checks/blur.svg', None),
    ('evenodd', 'tools/themespeed/checks/evenodd.svg', None),
    ('dashes', 'tools/themespeed/checks/dashes.svg', None),
    ('stretched', 'tools/themespeed/checks/bar.svg', (300, 28, 8, 0, 8, 0)),
    ('window', 'docs/designs/03-window.svg', None),
    ('scout', 'docs/My Life in 8Bits and Pieces/Episode 01 Artwork/scout-shrug.svg', None),
    ('eightbitguy', 'docs/My Life in 8Bits and Pieces/Episode 01 Artwork/the-8-bit-guy.svg', None),
]

out = ['/* Made by tools/themespeed/make_checks.py. */']
for i, (name, path, st) in enumerate(CHECKS):
    data = open(path, 'rb').read()
    rows = [', '.join('0x%02x' % b for b in data[k:k + 16]) for k in range(0, len(data), 16)]
    out.append(f'static const unsigned char check{i}[] = {{\n    ' + ',\n    '.join(rows) + '\n};')
out.append('static const struct { const char *name; const unsigned char *svg; unsigned length; '
           'float w, h, edge[4]; } checks[] = {')
for i, (name, path, st) in enumerate(CHECKS):
    w, h, l, t, r, b = st if st else (0, 0, 0, 0, 0, 0)
    out.append(f'    {{ "{name}", check{i}, sizeof(check{i}), {w}, {h}, {{ {l}, {t}, {r}, {b} }} }},')
out.append('};')
open(sys.argv[1], 'w').write('\n'.join(out) + '\n')
print(len(CHECKS), 'pictures')
