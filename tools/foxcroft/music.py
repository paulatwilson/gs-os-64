#!/usr/bin/env python3
"""Little Foxcroft's music: the theme and three mood pieces, as standard
MIDI files (format 1) for Music Shop (docs/music-shop-spec.md, "Songs").

    python3 tools/foxcroft/music.py        writes disk/foxcroft/music/*.mid

Soft instruments only, the ones Music Shop plays as sines and triangles:
celesta, vibes, music box, flute, warm pad, plucked bass, pizzicato.
Melodies are "NOTE:BEATS" strings, "r" a rest, "|" between bars.
"""
import os, struct

TPB = 480
NAMES = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
CELESTA, GLOCK, MUSICBOX, VIBES = 8, 9, 10, 11
ORGAN, ABASS, PIZZ, FLUTE, RECORDER, OCARINA, PAD, HALO, ATMOS, WIND = 19, 32, 45, 73, 74, 79, 89, 94, 99, 122


def pitch(n):
    k = NAMES[n[0]]
    i = 1
    while i < len(n) and n[i] in '#b':
        k += 1 if n[i] == '#' else -1
        i += 1
    return 12 * (int(n[i:]) + 1) + k


QUAL = {'': (0, 4, 7), 'm': (0, 3, 7), 'sus4': (0, 5, 7), 'sus2': (0, 2, 7), '7': (0, 4, 7, 10), 'm7': (0, 3, 7, 10),
        'maj7': (0, 4, 7, 11), 'add9': (0, 4, 7, 14), 'madd9': (0, 3, 7, 14)}


def chord(name, octave=3):
    i = 2 if len(name) > 1 and name[1] in '#b' else 1
    return pitch(name[:i] + str(octave)), QUAL[name[i:]]


class Song:
    def __init__(self, bpm, beats):
        self.bpm, self.beats = bpm, beats
        self.parts = {}
        self.markers = []
        self.end = 0

    def part(self, name, channel, program, volume=100):
        self.parts[name] = [channel, program, volume, []]

    def note(self, part, beat, beats, p, vel=70):
        ch, _, _, ev = self.parts[part]
        on, off = int(round(beat * TPB)), int(round((beat + beats) * TPB)) - 8
        ev.append((on, 1, 0x90 | ch, p, vel))
        ev.append((max(on + 10, off), 0, 0x80 | ch, p, 0))
        self.end = max(self.end, beat + beats)

    def melody(self, part, bar, text, octave_shift=0, vel=72):
        beat = bar * self.beats
        for tok in text.replace('|', ' ').split():
            n, b = tok.split(':')
            b = float(b)
            if n != 'r':
                self.note(part, beat, b * .96, pitch(n) + 12 * octave_shift, vel)
            beat += b
        return beat

    def write(self, path, loop_bar=0, end_bar=None):
        end_beat = (end_bar * self.beats) if end_bar is not None else self.end
        tracks = []
        meta = [(0, 0, b'\xff\x51\x03' + struct.pack('>I', int(60_000_000 / self.bpm))[1:]),
                (0, 0, b'\xff\x58\x04' + bytes([self.beats, 2, 24, 8])),
                (int(loop_bar * self.beats * TPB), 0, b'\xff\x06\x09loopStart'),
                (int(end_beat * TPB), 0, b'\xff\x06\x07loopEnd')]
        tracks.append(meta)
        for ch, prog, vol, ev in self.parts.values():
            t = [(0, 0, bytes([0xC0 | ch, prog])), (0, 0, bytes([0xB0 | ch, 7, vol]))]
            for tick, order, st, a, b in ev:
                if tick <= end_beat * TPB:
                    t.append((tick, order, bytes([st, a, b])))
            tracks.append(t)
        out = b'MThd' + struct.pack('>IHHH', 6, 1, len(tracks), TPB)
        for t in tracks:
            t.sort(key=lambda e: (e[0], e[1]))
            data, now = b'', 0
            for tick, _, msg in t:
                d = tick - now
                now = tick
                v = bytes([d & 0x7f])
                d >>= 7
                while d:
                    v = bytes([0x80 | (d & 0x7f)]) + v
                    d >>= 7
                data += v + msg
            data += b'\x00\xff\x2f\x00'
            out += b'MTrk' + struct.pack('>I', len(data)) + data
        open(path, 'wb').write(out)


def arpeggio(s, part, bar, name, pattern, octave=4, vel=52, step=.5):
    root, q = chord(name, octave)
    tones = [root + i for i in q] + [root + 12 + i for i in q]
    beat = bar * s.beats
    for k, idx in enumerate(pattern):
        if idx is not None:
            s.note(part, beat + k * step, step * 1.6, tones[idx], vel - (6 if k % 2 else 0))


