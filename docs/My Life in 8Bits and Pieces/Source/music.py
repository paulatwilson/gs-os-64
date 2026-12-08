"""My Life in 8-Bits & Pieces: the theme, beds and stingers.

    python3 music.py            # everything
    python3 music.py theme      # just one

Writes WAV and MIDI files into out/music/.
"""
import sys, os
import numpy as np
from synth import *

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out', 'music')
os.makedirs(OUT, exist_ok=True)

# ---------------------------------------------------------------- shared bits

MAIN = {'k': 'X.....x.x.......', 's': '....X.......X...', 'h': 'x.xxx.xxx.xxx.xx', 'o': '..............x.'}
DRIVE = {'k': 'X.....x.X.....x.', 's': '....X.......X...', 'h': 'xxxxxxxxxxxxxxxx', 'o': '..x.......x.....'}
HALF = {'k': 'X.......x.......', 's': '........X.......', 'h': 'x.x.x.x.x.x.x.x.'}
FILL = {'k': 'X.....x.........', 's': '....X...........', 'h': 'x.x.x.x.',
        't1': '........XX......', 't2': '..........XX....', 't3': '............XXXX'}
SNAREFILL = {'k': 'X.......X.......', 's': '....X...X.x.xxxx'}

CHORD_TONES = {}


def tones(name, octave=4):
    root, q = chord(name, octave)
    return [root + i for i in q[:3]]


def arp_bar(song, part, bar, names, shape=(0, 1, 2, 3, 2, 1, 2, 3), vel=0.75):
    """16ths through each chord's tones; names may be 'G/2 A/2'."""
    b = bar * song.beats
    for tok in names.split():
        nm, _, ln = tok.partition('/')
        ln = float(ln) if ln else song.beats
        t = tones(nm, 4)
        t = t + [t[0] + 12]
        steps = int(ln * 4)
        for i in range(steps):
            p = t[shape[i % len(shape)]]
            song.note(part, b + i * 0.25, 0.25, p, vel * (1.0 if i % 4 == 0 else 0.8))
        b += ln


def bass_bar(song, part, bar, names, vel=0.9, pattern='octave'):
    b = bar * song.beats
    for tok in names.split():
        nm, _, ln = tok.partition('/')
        ln = float(ln) if ln else song.beats
        root, _ = chord(nm, 2)
        if root < pitch('C#2'):
            root += 12
        steps = int(ln * 2)
        for i in range(steps):
            if pattern == 'octave':
                p = root + (12 if i % 2 else 0)
            elif pattern == 'root':
                p = root
            else:   # 'pulse': root with a fifth near the end
                p = root + (7 if i == steps - 2 else 0)
            song.note(part, b + i * 0.5, 0.5, p, vel * (1.0 if i % 2 == 0 else 0.85))
        b += ln


# The hook: eight bars over D Bm G A, D Bm G-A D
HOOK_A = ('F#5:0.5 A5:0.5 D6:1 C#6:0.5 A5:0.5 F#5:1 |'
          'r:0.5 B5:0.5 A5:0.5 F#5:0.5 D5:1 F#5:1 |'
          'G5:0.5 B5:0.5 D6:1 E6:0.5 D6:0.5 B5:1 |'
          'A5:1.5 C#6:0.5 E6:2 |'
          'F#5:0.5 A5:0.5 D6:1 C#6:0.5 A5:0.5 F#5:1 |'
          'r:0.5 B5:0.5 D6:0.5 F#6:0.5 E6:1 D6:1 |'
          'B5:1 D6:1 C#6:1 E6:1 |'
          'D6:3 r:1')
PROG_A = ['D', 'Bm', 'G', 'A', 'D', 'Bm', 'G/2 A/2', 'D']

HOOK_B = ('E5:0.75 G5:0.75 B5:0.5 A5:1 G5:1 |'
          'F#5:0.75 A5:0.75 C#6:0.5 B5:1 A5:1 |'
          'G5:0.75 B5:0.75 D6:0.5 E6:1 D6:1 |'
          'C#6:2 E6:1 C#6:1 |'
          'E5:0.75 G5:0.75 B5:0.5 A5:1 G5:1 |'
          'F#5:0.75 A5:0.75 C#6:0.5 D6:1 E6:1 |'
          'G6:1.5 F#6:0.5 E6:1 D6:1 |'
          'E6:2 A5:1 C#6:1')
