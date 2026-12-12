"""install.py: put Little Foxcroft's new art into the game.

    python3 tools/foxcroft/install.py [OUT_FOLDER]

Writes into disk/foxcroft/pictures (or OUT_FOLDER):
  - the six rooms and their pieces (rooms2.py)
  - the carp's twelve frames (fish.py)
  - Evelyn standing and walking, eight views (cast/frames.py's names)
  - the Fog-Hound loping to the right
  - the people in rooms (PEOPLE): standing, idling and talking, eight views
and writes each room file's piece lines (disk/foxcroft/rooms/N.txt):
  front = [FLAG] NAME X Y W H BASE      door = NAME X Y W H
Plain Python: nothing to install. Only what the game uses is written:
not Evelyn's idle, talk and take, nor anyone not yet in a room.
"""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(HERE, 'cast')]
import rooms2, fish
from figure import VIEWS
from cast import CAST
from ghosts import GHOSTS

MARK = '# pieces (written by tools/foxcroft/install.py)\n'
OLD_MARK = '# fronts (written by tools/foxcroft/rooms.py)\n'
WHEN = {'doorlight': 'door', 'logs': 'laid',       # a piece shown only once that flag is set,
        'briars': '!toll', 'parted': 'toll', 'logpile': '!logs'}   # or (!) until it is
SHEETS_ONLY = {'hands'}                  # the game draws the clock's hands itself
# A small figure's frames, cut down to (width, height) cm round it, feet still
# 12 cm up from the bottom and in the middle (the game reads the size): the
# Hob is knee-high, and a whole person-sized frame is mostly air on the GPU.
CROP = {'hob': (72, 112)}
PEOPLE = {'pettigrew': ('idle', 'talk'),           # who stands in a room (its person = line), and doing what
          'hob': ('walk', 'idle', 'talk')}


def room_lines(R, out):
    R.s.save(f'{out}/room{R.number}.svg')
    lines, door = [], False
    for name, ps, x, y, w, h, base in R.pieces:
        if name in SHEETS_ONLY:
            continue
        ps.save(f'{out}/room{R.number}-{name}.svg')
        if name.startswith('door-'):
            if not door:
                lines.append(f'door = room{R.number}-door {x} {y} {w} {h}')
            door = True
        else:
            flag = WHEN[name] + ' ' if name in WHEN else ''
            lines.append(f'front = {flag}room{R.number}-{name} {x} {y} {w} {h} {base}')
    return lines


def write_lines(number, lines):
    path = os.path.join(TOP, 'disk', 'foxcroft', 'rooms', f'{number}.txt')
    if not os.path.exists(path):
        print('  no room file yet:', path)
        return
    t = open(path).read().replace(OLD_MARK, MARK)
    t = re.sub(r'^(front|door) = .*\n', '', t, flags=re.M)
    assert MARK in t, path
    open(path, 'w').write(t.replace(MARK, MARK + ''.join(l + '\n' for l in lines)))


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(TOP, 'disk', 'foxcroft', 'pictures')
    os.makedirs(out, exist_ok=True)
    for fn in rooms2.ROOMS:
        R = fn()
        lines = room_lines(R, out)
        write_lines(R.number, lines)
        print('room', R.number, R.name, len(R.s.text()) // 1024, 'KB', lines)
    for i in range(fish.N):
        fish.frame(i).save(f'{out}/fish-{i}.svg')
    print('fish', fish.N, 'frames')
    by = {p.key: p for p in CAST + GHOSTS}
    for key, views in (('evelyn', [v for v, _ in VIEWS]), ('hound', ['right'])):
        p = by[key]
        for view, deg in VIEWS:
            if view in views:
                for i in range(p.frames + 1):
                    p.frame(deg, None if i == 0 else (i - 1) / p.frames).save(f'{out}/{key}-{view}-{i}.svg')
        print(key, len(views) * (p.frames + 1), 'frames')
    for key, acts in PEOPLE.items():
        p = by[key]
        def save(s, name):
            s.save(name)
            if key in CROP:
                w, h = CROP[key]
                t = open(name).read()
                head = t[:t.index('>') + 1]
                new = re.sub(r'width="[^"]*" height="[^"]*" viewBox="[^"]*"',
                             f'width="{w}" height="{h}" viewBox="{-w / 2:g} {-(h - 12):g} {w} {h}"', head, count=1)
                assert new != head, name
                open(name, 'w').write(new + t[len(head):])
        for view, deg in VIEWS:
            save(p.frame(deg, None), f'{out}/{key}-{view}-0.svg')
            for act in acts:
                for i in range(8):
                    if act == 'walk':
                        save(p.frame(deg, i / 8), f'{out}/{key}-{view}-{i + 1}.svg')
                    else:
                        save(p.frame(deg, i / 8, act), f'{out}/{key}-{act}-{view}-{i + 1}.svg')
        print(key, len(VIEWS) * (1 + 8 * len(acts)), 'frames')
