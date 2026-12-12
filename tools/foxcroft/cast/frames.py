"""frames.py: the cast's and the ghosts' game frames, as SVG that Ink reads.

    python3 frames.py OUT_FOLDER [name ...]
    names: evelyn pettigrew tredwell wisse hob hound ringer lady postman

Writes <name>-<view>-<n>.svg: n = 0 standing, 1 to 8 walking (for a ghost,
drifting), and for the cast <name>-<act>-<view>-<n>.svg, act = idle, talk
or take, n = 1 to 8. Views: front,
front-right, right, back-right, back, back-left, left, front-left.
Each frame is 128 by 192 cm (48 by 72 game units at 0.375), feet at
(64, 180): the same place in the frame as the old Evelyn's (24, 67.5 of 72).
The hound's frames are 192 by 192 (72 by 72 units), feet at (96, 180): side
on, it's longer than a person's frame is wide.
"""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from figure import VIEWS
from cast import CAST
from ghosts import GHOSTS

if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for p in CAST + GHOSTS:
        if sys.argv[2:] and p.key not in sys.argv[2:]:
            continue
        n = 0
        for view, deg in VIEWS:
            for i in range(p.frames + 1):
                p.frame(deg, None if i == 0 else (i - 1) / p.frames).save(f'{out}/{p.key}-{view}-{i}.svg')
                n += 1
            if p in CAST:
                for act in ('idle', 'talk', 'take'):
                    for i in range(8):
                        p.frame(deg, i / 8, act).save(f'{out}/{p.key}-{act}-{view}-{i + 1}.svg')
                        n += 1
        print(p.name, n, 'frames', flush=True)