PROG_B = ['Em', 'F#m', 'G', 'A', 'Em', 'F#m', 'G', 'Asus4/2 A/2']


def chip_parts(s, arp_gain=1.0, lead_gain=1.0):
    s.part('chiparp', chip_arpchord, gain=arp_gain * 1.8, send=0.12, dly=0.0, midi=(6, 80), group=True)
    s.part('chiplead', chip_pwm, gain=lead_gain * 3.0, send=0.15, dly=0.75, midi=(7, 80))
    s.mix.setdefault('chip', 1.0)


def chip_chords(s, bar, prog, vel=0.8, octave=4):
    """C64 arpeggio chords: prog is a list of bars, each like the theme's."""
    for i, c in enumerate(prog):
        s.chords('chiparp', bar + i, c, octave=octave, vel=vel, inv=False)


def theme_parts(s):
    s.part('pad', pad, gain=1.2, send=0.35, cho=0.5, midi=(0, 89))
    s.part('arp', arp, gain=2.0, send=0.2, dly=0.75, midi=(1, 81))
    s.part('bass', bass, gain=0.8, send=0.03, midi=(2, 38))
    s.part('lead', lead, gain=2.4, send=0.3, dly=0.75, cho=0.25, midi=(3, 80))
    s.part('brass', brass, gain=1.4, send=0.25, cho=0.3, midi=(4, 62))
    s.part('bell', bell, gain=1.0, send=0.45, dly=0.5, midi=(5, 14))
    s.mix['drums'] = 0.33
    chip_parts(s)


def section(s, bar, prog, hook=None, drums=MAIN, fill=True, lead_oct=0, brass_hits=False, bells=False):
    for i, c in enumerate(prog):
        s.chords('pad', bar + i, c, vel=0.7)
        arp_bar(s, 'arp', bar + i, c)
        bass_bar(s, 'bass', bar + i, c)
        last = i == len(prog) - 1
        if drums:
            s.drum(bar + i, FILL if (fill and last) else drums)
        if brass_hits:
            # stabs on the 'and' of 2 and on 4, the 80s way
            nm = c.split()[0].partition('/')[0]
            root, q = chord(nm, 4)
            for beat in (1.5, 3.0):
                for k in q[:3]:
                    p = root + k
                    p = p - 12 if p > pitch('A5') else p
                    s.note('brass', (bar + i) * 4 + beat, 0.4, p, 0.7)
    if hook:
        s.melody('lead', bar, hook, octave=lead_oct)
        if bells:
            s.melody('bell', bar, hook, octave=lead_oct + 1, vel=0.45)


