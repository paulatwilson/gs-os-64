#!/usr/bin/env python3
"""Jetmobile's cast for the Tinker game: SVG pictures from the approved sheets.

Draws each pose with the sheets' own code (characters.py, dave.py,
hazards.py, vehicle.py), frames it, and writes them all as consts in
tinker/games/jetmobile/source/art/cast.tnkl, which the game turns into
pictures with Ink's pictureOf (docs/tinker-best-practice.md, "Pictures").
Run from the top of the tree, after changing a sheet:

    python3 tools/jetmobile/tinkerart.py

Each picture's frame is (x, y, width, height) in the sheet's units; the
ground under the figure is (0, 0) there, so the game stands it on its
feet. A name ending in Left is the same pose turned to face left.
"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import characters as colin, dave, hazards, vehicle

# name: (draw, frame). Frames measured with tools/svgpng.c, with a little room.
POSES = [
    ('colinWalk',  lambda: colin.pose_basket(0, 0),            (-90, -339, 159, 349)),
    ('colinFront', lambda: colin.figure(0, 0, 'front'),        (-82, -335, 164, 341)),
    ('colinShock', lambda: colin.figure(0, 0, 'three', 'shock'), (-74, -335, 158, 341)),
    ('colinShout', lambda: colin.figure(0, 0, 'three', 'shout'), (-74, -335, 158, 341)),
    ('daveOrders', lambda: dave.pose_orders(0, 0),             (-82, -335, 307, 341)),
    ('daveProud',  lambda: dave.pose_proud(0, 0),              (-111, -335, 206, 341)),
    ('jetSide',    lambda: vehicle.side(0, 0),                 (-269, -177, 429, 183)),
    ('jetBoost',   lambda: vehicle.side(0, 0, boost=True),     (-439, -177, 599, 183)),
    ('jetParked',  lambda: vehicle.side(0, 0, flame_len=0, driver=False), (-224, -177, 384, 183)),
    ('jetCrash',   lambda: vehicle.crash(0, 0),                (-255, -339, 435, 376)),
    ('dogAsleep',  lambda: hazards.dog_asleep(0, 0),           (-90, -111, 208, 119)),
    ('dogChase',   lambda: hazards.dog_chase(0, 0),            (-115, -146, 290, 159)),
    ('catSit',     lambda: hazards.cat_sit(0, 0),              (-48, -140, 116, 146)),
    ('catScratch', lambda: hazards.cat_scratch(0, 0),          (-89, -149, 294, 155)),
    ('gnomeFish',  lambda: hazards.gnome_fish(0, 0),           (-45, -177, 139, 183)),
    ('bottle',     lambda: vehicle.bottle(0, 0),               (-12, -43, 24, 48)),
    ('goldBottle', lambda: vehicle.bottle(0, 0, gold=True),    (-12, -43, 24, 48)),
    ('crate',      lambda: vehicle.crate(0, 0),                (-6, -61, 62, 67)),
]
# Poses also wanted facing the other way.
TURNED = ['colinWalk', 'dogChase']


def drawn(draw):
    del colin.out[:]
    draw()
    return ''.join(colin.out)


def picture(name, body, frame, turned=False):
    x, y, w, h = frame
    if turned:
        x = -(x + w)
        body = f'<g transform="scale(-1 1)">{body}</g>'
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{x} {y} {w} {h}">{body}</svg>'
    assert '`' not in svg and '${' not in svg
    return (f'export const {name}: CastPicture = {{ width: {float(w)}, height: {float(h)}, '
            f'footX: {float(-x)}, footY: {float(-y)},\n    svg: `{svg}` }};\n')


def main():
    out = ['// Jetmobile\'s cast, as SVG, from the approved character sheets\n'
           '// (docs/jetmobile-spec.md). Made by tools/jetmobile/tinkerart.py:\n'
           '// run it again rather than changing this file.\n\n'
           '// A picture, and where the ground under it is: footX across and\n'
           '// footY down from its top left, in its own units.\n'
           'export type CastPicture = {\n    width: float;\n    height: float;\n'
           '    footX: float;\n    footY: float;\n    svg: string;\n};\n\n']
    for name, draw, frame in POSES:
        body = drawn(draw)
        out.append(picture(name, body, frame))
        if name in TURNED:
            out.append(picture(name + 'Left', body, frame, turned=True))
    path = os.path.join(HERE, '..', '..', 'tinker', 'games', 'jetmobile', 'source', 'art', 'cast.tnkl')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, 'w').write('\n'.join(out))
    print(f'{os.path.relpath(path)}: {len(POSES) + len(TURNED)} pictures')


if __name__ == '__main__':
    main()