def pad(s, part, bar, name, bars=1, octave=3, vel=46):
    root, q = chord(name, octave)
    for i in q[:3]:
        s.note(part, bar * s.beats, bars * s.beats - .05, root + 12 + i if i < 5 else root + i, vel)


def bass(s, part, bar, name, beats=None, vel=64):
    root, _ = chord(name, 2)
    s.note(part, bar * s.beats, (beats or s.beats) - .1, root, vel)


# ------------------------------------------------------------------ the theme
def theme():
    """'The Unmaking': the title. D minor, 3/4, a celesta turning over
    like a music box, a flute that sounds as if it knows something."""
    s = Song(80, 3)
    s.part('cel', 0, CELESTA, 92)
    s.part('pad', 1, PAD, 84)
    s.part('bass', 2, ABASS, 96)
    s.part('flute', 3, FLUTE, 100)
    s.part('box', 4, MUSICBOX, 80)
    s.part('wind', 5, WIND, 18)
    A = ['Dm', 'Dm', 'Bb', 'A', 'Gm', 'Bb', 'Asus4', 'A']
    B = ['Dm', 'F', 'C', 'Dm', 'Bb', 'F', 'Gm', 'A']
    C = ['F', 'C', 'Dm', 'Bb', 'Gm', 'Dm', 'Bb', 'A']
    prog = ['Dm', 'Dm', 'Gm', 'A'] + A + B + C + A
    arp = [0, 2, 3, 4, 3, 2]
    for bar, c in enumerate(prog):
        arpeggio(s, 'cel', bar, c, arp, 4, 46 if bar < 4 else 50)
        if bar >= 2:
            pad(s, 'pad', bar, c, 1, 3, 40)
        if bar >= 4:
            bass(s, 'bass', bar, c, 2.5, 58)
            if c in ('A', 'Asus4'):
                s.note('bass', bar * 3 + 2.5, .45, pitch('E2'), 50)
    s.note('wind', 0, 12, 60, 40)
    s.melody('flute', 4, 'A4:2 D5:1 | E5:1.5 F5:.5 E5:1 | D5:3 | C#5:2 A4:1 | Bb4:1 D5:1 G5:1 | F5:2 D5:1 | E5:1 D5:1 E5:1 | C#5:3')
    s.melody('flute', 12, 'F5:2 A5:1 | C6:2 A5:1 | G5:1.5 F5:.5 E5:1 | D5:3 | D5:1 F5:1 Bb5:1 | A5:2 F5:1 | G5:1 F5:1 D5:1 | E5:3')
    s.melody('box', 20, 'A5:1 C6:1 F6:1 | G6:1.5 E6:.5 C6:1 | D6:1 F6:1 A6:1 | F6:3 | D6:1 Bb5:1 G5:1 | A5:1 D6:1 F6:1 | F6:1 E6:1 D6:1 | C#6:3', vel=60)
    s.melody('flute', 20, 'r:3 | r:3 | r:3 | r:1 D5:1 F5:1 | G5:3 | F5:2 A4:1 | Bb4:1 A4:1 G4:1 | A4:3', -0, 56)
    s.melody('flute', 28, 'A4:2 D5:1 | E5:1.5 F5:.5 E5:1 | D5:3 | C#5:2 A4:1 | Bb4:1 D5:1 G5:1 | F5:1 E5:1 D5:1 | E5:2 C#5:1 | D5:3')
    s.write(os.path.join(OUT, 'Theme.mid'), loop_bar=4, end_bar=len(prog))


# ------------------------------------------------------------------ the village
def village():
    """'Little Foxcroft': the lanes and the green. G, 6/8 written as 3/4
    in pairs, pizzicato and flute, a glockenspiel catching the light."""
    s = Song(96, 3)
    s.part('pizz', 0, PIZZ, 88)
    s.part('bass', 1, ABASS, 92)
    s.part('flute', 2, FLUTE, 96)
    s.part('glock', 3, GLOCK, 66)
    s.part('pad', 4, PAD, 70)
    prog = ['G', 'G', 'C', 'G', 'Em', 'C', 'D', 'D', 'G', 'Bm', 'C', 'G', 'Am', 'C', 'D', 'G',
            'C', 'G', 'Am', 'Em', 'C', 'G', 'Dsus4', 'D']
    for bar, c in enumerate(prog):
        root, q = chord(c, 3)
        bass(s, 'bass', bar, c, 1, 56)
        for k in (1, 2):
            for i in q[:3]:
                s.note('pizz', bar * 3 + k, .4, root + 12 + i, 42)
        pad(s, 'pad', bar, c, 1, 3, 30)
    s.melody('flute', 0, 'D5:1 B4:.5 C5:.5 D5:1 | G5:2 D5:1 | E5:1 C5:.5 D5:.5 E5:1 | D5:3 | B4:1 E5:1 G5:1 | E5:1.5 D5:.5 C5:1 | A4:1 B4:.5 C5:.5 D5:1 | A4:3')
    s.melody('flute', 8, 'D5:1 B4:.5 C5:.5 D5:1 | F#5:1.5 E5:.5 D5:1 | E5:1 G5:1 E5:1 | D5:2 B4:1 | C5:1 E5:1 A5:1 | G5:1 E5:1 C5:1 | B4:1 C5:1 A4:1 | G4:3')
    s.melody('flute', 16, 'E5:1 G5:1 C6:1 | B5:2 G5:1 | A5:1 C6:.5 B5:.5 A5:1 | G5:3 | E5:1 G5:1 C6:1 | D6:1.5 B5:.5 G5:1 | A5:3 | F#5:3', vel=64)
    for bar in range(0, 24, 2):
        s.melody('glock', bar, 'r:2.5 D6:.5 | G6:.5 r:2.5', vel=40)
    s.write(os.path.join(OUT, 'Village.mid'), 0, len(prog))