def theme_full():
    """About a minute: for end credits, or to cut from."""
    s = Song('My Life in 8-Bits and Pieces (theme)', 124, 37)
    theme_parts(s)
    # intro: arp alone, then bass and kick, a riser into the hook
    # it starts 8-bit: two bars of chip alone, then the 80s synths come in
    chip_chords(s, 0, ['D', 'Bm', 'G', 'A'])
    for i in range(2):
        s.drum(i, {'b': 'x.......x.......', 'n': '....x.......x...', 'h': '..x...x...x...x.'}, vel=0.8)
    s.melody('chiplead', 0, 'A5:0.5 D6:0.5 F#6:0.5 A6:0.5 r:2 | B5:0.5 D6:0.5 F#6:0.5 B6:0.5 r:2', vel=0.7)
    s.fx.append((3 * 4 + 2, sfx_powerup(s.seconds(2))))
    for i, c in enumerate(['D', 'Bm', 'G', 'A']):
        if i >= 2:
            arp_bar(s, 'arp', i, c, vel=0.55 + 0.08 * i)
            s.chords('pad', i, c, vel=0.5)
            bass_bar(s, 'bass', i, c)
            s.drum(i, {'k': 'X...X...X...X...', 'h': 'x.x.x.x.x.x.x.x.'}, vel=0.8)
    s.drum(3, SNAREFILL, vel=0.9)
    s.fx.append((2 * 4, noise_riser(s.seconds(8))))
    s.drum(4, {'C': 'X'})
    section(s, 4, PROG_A, HOOK_A, brass_hits=False)
    for b in range(4, 12):
        s.drum(b, {'n': '....x.......x...'}, vel=0.7)
    s.melody('chiplead', 11, 'r:3 A6:0.25 F#6:0.25 D6:0.25 A5:0.25', vel=0.8)
    s.fx.append((12 * 4, sfx_coin()))
    s.drum(12, {'C': 'X'})
    section(s, 12, PROG_B, HOOK_B, drums=MAIN, brass_hits=True)
    chip_chords(s, 12, PROG_B, vel=0.6)
    s.fx.append((19 * 4 + 2, sfx_powerup(s.seconds(2), 'A4')))
    s.drum(20, {'C': 'X'})
    section(s, 20, PROG_A, HOOK_A, drums=DRIVE, brass_hits=True, bells=True)
    s.melody('chiplead', 20, HOOK_A, octave=1, vel=0.75)
    for b in range(20, 28):
        s.drum(b, {'n': '..x...x...x...x.'}, vel=0.55)
    # middle 8 breakdown: half time, bells only
    for i, c in enumerate(['G', 'A', 'F#m', 'Bm', 'G', 'A', 'Em', 'Asus4/2 A/2']):
        s.chords('pad', 28 + i, c, vel=0.6)
        bass_bar(s, 'bass', 28 + i, c, pattern='root', vel=0.7)
        if i >= 4:
            arp_bar(s, 'arp', 28 + i, c, vel=0.55)
        s.drum(28 + i, HALF if i < 7 else SNAREFILL, vel=0.8)
    s.melody('bell', 28, 'D6:2 E6:1 F#6:1 | E6:4 | C#6:2 D6:1 E6:1 | F#6:4 | '
             'B5:2 D6:1 G6:1 | E6:4 | G6:2 F#6:1 E6:1 | E6:2 C#6:2', vel=0.6)
    chip_chords(s, 28, ['G', 'A', 'F#m', 'Bm', 'G', 'A', 'Em', 'Asus4/2 A/2'], vel=0.75)
    s.fx.append((32 * 4, sfx_zap()))
    s.fx.append((35 * 4 + 2, sfx_powerup(s.seconds(2))))
    s.fx.append((34 * 4, noise_riser(s.seconds(8))))
    # button: the last hook bar's cadence and a held D
    s.drum(36, {'k': 'X', 'C': 'X'})
    s.chords('pad', 36, 'D', vel=0.8)
    s.chords('brass', 36, 'D', octave=4, vel=0.9, inv=False)
    s.note('bass', 36 * 4, 2, 'D2', 1.0)
    s.note('lead', 36 * 4, 3, 'D6', 0.9)
    s.note('bell', 36 * 4, 3, 'D7', 0.5)
    s.chords('chiparp', 36, 'D/3', octave=5, vel=0.7, inv=False)
    s.fx.append((36 * 4 + 1, sfx_coin()))
    s.tail = 3.0
    return s


def theme_intro():
    """The intro version for the title animation: about 16 seconds.
    One bar of build, the hook's first half, its cadence, and a button."""
    s = Song('My Life in 8-Bits and Pieces (intro)', 124, 8)
    theme_parts(s)
    # bar 0: arp and snare roll with a riser
    arp_bar(s, 'arp', 0, 'A', vel=0.7)
    s.chords('pad', 0, 'Asus4/2 A/2', vel=0.55)
    s.drum(0, {'k': 'X...X...X...X...', 's': '........X.x.xxxx', 'n': '........x.x.xxxx'}, vel=0.85)
    s.fx.append((0, noise_riser(s.seconds(4))))
    s.chords('chiparp', 0, 'Asus4/2 A/2', octave=4, vel=0.8, inv=False)
    s.fx.append((2, sfx_powerup(s.seconds(2), 'A4')))
    s.drum(1, {'C': 'X'})
    prog = ['D', 'Bm', 'G', 'A', 'G/2 A/2', 'D']
    hook = ('F#5:0.5 A5:0.5 D6:1 C#6:0.5 A5:0.5 F#5:1 |'
            'r:0.5 B5:0.5 A5:0.5 F#5:0.5 D5:1 F#5:1 |'
            'G5:0.5 B5:0.5 D6:1 E6:0.5 D6:0.5 B5:1 |'
            'A5:1.5 C#6:0.5 E6:2 |'
            'B5:1 D6:1 C#6:1 E6:1 |'
            'D6:3 r:1')
    section(s, 1, prog[:5], hook, brass_hits=True, bells=True)
    s.fx.append((4, sfx_coin()))
    for b in range(1, 5):
        s.drum(b, {'n': '....x.......x...'}, vel=0.7)
    # the chip lead doubles the hook an octave up from the third card on
    s.melody('chiplead', 1, hook, octave=1, vel=0.75)
    s.parts['chiplead']['notes'] = [n for n in s.parts['chiplead']['notes'] if 12 <= n[0] < 6 * 4]
    # the last bar of the hook is the button: one hit, held
    s.parts['lead']['notes'] = [n for n in s.parts['lead']['notes'] if n[0] < 6 * 4]
    s.parts['bell']['notes'] = [n for n in s.parts['bell']['notes'] if n[0] < 6 * 4]
    s.drum(5, FILL)
    s.drum(6, {'k': 'X', 'C': 'X', 's': 'X'})
    s.chords('pad', 6, 'D/8', vel=0.8)
    s.chords('brass', 6, 'D/1.5', octave=4, vel=0.95, inv=False)
    s.note('bass', 24, 1.5, 'D2', 1.0)
    s.note('lead', 24, 3, 'D6', 0.95)
    s.note('bell', 24, 3, 'D7', 0.55)
    s.note('bell', 24.5, 3, 'A6', 0.4)
    s.note('bell', 25, 3, 'F#6', 0.35)
    s.chords('chiparp', 6, 'D/2.5', octave=5, vel=0.7, inv=False)
    s.fx.append((25.5, sfx_coin(0.8)))
    s.bars = 7
    s.tail = 3.2
    return s

# ---------------------------------------------------------------- beds
# Loopable: rendered three times round, and the middle time kept, so the
# reverb and echoes carry over the join.


def loop_bed(make):
    s = make()
    bars = s.bars
    one = s.bars
    # build three copies of everything
    for pt in s.parts.values():
        pt['notes'] = [(b + k * one * s.beats, l, p, v) for k in range(3) for (b, l, p, v) in pt['notes']]
    s.drums = [(b + k * one * s.beats, n, v) for k in range(3) for (b, n, v) in s.drums]
    s.fx = [(b + k * one * s.beats, a) for k in range(3) for (b, a) in s.fx]
    s.bars = one * 3
    s.tail = 0.5
    x = s.render()
    a = int(s.seconds(one * s.beats) * SR)
    seg = x[a:2 * a]
    return s, seg, one