# ------------------------------------------------------------------ the millpond
def pond():
    """'The Millpond': slow, watery vibes over a pad, E minor drifting to
    C; a flute now and then, like something rising for a fly."""
    s = Song(66, 4)
    s.part('vibes', 0, VIBES, 90)
    s.part('pad', 1, HALO, 80)
    s.part('bass', 2, ABASS, 80)
    s.part('flute', 3, FLUTE, 84)
    s.part('box', 4, CELESTA, 64)
    prog = ['Em', 'Cmaj7', 'Am', 'B', 'Em', 'Cmaj7', 'G', 'D', 'Am', 'Em', 'Cmaj7', 'Bsus4', 'Em', 'Cmaj7', 'Am', 'B']
    pat = [0, 2, 4, 5, 4, 2, 1, 2]
    for bar, c in enumerate(prog):
        name = c
        arpeggio(s, 'vibes', bar, name if name != 'Bsus4' else 'Bsus4', pat, 4, 44)
        pad(s, 'pad', bar, name, 1, 3, 34)
        bass(s, 'bass', bar, name, 3.5, 48)
    s.melody('flute', 2, 'r:2 B4:1 E5:1 | F#5:3 E5:1 | G5:4 | r:4 | r:2 B4:1 G5:1 | F#5:2 D5:2 | E5:4', vel=56)
    s.melody('flute', 10, 'r:2 E5:1 G5:1 | B5:3 A5:1 | F#5:4 | r:4 | r:2 G5:1 E5:1 | F#5:3 D#5:1 | E5:4', vel=56)
    for bar in (1, 5, 9, 13):
        s.melody('box', bar, 'r:3 B6:.5 G6:.5', vel=34)
    s.write(os.path.join(OUT, 'Pond.mid'), 0, len(prog))


# ------------------------------------------------------------------ the wood
def wood():
    """'The Briar-Toll': the beechwood's edge. A minor with a Phrygian
    shadow (the B flat), a low drone, a music box that's lost its place."""
    s = Song(58, 4)
    s.part('pad', 0, PAD, 84)
    s.part('drone', 1, ATMOS, 70)
    s.part('box', 2, MUSICBOX, 74)
    s.part('flute', 3, FLUTE, 80)
    s.part('wind', 4, WIND, 18)
    prog = ['Am', 'Bb', 'Am', 'Gm', 'Am', 'Bb', 'F', 'E', 'Am', 'Dm', 'Bb', 'E']
    for bar, c in enumerate(prog):
        pad(s, 'pad', bar, c, 1, 3, 36)
        s.note('drone', bar * 4, 3.9, pitch('A2'), 40)
    for bar in range(0, 12, 4):
        s.note('wind', bar * 4 + 1, 6, 62, 34)
    s.melody('box', 0, 'E6:1 r:1 A6:.5 G6:.5 E6:1 | F6:2 r:2 | E6:.5 D6:.5 C6:1 r:2 | D6:2 Bb5:2', vel=46)
    s.melody('box', 4, 'E6:1 r:1 A6:.5 G6:.5 E6:1 | F6:2 r:2 | C6:1 A5:1 r:1 C6:1 | B5:4', vel=46)
    s.melody('flute', 8, 'A4:2 C5:1 E5:1 | F5:3 D5:1 | Bb4:2 A4:1 F4:1 | G#4:4', vel=50)
    s.write(os.path.join(OUT, 'Wood.mid'), 0, len(prog))


HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', 'disk', 'foxcroft', 'music')

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    theme(); village(); pond(); wood()
    print('written', sorted(os.listdir(OUT)))