def bed_workbench():
    """For talking over slides: Dmaj9 colours, soft and steady, 100 BPM."""
    s = Song('Bed: Workbench', 100, 8)
    s.part('pad', pad, gain=1.0, send=0.45, cho=0.6, midi=(0, 89))
    s.part('ep', epiano, gain=0.9, send=0.35, cho=0.4, midi=(1, 4))
    s.part('arp', arp, gain=2.0, send=0.3, dly=0.75, midi=(2, 81))
    s.part('bass', soft_bass, gain=0.5, send=0.02, midi=(3, 38))
    s.mix['drums'] = 0.45
    chip_parts(s, arp_gain=0.9, lead_gain=1.6)
    prog = ['Dmaj9', 'Bm9', 'Gmaj9', 'A6', 'Dmaj9', 'F#m', 'Gmaj9', 'Asus4/2 A/2']
    pat = {'k': 'X.......X.x.....', 'r': '....x.......x...', 'h': '..x...x...x...x.'}
    for i, c in enumerate(prog):
        s.chords('pad', i, c, vel=0.5)
        # e-piano: a little rhythm, on 1 and the 'and' of 2
        nm = c.split()[0].partition('/')[0]
        root, q = chord(nm, 3)
        for beat, ln in ((0, 1.25), (1.5, 2.0)):
            for k in q[1:5]:
                p = root + k
                p = p - 12 if p > pitch('E5') else p
                s.note('ep', i * 4 + beat, ln, p, 0.55)
        arp_bar(s, 'arp', i, c.replace('maj9', 'maj7').replace('m9', 'm').replace('6', ''), shape=(0, 2, 3, 2, 1, 2, 3, 2), vel=0.45)
        bass_bar(s, 'bass', i, nm, pattern='pulse', vel=0.7)
        s.drum(i, pat, vel=0.7)
    # the second half gets a C64 shimmer, and a little four-note chip answer
    chip_chords(s, 4, [c.replace('maj9', 'maj7').replace('m9', 'm7').replace('A6', 'A') for c in prog[4:]], vel=0.6)
    s.melody('chiplead', 3, 'r:3 D6:0.25 F#6:0.25 A6:0.25 D7:0.25', vel=0.6)
    s.melody('chiplead', 7, 'r:3 E6:0.25 C#6:0.25 A5:0.25 E5:0.25', vel=0.6)
    return s


def bed_demo():
    """For screen demos: a light pulse with a bit of drive, 112 BPM, B minor."""
    s = Song('Bed: Demo Mode', 112, 8)
    s.part('pad', pad, gain=1.1, send=0.4, cho=0.6, midi=(0, 89))
    s.part('arp', arp, gain=2.6, send=0.25, dly=0.75, midi=(1, 81))
    s.part('bass', bass, gain=0.6, send=0.02, midi=(2, 38))
    s.part('bell', bell, gain=0.85, send=0.5, dly=1.5, midi=(3, 14))
    s.mix['drums'] = 0.43
    chip_parts(s, arp_gain=1.2, lead_gain=1.2)
    prog = ['Bm', 'G', 'D', 'A', 'Bm', 'G', 'Em', 'F#m']
    pat = {'k': 'X...X...X...X...', 'c': '....x.......x...', 'h': '..x...x...x...x.'}
    for i, c in enumerate(prog):
        s.chords('pad', i, c, vel=0.45)
        arp_bar(s, 'arp', i, c, shape=(0, 1, 2, 1, 3, 1, 2, 1), vel=0.6)
        bass_bar(s, 'bass', i, c, pattern='octave', vel=0.75)
        s.drum(i, pat, vel=0.65)
    s.melody('bell', 0, 'F#6:4 | r:4 | A6:4 | r:4 | F#6:4 | r:4 | B6:4 | r:2 C#7:2', vel=0.5)
    # a chip counter-tune in the bell's gaps, and chip noise ticking along
    s.melody('chiplead', 1, 'r:2 D6:0.5 C#6:0.5 B5:1 | r:4 | r:2 E6:0.5 D6:0.5 C#6:1 | r:4 | '
             'r:2 D6:0.5 E6:0.5 F#6:1 | r:4 | r:2 G6:0.5 F#6:0.5 E6:0.5 C#6:0.5', vel=0.65)
    for i in range(8):
        s.drum(i, {'n': '..x...x...x...x.'}, vel=0.45)
    chip_chords(s, 6, ['Em', 'F#m'], vel=0.5)
    return s


def bed_fireside():
    """For interviews: warm and sparse, no drums to fight the voices, 84 BPM."""
    s = Song('Bed: Fireside Chat', 84, 8)
    s.part('pad', strings, gain=0.9, send=0.55, cho=0.6, midi=(0, 49))
    s.part('ep', epiano, gain=1.4, send=0.5, cho=0.5, midi=(1, 4))
    s.part('bass', soft_bass, gain=0.48, send=0.05, midi=(2, 33))
    chip_parts(s, arp_gain=0.55, lead_gain=1.0)
    prog = ['Gmaj9', 'D', 'Em', 'Dmaj9', 'Gmaj9', 'Bm9', 'Em', 'Asus4/2 A/2']
    for i, c in enumerate(prog):
        s.chords('pad', i, c, vel=0.45)
        nm = c.split()[0].partition('/')[0]
        root, q = chord(nm, 3)
        ps = sorted((root + k) - (12 if root + k > pitch('E5') else 0) for k in q[1:5])
        for j, p in enumerate(ps):       # a slow broken chord
            s.note('ep', i * 4 + j * 0.75, 3.0 - j * 0.5, p, 0.5)
        s.note('bass', i * 4, 3.5, root - 12, 0.6)
    # a soft C64 glimmer on the last chords, and a slow chip sigh
    chip_chords(s, 5, ['Bm7', 'Em', 'Asus4/2 A/2'], vel=0.5)
    s.melody('chiplead', 3, 'r:2 F#6:1 E6:1', vel=0.45)
    return s


def bed_arcade():
    """For retro gaming bits: chip-style pulse and triangle, 140 BPM."""
    s = Song('Bed: Insert Coin', 140, 8)
    s.part('lead', chip_sq, gain=2.4, send=0.08, midi=(0, 80))
    s.part('harm', lambda p, d, v: chip_sq(p, d, v, 0.125), gain=2.2, send=0.08, midi=(1, 80))
    s.part('bass', chip_tri, gain=0.5, send=0.0, midi=(2, 38))
    chip_parts(s, arp_gain=0.8, lead_gain=0.0)
    prog = ['D', 'Bm', 'G', 'A', 'D', 'Bm', 'G/2 A/2', 'D']
    tune = ('D5:0.5 F#5:0.5 A5:0.5 D6:0.5 C#6:0.5 A5:0.5 F#5:1 |'
            'B4:0.5 D5:0.5 F#5:0.5 B5:0.5 A5:0.5 F#5:0.5 D5:1 |'
            'G5:0.5 B5:0.5 D6:0.5 B5:0.5 E6:0.5 D6:0.5 B5:1 |'
            'A5:0.5 C#6:0.5 E6:0.5 C#6:0.5 A5:2 |'
            'D5:0.5 F#5:0.5 A5:0.5 D6:0.5 C#6:0.5 A5:0.5 F#5:1 |'
            'B4:0.5 D5:0.5 F#5:0.5 B5:0.5 D6:0.5 E6:0.5 F#6:1 |'
            'G6:0.5 F#6:0.5 E6:0.5 D6:0.5 E6:0.5 C#6:0.5 A5:1 |'
            'D6:0.5 A5:0.5 F#5:0.5 A5:0.5 D6:2')
    s.melody('lead', 0, tune, vel=0.8)
    s.melody('harm', 0, tune, octave=-1, vel=0.5)
    pat = {'k': 'X.......X.......', 'h': 'x.x.x.x.x.x.x.x.', 'c': '....x.......x...'}
    for i, c in enumerate(prog):
        b = i * 4
        for tok in c.split():
            nm, _, ln = tok.partition('/')
            ln = float(ln) if ln else 4
            root, q = chord(nm, 2)
            root = root + 12 if root < pitch('C#2') else root
            for j in range(int(ln * 2)):
                s.note('bass', b + j * 0.5, 0.45, root + (0, 12, 7, 12)[j % 4], 0.8)
            b += ln
        s.drum(i, pat, vel=0.5)
        s.drum(i, {'b': 'x.......x.x.....', 'n': '....x.......x..x'}, vel=0.8)
    chip_chords(s, 0, prog, vel=0.6, octave=4)
    s.fx.append((0, sfx_coin(0.8)))
    s.fx.append((4 * 4 + 3, sfx_zap(0.3, 0.8)))
    s.fx.append((7 * 4 + 2, sfx_powerup(s.seconds(2))))
    s.mix['drums'] = 0.6
    return s

# ---------------------------------------------------------------- stingers


def sting_boot():
    """The hook's first notes and a crash: a fresh start, a new section."""
    s = Song('Sting: Boot', 124, 1)
    theme_parts(s)
    s.melody('lead', 0, 'F#5:0.5 A5:0.5 D6:2')
    s.melody('bell', 0, 'F#6:0.5 A6:0.5 D7:2', vel=0.5)
    s.chords('brass', 0, 'D/2.5', octave=4, vel=0.9, inv=False)
    s.chords('pad', 0, 'D/3', vel=0.7)
    s.note('bass', 0, 2, 'D2', 1.0)
    s.drum(0, {'k': 'X.......', 'C': 'X', 's': 'X'}, steps=8)
    s.chords('chiparp', 0, 'D/2.5', octave=5, vel=0.7, inv=False)
    s.fx.append((1.0, sfx_coin()))
    s.bars = 1
    s.tail = 1.0
    return s


def sting_whoosh():
    """A quick arp up into a gated snare: between topics."""
    s = Song('Sting: Next Up', 124, 1)
    theme_parts(s)
    for i, p in enumerate(['D5', 'F#5', 'A5', 'D6', 'F#6', 'A6']):
        s.note('arp', i * 0.25, 0.25, p, 0.9 + i * 0.02)
    s.mix['drums'] = 0.22
    s.fx.append((0, noise_riser(s.seconds(1.5))))
    s.drum(0, {'s': '......X', 'k': '......X', 'o': '......X'}, steps=16)
    s.note('bell', 1.5, 2, 'D7', 0.5)
    s.fx.append((0, sfx_powerup(s.seconds(1.5))))
    s.bars = 0.5
    s.tail = 1.8
    return s


def sting_nibble():
    """Four notes: half a byte. For a quick fact, or a 'did you know'."""
    s = Song('Sting: Nibble', 124, 1)
    theme_parts(s)
    s.melody('bell', 0, 'D6:0.25 A6:0.25 F#6:0.25 D7:1.5', vel=0.65)
    s.melody('chiplead', 0, 'D6:0.25 A6:0.25 F#6:0.25 D7:0.5', vel=0.7)
    s.bars = 0.5
    s.tail = 1.6
    return s


def sting_oops():
    """Something crashed. It happens a lot when you write an OS."""
    s = Song('Sting: Oops', 124, 1)
    s.part('bleep', lambda p, d, v: chip_sq(p, d, v, 0.5), gain=2.6, send=0.15, midi=(0, 80))
    s.part('bass', bass, gain=0.9, send=0.05, midi=(1, 38))
    s.melody('bleep', 0, 'G5:0.5 E5:0.5 C#5:0.5 A4:1.5')
    s.note('bass', 1.5, 1.5, 'A1', 0.9)
    s.drum(0, {'k': '......X.'}, steps=8)
    s.mix['drums'] = 0.45
    s.bars = 1
    s.tail = 1.2
    return s


def sting_outro():
    """The theme's cadence and a big D: end of an episode."""
    s = Song('Sting: See You Next Time', 124, 3)
    theme_parts(s)
    section(s, 0, ['G/2 A/2'], 'B5:1 D6:1 C#6:1 E6:1', drums=FILL, fill=False, brass_hits=False, bells=True)
    s.drum(0, FILL)
    s.drum(1, {'k': 'X', 'C': 'X', 's': 'X'})
    s.chords('pad', 1, 'D/6', vel=0.8)
    s.chords('brass', 1, 'D/2', octave=4, vel=0.95, inv=False)
    s.note('bass', 4, 2, 'D2', 1.0)
    s.note('lead', 4, 4, 'D6', 0.95)
    for j, p in enumerate(['D6', 'F#6', 'A6', 'D7']):
        s.note('bell', 4 + j * 0.25, 4, p, 0.45)
    s.fx.append((2, sfx_powerup(s.seconds(2))))
    s.chords('chiparp', 1, 'D/3', octave=5, vel=0.7, inv=False)
    s.fx.append((5, sfx_coin()))
    s.mix['drums'] = 0.2
    s.bars = 2
    s.tail = 3.5
    return s


def theme_outro():
    """The outro: the theme's bell-led middle for the "next time" teaser, the
    button as the logo lands (bar 8), then four soft bars under the end card."""
    s = Song('My Life in 8-Bits and Pieces (outro)', 124, 13)
    theme_parts(s)
    prog = ['G', 'A', 'F#m', 'Bm', 'G', 'A', 'Em', 'Asus4/2 A/2']
    for i, c in enumerate(prog):
        s.chords('pad', i, c, vel=0.6)
        bass_bar(s, 'bass', i, c, pattern='root', vel=0.7)
        if i >= 4:
            arp_bar(s, 'arp', i, c, vel=0.55)
        s.drum(i, HALF if i < 7 else SNAREFILL, vel=0.8)
    s.melody('bell', 0, 'D6:2 E6:1 F#6:1 | E6:4 | C#6:2 D6:1 E6:1 | F#6:4 | '
             'B5:2 D6:1 G6:1 | E6:4 | G6:2 F#6:1 E6:1 | E6:2 C#6:2', vel=0.6)
    chip_chords(s, 0, prog, vel=0.75)
    s.fx.append((4 * 4, sfx_zap()))
    s.fx.append((6 * 4, noise_riser(s.seconds(8))))
    s.fx.append((7 * 4 + 2, sfx_powerup(s.seconds(2))))
    # bar 8: the button
    s.drum(8, {'k': 'X', 'C': 'X'})
    s.chords('pad', 8, 'D/4', vel=0.8)
    s.chords('brass', 8, 'D/1.5', octave=4, vel=0.9, inv=False)
    s.note('bass', 32, 2, 'D2', 1.0)
    s.note('lead', 32, 3, 'D6', 0.9)
    s.note('bell', 32, 3, 'D7', 0.5)
    s.fx.append((33, sfx_coin(0.8)))
    # bars 9 to 12: soft, under the end card
    for i, c in enumerate(['D', 'Bm', 'G', 'Asus4/2 A/2']):
        s.chords('pad', 9 + i, c, vel=0.45)
        arp_bar(s, 'arp', 9 + i, c.split()[0].split('/')[0], vel=0.35)
        s.drum(9 + i, {'k': 'X.......X.......', 'h': '..x...x...x...x.'}, vel=0.45)
    s.melody('bell', 9, 'F#6:4 | D6:4 | B5:4 | C#6:2 E6:2', vel=0.4)
    chip_chords(s, 11, ['G', 'Asus4/2 A/2'], vel=0.5)
    s.chords('pad', 13, 'D/4', vel=0.5)
    s.note('bell', 52, 4, 'D6', 0.45)
    s.tail = 3.0
    return s


PIECES = {
    'theme': ('01 Theme (full)', theme_full, False),
    'intro': ('02 Theme (intro edit)', theme_intro, False),
    'workbench': ('10 Bed - Workbench (loop)', bed_workbench, True),
    'demo': ('11 Bed - Demo Mode (loop)', bed_demo, True),
    'fireside': ('12 Bed - Fireside Chat (loop)', bed_fireside, True),
    'arcade': ('13 Bed - Insert Coin (loop)', bed_arcade, True),
    'boot': ('20 Sting - Boot', sting_boot, False),
    'whoosh': ('21 Sting - Next Up', sting_whoosh, False),
    'nibble': ('22 Sting - Nibble', sting_nibble, False),
    'oops': ('23 Sting - Oops', sting_oops, False),
    'outro': ('24 Sting - See You Next Time', sting_outro, False),
    'outrotheme': ('03 Theme (outro)', theme_outro, False),
}


def make(key):
    name, fn, loop = PIECES[key]
    if loop:
        s, x, _ = loop_bed(fn)
    else:
        s = fn()
        x = s.render()
    s.write_midi(os.path.join(OUT, name + '.mid'))
    x = s.master(x)
    write_wav(os.path.join(OUT, name + '.wav'), x)
    print(f'{name}: {len(x) / SR:.1f} s')


if __name__ == '__main__':
    keys = sys.argv[1:] or list(PIECES)
    for k in keys:
        make(k)
