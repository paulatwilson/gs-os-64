#!/usr/bin/env python3
"""Rex Rocket's music: the four level tunes and Maddox's record shop songs.

Writes standard MIDI files (format 1) into disk/rexrocket/music/, played by
Music Shop on its own chip (docs/music-shop-spec.md, "Songs"). No libraries:
our own small MIDI writer. Run from the top of the tree:

    python3 tools/rexrocket/music.py

Each song is written in sections (intro, groove, tune, breakdown...), so a
level's music goes a long way before it comes round again. The level tunes
loop as a whole; the shop songs play once each, picked at random.

Notes are written as names (A4 is the A above middle C), lengths in beats.
A melody is a string of "NOTE:BEATS" with "r" for a rest and "|" between
bars (only for reading: the lengths are what count).
"""
import os, struct

TPB = 480                       # ticks a beat
NAMES = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}


def pitch(n):
    """'C#4' -> 61, 'Bb3' -> 58."""
    k = NAMES[n[0]]
    i = 1
    while i < len(n) and n[i] in '#b':
        k += 1 if n[i] == '#' else -1
        i += 1
    return 12 * (int(n[i:]) + 1) + k


# Chords: a root name with its octave, then a quality.
QUAL = {'': (0, 4, 7), 'm': (0, 3, 7), '7': (0, 4, 7, 10), 'm7': (0, 3, 7, 10), 'maj7': (0, 4, 7, 11),
        'sus4': (0, 5, 7), '5': (0, 7, 12), 'dim': (0, 3, 6)}


def chord(name):
    """'Am' -> (root pitch at octave 3, intervals). Roots sit in octave 3."""
    i = 2 if len(name) > 1 and name[1] in '#b' else 1
    return pitch(name[:i] + '3'), QUAL[name[i:]]


class Song:
    def __init__(self, title, bpm, beats=4):
        self.title, self.bpm, self.beats = title, bpm, beats
        self.parts = {}             # name -> [channel, program, events]
        self.bar = 0                # where the next section starts, in bars
        self.markers = []

    def part(self, name, channel, program):
        self.parts[name] = [channel, program, []]

    def note(self, part, beat, beats, p, vel=90):
        """A note at `beat` (from the song's start), `beats` long."""
        if part not in self.parts:
            return
        ch, _, ev = self.parts[part]
        on = int(round(beat * TPB))
        off = on + max(1, int(round(beats * TPB)) - 8)          # a breath between notes
        ev.append((on, 1, bytes([0x90 | ch, p, max(1, min(127, vel))])))
        ev.append((off, 0, bytes([0x80 | ch, p, 0])))

    def at(self, bar, beat=0.0):
        return (self.bar + bar) * self.beats + beat

    # ---- Writing parts, bar by bar, from the current section ----

    def melody(self, part, text, bar=0, octave=0, vel=96):
        b = self.at(bar)
        for tok in text.replace('|', ' ').split():
            n, ln = tok.split(':')
            ln = float(ln)
            if n != 'r':
                self.note(part, b, ln, pitch(n) + 12 * octave, vel)
            b += ln

    def drums(self, bar, pattern, vel=100):
        """pattern: {drum note: 'x..x' a step each}, 16 steps a 4/4 bar."""
        for d, steps in pattern.items():
            n = len(steps)
            for i, c in enumerate(steps):
                if c in 'xX':
                    self.note('drums', self.at(bar, i * self.beats / n), .25, d, vel if c == 'x' else vel + 20)
                elif c == 'o':
                    self.note('drums', self.at(bar, i * self.beats / n), .25, d, vel - 35)


def write(song, path):
    """Format 1: a tempo track, then one track a part."""
    def vlq(n):
        out = [n & 0x7f]
        n >>= 7
        while n:
            out.insert(0, 0x80 | (n & 0x7f))
            n >>= 7
        return bytes(out)

    def track(events, name):
        data = b'\x00\xff\x03' + vlq(len(name)) + name.encode()
        last = 0
        for t, _, msg in sorted(events, key=lambda e: (e[0], e[1])):
            data += vlq(t - last) + msg
            last = t
        data += b'\x00\xff\x2f\x00'
        return b'MTrk' + struct.pack('>I', len(data)) + data

    end = song.bar * song.beats * TPB
    tempo = [(0, 0, b'\xff\x51\x03' + struct.pack('>I', int(60_000_000 / song.bpm))[1:]),
             (0, 0, b'\xff\x58\x04' + bytes([song.beats, 2, 24, 8]))]
    tempo += [(int(b * TPB), 0, b'\xff\x06' + bytes([len(m)]) + m.encode()) for b, m in song.markers]
    tempo.append((end, 0, b'\xff\x01\x00'))        # so the song is exactly its bars long
    tracks = [track(tempo, song.title)]
    for name, (ch, prog, ev) in song.parts.items():
        head = [(0, 0, bytes([0xc0 | ch, prog]))] if ch != 9 else []
        tracks.append(track(head + ev, name))
    with open(path, 'wb') as f:
        f.write(b'MThd' + struct.pack('>IHHH', 6, 1, len(tracks), TPB) + b''.join(tracks))


# ---- Building blocks ----

KICK, SIDE, SNARE, CLAP, TOM_LO, HAT, TOM_MID, HAT_OPEN, TOM_HI, CRASH, RIDE, SHAKER = \
    36, 37, 38, 39, 41, 42, 45, 46, 48, 49, 51, 70


def pad(s, part, chords, vel=60, octave=1, beats_each=None):
    """Held chords, one a bar (or `beats_each`)."""
    each = beats_each or s.beats
    for i, c in enumerate(chords):
        root, q = chord(c)
        for k in q[:3]:
            s.note(part, s.at(0, i * each), each, root + k + 12 * octave, vel)


def bass(s, part, chords, pattern, vel=96, octave=0):
    """pattern: list of (beat, beats, interval) per bar; interval 12 is the octave, 7 the fifth."""
    for i, c in enumerate(chords):
        root, q = chord(c)
        root -= 12
        for b, ln, iv in pattern:
            if iv == 'third':
                iv = q[1]
            s.note(part, s.at(i, b), ln, root + iv + 12 * octave, vel)


def arp(s, part, chords, order, step=.25, vel=64, octave=1):
    """Up and down the chord: `order` indexes into root, third, fifth, octave."""
    for i, c in enumerate(chords):
        root, q = chord(c)
        tones = [root + q[0], root + q[1], root + q[2], root + 12, root + q[1] + 12, root + q[2] + 12]
        n = int(s.beats / step)
        for k in range(n):
            s.note(part, s.at(i, k * step), step, tones[order[k % len(order)]] + 12 * octave, vel)


def stabs(s, part, chords, beats, vel=80, octave=1, length=.3):
    for i, c in enumerate(chords):
        root, q = chord(c)
        for b in beats:
            for k in q[:3]:
                s.note(part, s.at(i, b), length, root + k + 12 * octave, vel)


def strum(s, part, chords, step=.5, vel=84, octave=0, power=True):
    """Guitar chords, struck every `step`: power chords (root, fifth, octave) or full."""
    for i, c in enumerate(chords):
        root, q = chord(c)
        tones = (0, 7, 12) if power else q[:3]
        for k in range(int(s.beats / step)):
            accent = 14 if k * step % 2 == 0 else 0
            for t in tones:
                s.note(part, s.at(i, k * step), step, root + t + 12 * octave, vel + accent)


def drum_bars(s, bars, pattern, start=0, vel=100):
    for b in range(start, start + bars):
        s.drums(b, pattern, vel)


def fill(s, bar, kind='toms', vel=100):
    """The last beat of a bar: a run down the toms, or a snare roll."""
    if kind == 'toms':
        for i, d in enumerate([TOM_HI, TOM_HI, TOM_MID, TOM_MID, TOM_LO, TOM_LO, TOM_LO, CRASH][:7]):
            s.note('drums', s.at(bar, 2 + i * .25 + .25), .25, d, vel)
    else:
        for i in range(8):
            s.note('drums', s.at(bar, 2 + i * .25), .25, SNARE, 60 + i * 8)


def end_section(s, bars):
    s.bar += bars


# =====================================================================
# The level tunes. Each loops as a whole.
# =====================================================================

def downtown():
    """Level 1, Downtown: neon at night, the adventure starting. Driving
    synthwave, A minor, 132 BPM. Intro, groove, tune, breakdown, tune again."""
    s = Song('Downtown', 132)
    s.part('bass', 0, 38)           # synth bass 1
    s.part('arp', 1, 80)            # square lead, quiet: the sequencer
    s.part('pad', 2, 89)            # warm pad
    s.part('lead', 3, 81)           # saw lead
    s.part('drums', 9, 0)
    octs = [(0, .5, 0), (.5, .5, 12), (1, .5, 0), (1.5, .5, 12), (2, .5, 0), (2.5, .5, 12), (3, .5, 0), (3.5, .5, 12)]
    groove = {KICK: 'x...x...x...x...', SNARE: '....x.......x...', HAT: 'x.x.x.x.x.x.x.xo'}
    A = ['Am', 'F', 'C', 'G']
    # intro: the bass and the sequencer, hats creeping in
    bass(s, 'bass', A, octs, vel=84)
    arp(s, 'arp', A, [0, 1, 2, 3, 2, 1], vel=46)
    drum_bars(s, 2, {HAT: '..x...x...x...x.'}, start=2, vel=70)
    fill(s, 3, 'snare')
    end_section(s, 4)
    # groove: everything but the tune
    ch = A + A
    bass(s, 'bass', ch, octs)
    arp(s, 'arp', ch, [0, 1, 2, 3, 2, 1], vel=52)
    pad(s, 'pad', ch, vel=48)
    drum_bars(s, 8, groove)
    s.note('drums', s.at(0), 1, CRASH, 100)
    fill(s, 7)
    end_section(s, 8)
    # the tune
    ch = ['F', 'G', 'Am', 'Am', 'F', 'G', 'C', 'E']
    bass(s, 'bass', ch, octs)
    arp(s, 'arp', ch, [0, 2, 3, 2], vel=44)
    pad(s, 'pad', ch, vel=44)
    drum_bars(s, 8, groove)
    s.note('drums', s.at(0), 1, CRASH, 100)
    s.melody('lead', 'A4:1.5 G4:.5 A4:1 C5:1 | B4:1.5 A4:.5 G4:1 D5:1 | E5:2 D5:.5 C5:.5 B4:.5 A4:.5 | A4:3 r:1 |'
                     'A4:1.5 G4:.5 A4:1 C5:1 | D5:1.5 C5:.5 B4:1 D5:1 | E5:1.5 D5:.5 C5:1 G4:1 | G#4:2 B4:2')
    fill(s, 7)
    end_section(s, 8)
    # the breakdown: half time, darker chords, the sequencer up front
    ch = ['Dm', 'Am', 'Bb', 'C', 'Dm', 'Am', 'Bb', 'E']
    bass(s, 'bass', ch, [(0, 1.5, 0), (1.5, .5, 0), (2, 2, 7)], vel=88)
    arp(s, 'arp', ch, [0, 1, 2, 3, 4, 3, 2, 1], vel=58)
    pad(s, 'pad', ch, vel=56)
    drum_bars(s, 6, {KICK: 'x.......x.......', SNARE: '........x.......', SHAKER: 'x.x.x.x.x.x.x.x.'})
    drum_bars(s, 2, {KICK: 'x...x...x...x...', SNARE: '..x...x...x.xxxx'}, start=6)
    end_section(s, 8)
    # the tune again, higher, answering itself
    ch = A + A
    bass(s, 'bass', ch, octs)
    arp(s, 'arp', ch, [0, 1, 2, 3, 2, 1], vel=44)
    pad(s, 'pad', ch, vel=44)
    drum_bars(s, 8, groove)
    s.note('drums', s.at(0), 1, CRASH, 100)
    s.melody('lead', 'E5:1 r:.5 E5:.5 D5:1 C5:1 | C5:1 r:.5 C5:.5 A4:2 | G4:1 r:.5 G4:.5 C5:1 E5:1 | D5:4 |'
                     'E5:1 r:.5 E5:.5 G5:1 E5:1 | F5:1.5 E5:.5 C5:2 | E5:1 D5:1 C5:1 G4:1 | B4:2 D5:2')
    fill(s, 7, 'snare')
    end_section(s, 8)
    return s


def sewers():
    """Level 2, The Sewers: dark, damp, dripping. A slow walking bass,
    drips, a lonely clarinet. D minor, 92 BPM."""
    s = Song('The Sewers', 92)
    s.part('bass', 0, 32)           # plucked acoustic bass
    s.part('drip', 1, 123)          # ice plinks: drips
    s.part('pad', 2, 48)            # slow strings
    s.part('lead', 3, 71)           # clarinet
    s.part('wind', 4, 122)          # wind through the pipes
    s.part('drums', 9, 0)
    walk = [(0, 1, 0), (1.5, .5, 7), (2, 1, 12), (3, .5, 7), (3.5, .5, 'third')]
    kit = {SIDE: '....x.......x...', SHAKER: 'x.o.x.o.x.o.x.oo', KICK: 'x.........x.....'}
    drips = 'A5 F5 D6 E5 A5 C6 F5 G5'.split()

    def drip(bars, seed):
        for b in range(bars):
            for k in range(2):
                h = (b * 7 + k * 13 + seed * 5) % 16
                s.note('drip', s.at(b, h / 4), .5, pitch(drips[(b + k + seed) % len(drips)]), 58 + (h % 3) * 12)

    def wind(bars):
        for b in range(0, bars, 8):
            s.note('wind', s.at(b), 6, pitch('D3'), 50)

    A = ['Dm', 'Dm', 'Bb', 'A', 'Dm', 'Dm', 'Gm', 'A']
    # in the dark: the bass and the drips
    bass(s, 'bass', A, walk, vel=100)
    drip(8, 0)
    wind(8)
    drum_bars(s, 4, {SHAKER: 'x.o.x.o.x.o.x.o.'}, start=4, vel=70)
    end_section(s, 8)
    # the clarinet
    ch = ['Dm', 'Dm', 'Bb', 'A', 'Dm', 'Gm', 'Eb', 'A']
    bass(s, 'bass', ch, walk, vel=100)
    pad(s, 'pad', ch, vel=40, octave=0)
    drum_bars(s, 8, kit, vel=90)
    drip(8, 3)
    s.melody('lead', 'D4:1 F4:1 A4:1.5 G4:.5 | F4:2 E4:1 D4:1 | D4:1 F4:1 Bb4:1.5 A4:.5 | G4:1 F4:1 E4:2 |'
                     'A4:1 C5:1 D5:1.5 C5:.5 | Bb4:2 A4:1 G4:1 | G4:1 Bb4:1 G4:1 Eb4:1 | C#4:2 E4:2', vel=88)
    end_section(s, 8)
    # deeper down: a strange turn (Eb, the flat second), drips answering
    ch = ['Gm', 'Dm', 'Eb', 'A', 'Gm', 'Dm', 'Eb', 'A']
    bass(s, 'bass', ch, [(0, 2, 0), (2, 1, 7), (3, 1, 12)], vel=96)
    pad(s, 'pad', ch, vel=52, octave=0)
    drum_bars(s, 8, {KICK: 'x.......x.......', SHAKER: 'x...x...x...x...'}, vel=80)
    s.melody('drip', 'D6:.5 r:1 A5:.5 r:2 | r:4 | Eb6:.5 r:1 Bb5:.5 r:2 | r:2 C#6:.5 r:1.5 |'
                     'D6:.5 r:.5 F6:.5 r:.5 D6:.5 r:1.5 | r:4 | G5:.5 r:.5 Bb5:.5 r:.5 Eb6:1 r:1 | E6:2 r:2', vel=70)
    wind(8)
    end_section(s, 8)
    # the clarinet again, lower and slower to close the circle
    bass(s, 'bass', A, walk, vel=100)
    pad(s, 'pad', A, vel=36, octave=0)
    drum_bars(s, 8, kit, vel=86)
    drip(8, 6)
    s.melody('lead', 'A4:2 G4:1 F4:1 | E4:1 F4:1 D4:2 | F4:2 E4:1 D4:1 | C#4:3 r:1 |'
                     'D4:1 E4:1 F4:1 A4:1 | G4:2 F4:1 E4:1 | D4:1 Bb3:1 D4:1 E4:1 | E4:3 r:1', vel=80)
    end_section(s, 8)
    return s


def factory():
    """Level 3, Robot Factory: pistons and conveyor belts. A machine of a
    bass, stabs, robot bleeps, a crunchy guitar riff. C minor, 140 BPM;
    the last part climbs to D minor."""
    s = Song('Robot Factory', 140)
    s.part('bass', 0, 39)           # synth bass 2 (saw)
    s.part('stab', 1, 61)           # brass stabs
    s.part('bleep', 2, 124)         # robots' bleeps
    s.part('lead', 3, 29)           # overdriven guitar
    s.part('pad', 4, 50)            # synth strings
    s.part('drums', 9, 0)
    machine = [(i * .25, .25, (0, 0, 12, 0, 0, 12, 0, 7)[i % 8]) for i in range(16)]
    beat = {KICK: 'x.....x.x.......', CLAP: '....x.......x...', HAT: 'xoxoxoxoxoxoxoxo'}

    def bleeps(bars, notes, seed=0):
        for b in range(0, bars, 2):
            for k, n in enumerate(notes):
                s.note('bleep', s.at(b + 1, 3 + k * .25), .2, pitch(n) + (seed if b % 4 else 0), 60)

    A = ['Cm', 'Cm', 'Ab', 'Bb', 'Cm', 'Cm', 'Fm', 'G']
    # the machine starts
    bass(s, 'bass', A[:4], machine, vel=86)
    bleeps(4, ['C6', 'G5', 'Eb6', 'C6'])
    drum_bars(s, 2, {HAT: 'x.x.x.x.x.x.x.x.'}, start=2, vel=70)
    fill(s, 3, 'snare')
    end_section(s, 4)
    # the line runs
    bass(s, 'bass', A, machine)
    stabs(s, 'stab', A, [1.5, 3.5], vel=70)
    drum_bars(s, 8, beat)
    bleeps(8, ['C6', 'G5', 'Eb6', 'C6'])
    s.note('drums', s.at(0), 1, CRASH, 100)
    fill(s, 7)
    end_section(s, 8)
    # the riff
    riff = 'C4:.5 C4:.5 Eb4:.5 C4:.5 F4:.5 C4:.5 Gb4:.5 F4:.5 |'
    bass(s, 'bass', A, machine)
    stabs(s, 'stab', A, [3.5], vel=64)
    drum_bars(s, 8, beat)
    s.note('drums', s.at(0), 1, CRASH, 100)
    s.melody('lead', riff * 2 + 'Ab4:.5 Ab4:.5 G4:.5 F4:.5 Eb4:1 C4:1 | Bb3:.5 C4:.5 D4:.5 Eb4:.5 F4:1 D4:1 |' +
             riff + 'C4:.5 C4:.5 Eb4:.5 G4:.5 Bb4:1 G4:1 | Ab4:1 G4:1 F4:1 Eb4:1 | D4:1 F4:1 G4:2', vel=92)
    fill(s, 7)
    end_section(s, 8)
    # the quiet bit: the belt stops, the robots talk
    ch = ['Ab', 'Bb', 'Cm', 'Cm', 'Ab', 'Bb', 'Fm', 'G']
    bass(s, 'bass', ch, [(0, 1, 0), (1.5, .5, 0), (2, 1, 12), (3, 1, 7)], vel=80)
    pad(s, 'pad', ch, vel=50)
    drum_bars(s, 8, {KICK: 'x.......x.......', HAT: '..x...x...x...x.'}, vel=86)
    s.melody('bleep', 'C6:.25 r:.25 Eb6:.25 r:.25 G6:.5 r:2.5 | Bb5:.25 r:.25 D6:.25 r:.25 F6:.5 r:2.5 |'
                      'G6:.25 F6:.25 Eb6:.25 D6:.25 C6:1 r:2 | r:4 |'
                      'C6:.25 r:.25 Eb6:.25 r:.25 Ab6:.5 r:2.5 | D6:.25 r:.25 F6:.25 r:.25 Bb6:.5 r:2.5 |'
                      'C6:.25 Eb6:.25 F6:.25 Ab6:.25 C7:1 r:2 | B5:.25 D6:.25 G6:.5 r:3', vel=64)
    drum_bars(s, 1, {SNARE: 'x.x.x.x.xxxxxxxx'}, start=7, vel=90)
    end_section(s, 8)
    # the line again, a tone higher: everything at once
    D = ['Dm', 'Dm', 'Bb', 'C', 'Dm', 'Dm', 'Gm', 'A']
    bass(s, 'bass', D, machine)
    stabs(s, 'stab', D, [1.5, 3.5], vel=72)
    drum_bars(s, 8, beat)
    s.note('drums', s.at(0), 1, CRASH, 110)
    s.melody('lead', ('D4:.5 D4:.5 F4:.5 D4:.5 G4:.5 D4:.5 Ab4:.5 G4:.5 |' * 2) +
             'Bb4:.5 Bb4:.5 A4:.5 G4:.5 F4:1 D4:1 | C4:.5 D4:.5 E4:.5 F4:.5 G4:1 E4:1 |' +
             'D4:.5 D4:.5 F4:.5 A4:.5 C5:1 A4:1 | D5:2 C5:1 A4:1 | Bb4:1 A4:1 G4:1 F4:1 | E4:2 C#4:2', vel=96)
    fill(s, 7)
    end_section(s, 8)
    return s


def tower():
    """Level 4, Sprocket Tower: the last climb and the Mega-Mech. A sinister
    organ, chugging guitars, a heroic lead over it all. B minor (harmonic),
    156 BPM."""
    s = Song('Sprocket Tower', 156)
    s.part('organ', 0, 19)          # church organ
    s.part('gtr', 1, 30)            # distortion guitar
    s.part('bass', 2, 38)           # synth bass
    s.part('lead', 3, 83)           # chiff lead
    s.part('pad', 4, 48)            # strings
    s.part('fx', 5, 125)            # a rocket rising
    s.part('drums', 9, 0)
    rock = {KICK: 'x.x...x.x.x...x.', SNARE: '....x.......x...', HAT: 'x.x.x.x.x.x.x.x.'}
    eighths = [(i * .5, .5, 0) for i in range(8)]
    A = ['Bm', 'Bm', 'G', 'F#', 'Bm', 'Bm', 'Em', 'F#']
    # the organ, alone at the top of the tower
    s.melody('organ', 'B3:1 D4:1 F#4:1 B4:1 | A#4:2 F#4:2 | G4:1 B4:1 D5:1 B4:1 | A#4:4', vel=88)
    pad(s, 'pad', ['Bm', 'Bm', 'G', 'F#'], vel=40, octave=0)
    s.note('fx', s.at(2), 8, pitch('B3'), 60)
    drum_bars(s, 1, {TOM_LO: 'x...x...x...xxxx'}, start=3, vel=90)
    end_section(s, 4)
    # the guitars come in
    strum(s, 'gtr', A, vel=74)
    bass(s, 'bass', A, eighths)
    drum_bars(s, 8, rock)
    s.note('drums', s.at(0), 1, CRASH, 110)
    s.melody('organ', 'B4:4 | A#4:4 | B4:4 | C#5:4 | D5:4 | F#5:4 | E5:4 | A#4:4', vel=60)
    fill(s, 7)
    end_section(s, 8)
    # the hero's tune
    strum(s, 'gtr', A, vel=66)
    bass(s, 'bass', A, eighths)
    drum_bars(s, 8, rock)
    s.note('drums', s.at(0), 1, CRASH, 110)
    s.melody('lead', 'F#4:.5 B4:.5 D5:.5 F#5:1.5 E5:1 | D5:1 C#5:1 B4:1 A#4:1 | B4:1 D5:1 G5:1.5 F#5:.5 |'
                     'E5:1 C#5:1 A#4:2 | B4:.5 C#5:.5 D5:1 E5:1 F#5:1 | G5:1.5 F#5:.5 E5:1 D5:1 |'
                     'C#5:1 D5:1 E5:1 G5:1 | F#5:3 r:1')
    fill(s, 7)
    end_section(s, 8)
    # the build: half the band drops out, the toms and the rocket rise
    ch = ['G', 'G', 'Em', 'Em', 'C', 'C', 'F#', 'F#']
    pad(s, 'pad', ch, vel=60)
    bass(s, 'bass', ch, [(0, 2, 0), (2, 2, 0)], vel=90)
    s.melody('organ', 'G4:2 B4:2 | D5:2 B4:2 | E4:2 G4:2 | B4:2 G4:2 | C5:2 E5:2 | G5:2 E5:2 | F#5:2 A#4:2 | C#5:2 E5:2', vel=70)
    drum_bars(s, 4, {KICK: 'x...x...x...x...', TOM_MID: '..x...x...x...x.'})
    drum_bars(s, 3, {KICK: 'x.x.x.x.x.x.x.x.', TOM_HI: '.x.x.x.x.x.x.x.x'}, start=4)
    drum_bars(s, 1, {SNARE: 'xxxxxxxxxxxxxxxx', CRASH: '............x...'}, start=7)
    s.note('fx', s.at(4), 16, pitch('B3'), 70)
    end_section(s, 8)
    # everything: the tune an octave up over the guitars
    strum(s, 'gtr', A, vel=74)
    bass(s, 'bass', A, eighths)
    pad(s, 'pad', A, vel=44)
    drum_bars(s, 8, {KICK: 'x.x.x.x.x.x.x.x.', SNARE: '....x.......x...', CRASH: 'x.......x.......'})
    s.melody('lead', 'B4:1 D5:1 F#5:2 | E5:1 D5:1 C#5:2 | D5:1 E5:1 G5:1 F#5:1 | E5:2 A#4:2 |'
                     'B4:.5 D5:.5 F#5:.5 B5:1.5 A5:1 | G5:1 F#5:1 E5:1 D5:1 | C#5:1 E5:1 G5:1 A#5:1 | B5:3 r:1')
    fill(s, 7)
    end_section(s, 8)
    return s


# =====================================================================
# Maddox Grim's record shop: original songs in the styles of the 80s,
# by made-up bands (titles are placeholders: Paul writes them). Each plays
# once; the shop picks another at random.
# =====================================================================

def shop1():
    """Synth-pop with a high, singing bass line: B minor, 124 BPM."""
    s = Song('Neon Heartache', 124)
    s.part('bass', 0, 33)           # finger bass, played high
    s.part('seq', 1, 80)            # the sequencer
    s.part('pad', 2, 89)
    s.part('lead', 3, 81)
    s.part('drums', 9, 0)
    machine = {KICK: 'x...x...x...x...', CLAP: '....x.......x...', HAT: 'xxxxxxxxxxxxxxxx'}
    V = ['Bm', 'G', 'D', 'A'] * 2
    C = ['G', 'A', 'D', 'Bm', 'G', 'A', 'D', 'D']
    hook = 'F#4:.5 F#4:.5 B4:1 A4:.5 F#4:.5 E4:1 | D4:.5 D4:.5 G4:1 F#4:.5 D4:.5 B3:1 |' \
           'A3:.5 D4:.5 F#4:1 E4:.5 D4:.5 A3:1 | C#4:.5 E4:.5 A4:1 G4:.5 F#4:.5 E4:1 |'

    def verse(lead=None):
        s.melody('bass', hook * 2, vel=92)
        arp(s, 'seq', V, [0, 2, 3, 2, 4, 2, 3, 2], vel=44)
        pad(s, 'pad', V, vel=40)
        drum_bars(s, 8, machine)
        if lead:
            s.melody('lead', lead, vel=86)
        end_section(s, 8)

    def chorus(end):
        bass(s, 'bass', C, [(0, .5, 12), (.5, .5, 12), (1, 1, 19), (2, .5, 12), (2.5, .5, 7), (3, 1, 12)], vel=88)
        arp(s, 'seq', C, [0, 1, 2, 3], vel=50)
        pad(s, 'pad', C, vel=52)
        drum_bars(s, 8, machine)
        s.note('drums', s.at(0), 1, CRASH, 100)
        s.melody('lead', 'B4:1 D5:1 E5:1.5 D5:.5 | C#5:1 A4:1 E5:2 | F#5:1 E5:1 D5:1 A4:1 | B4:3 r:1 |'
                         'B4:1 D5:1 E5:1.5 D5:.5 | C#5:1 A4:1 E5:2 |' + end, vel=96)
        fill(s, 7, 'snare')
        end_section(s, 8)

    drum_bars(s, 4, {KICK: 'x...x...x...x...', HAT: '..x...x...x...x.'})
    arp(s, 'seq', V[:4], [0, 2, 3, 2, 4, 2, 3, 2], vel=50)
    end_section(s, 4)
    verse()
    chorus('F#5:1 G5:1 A5:1 F#5:1 | E5:4')
    verse('r:16 | D5:2 C#5:2 | B4:2 A4:2 | F#4:4 | r:4')
    chorus('F#5:1 G5:1 A5:1 F#5:1 | B5:2 A5:1 F#5:1')
    bass(s, 'bass', ['Bm'] * 4, [(0, 1, 12), (1, 1, 19), (2, 2, 24)], vel=80)
    pad(s, 'pad', ['Bm', 'G', 'D', 'Bm'], vel=46)
    drum_bars(s, 3, machine)
    s.note('drums', s.at(3), 2, CRASH, 100)
    end_section(s, 4)
    return s


def shop2():
    """Hi-energy dance pop: an octave-bouncing bass, orchestra hits, piano.
    C minor into E flat, 128 BPM."""
    s = Song('Chrome Romance', 128)
    s.part('bass', 0, 38)
    s.part('hits', 1, 62)           # synth brass: the orchestra hits
    s.part('piano', 2, 0)
    s.part('lead', 3, 82)           # calliope: the voice
    s.part('drums', 9, 0)
    octave = [(i * .5, .5, 12 * (i % 2)) for i in range(8)]
    disco = {KICK: 'x...x...x...x...', SNARE: '....x.......x...', HAT_OPEN: '..x...x...x...x.', HAT: 'x...x...x...x...'}
    V = ['Cm', 'Ab', 'Eb', 'Bb'] * 2
    C = ['Ab', 'Bb', 'Eb', 'Cm', 'Fm', 'G', 'Cm', 'Cm']
    # the hits announce it
    stabs(s, 'hits', ['Cm', 'Cm', 'Ab', 'Bb'], [0, 1.5, 3], vel=96, length=.4)
    drum_bars(s, 4, {KICK: 'x..x..x.........'}, vel=110)
    end_section(s, 4)
    for verse_tune, chorus_end in [
            ('G4:1 G4:.5 Ab4:.5 G4:1 Eb4:1 | C4:2 r:2 | Eb4:1 Eb4:.5 F4:.5 G4:1 Bb4:1 | Ab4:2 G4:2 |'
             'G4:1 G4:.5 Ab4:.5 G4:1 Eb4:1 | C4:2 r:1 C4:1 | Bb3:1 C4:1 Eb4:1 F4:1 | D4:4',
             'G5:1.5 F5:.5 Eb5:1 D5:1 | C5:4'),
            ('C5:1 C5:.5 Bb4:.5 G4:1 Eb4:1 | F4:2 r:2 | G4:1 G4:.5 Ab4:.5 Bb4:1 G4:1 | Ab4:2 Bb4:2 |'
             'C5:1 C5:.5 Bb4:.5 G4:1 Eb4:1 | F4:2 r:1 Eb4:1 | D4:1 Eb4:1 F4:1 G4:1 | G4:4',
             'G5:1.5 Ab5:.5 G5:1 F5:1 | Eb5:2 D5:1 C5:1')]:
        bass(s, 'bass', V, octave)
        stabs(s, 'piano', V, [.5, 1.5, 2.5, 3.5], vel=56, length=.4)
        drum_bars(s, 8, disco)
        s.melody('lead', verse_tune, vel=90)
        end_section(s, 8)
        bass(s, 'bass', C, octave)
        stabs(s, 'hits', C, [0, 2.5], vel=88, length=.4)
        stabs(s, 'piano', C, [.5, 1.5, 2.5, 3.5], vel=60, length=.4)
        drum_bars(s, 8, disco)
        s.note('drums', s.at(0), 1, CRASH, 100)
        s.melody('lead', 'Eb5:1 Eb5:.5 F5:.5 G5:2 | F5:1 F5:.5 G5:.5 Ab5:2 | G5:1 F5:1 Eb5:1 Bb4:1 | C5:3 r:1 |'
                         'Ab5:1 G5:1 F5:1 Eb5:1 | D5:1 Eb5:1 F5:1 G5:1 |' + chorus_end, vel=100)
        fill(s, 7)
        end_section(s, 8)
    stabs(s, 'hits', ['Cm', 'Ab', 'Bb', 'Cm'], [0, 1.5, 3], vel=100, length=.4)
    drum_bars(s, 3, {KICK: 'x..x..x.........'}, vel=110)
    s.note('drums', s.at(3), 2, CRASH, 110)
    end_section(s, 4)
    return s


def shop3():
    """Dark synth pop: a pulsing low bass, metal clanks, a bell's tune.
    A minor, 112 BPM."""
    s = Song('Static Lovers', 112)
    s.part('bass', 0, 39)
    s.part('bell', 1, 11)           # vibraphone: a bell
    s.part('pad', 2, 50)
    s.part('lead', 3, 81)
    s.part('drums', 9, 0)
    pulse = [(i * .25, .25, 0 if i % 4 else 12) for i in range(16)]
    clank = {KICK: 'x.....x...x.....', SIDE: '....x.......x..x', CLAP: '....x.......x...', SHAKER: 'xoxoxoxoxoxoxoxo'}
    V = ['Am', 'Am', 'Dm', 'Em', 'F', 'G', 'Am', 'Am']
    C = ['F', 'G', 'Em', 'Am', 'F', 'G', 'E', 'E']
    bell_hook = 'E5:.75 A5:.75 E5:.5 C6:1 B5:1 | A5:4 | F5:.75 A5:.75 F5:.5 D6:1 C6:1 | B5:4 |'
    s.melody('bell', bell_hook, vel=80)
    bass(s, 'bass', ['Am', 'Am', 'Dm', 'Em'], pulse, vel=70)
    end_section(s, 4)
    for lead in ['A4:2 C5:1 B4:1 | A4:1 G4:1 E4:2 | F4:2 A4:1 G4:1 | E4:4 |'
                 'C5:2 D5:1 E5:1 | D5:1 C5:1 B4:2 | A4:1 B4:1 C5:1 E5:1 | A4:4',
                 'E5:2 D5:1 C5:1 | B4:1 A4:1 G4:2 | A4:2 C5:1 D5:1 | E5:4 |'
                 'F5:2 E5:1 D5:1 | E5:1 D5:1 B4:2 | C5:1 B4:1 A4:1 G4:1 | A4:4']:
        bass(s, 'bass', V, pulse)
        pad(s, 'pad', V, vel=40)
        drum_bars(s, 8, clank)
        s.melody('lead', lead, vel=84)
        end_section(s, 8)
        bass(s, 'bass', C, pulse)
        pad(s, 'pad', C, vel=56)
        drum_bars(s, 8, clank)
        s.note('drums', s.at(0), 1, CRASH, 96)
        s.melody('bell', bell_hook * 2, vel=92)
        s.melody('lead', 'r:8 | C5:2 B4:2 | A4:2 G4:2 | G#4:4 | B4:4', vel=80)
        end_section(s, 8)
    s.melody('bell', bell_hook, vel=70)
    bass(s, 'bass', ['Am', 'Am', 'Dm', 'Am'], pulse, vel=60)
    drum_bars(s, 2, {SHAKER: 'xoxoxoxoxoxoxoxo'})
    end_section(s, 4)
    return s


def shop4():
    """Punk on the radio: power chords, a racing bass, crashes everywhere.
    E, 172 BPM."""
    s = Song('Riot on Route 9', 172)
    s.part('gtr', 0, 29)            # overdriven guitar
    s.part('bass', 1, 33)
    s.part('lead', 2, 30)           # distortion guitar: the hook
    s.part('drums', 9, 0)
    punk = {KICK: 'x.x.....x.x.....', SNARE: '....x.......x...', HAT: 'x.x.x.x.x.x.x.x.'}
    roots = [(i * .5, .5, 0) for i in range(8)]
    V = ['E', 'A', 'E', 'B'] * 2
    C = ['A', 'B', 'E', 'C#m', 'A', 'B', 'E', 'E']
    hook = 'B4:.5 B4:.5 G#4:.5 E4:.5 F#4:1 E4:1 | A4:.5 A4:.5 F#4:.5 E4:.5 C#4:2 |'
    # count in, then the hook on its own
    drum_bars(s, 1, {SIDE: 'x...x...x...x...'}, vel=110)
    end_section(s, 1)
    strum(s, 'gtr', ['E', 'A', 'E', 'B'], vel=80)
    bass(s, 'bass', ['E', 'A', 'E', 'B'], roots)
    s.melody('lead', hook * 2, vel=96)
    drum_bars(s, 4, punk)
    s.note('drums', s.at(0), 1, CRASH, 110)
    end_section(s, 4)
    for _ in range(2):
        strum(s, 'gtr', V, step=1, vel=74)
        bass(s, 'bass', V, roots)
        drum_bars(s, 8, punk)
        s.melody('lead', 'r:4 | r:2 E4:.5 E4:.5 G#4:1 | r:4 | r:2 F#4:.5 F#4:.5 B4:1 |' * 2, vel=80)
        end_section(s, 8)
        strum(s, 'gtr', C, vel=82)
        bass(s, 'bass', C, roots)
        drum_bars(s, 8, {KICK: 'x.x.x.x.x.x.x.x.', SNARE: '....x.......x...', CRASH: 'x.......x.......'})
        s.melody('lead', 'C#5:1 B4:1 A4:1 B4:1 | D#5:2 B4:2 | E5:1 D#5:1 B4:1 G#4:1 | G#4:2 E4:2 |'
                         'C#5:1 B4:1 A4:1 B4:1 | D#5:2 F#5:2 | E5:2 B4:2 | E5:3 r:1', vel=100)
        fill(s, 7)
        end_section(s, 8)
    strum(s, 'gtr', ['E', 'A', 'E', 'B'], vel=86)
    bass(s, 'bass', ['E', 'A', 'E', 'B'], roots)
    s.melody('lead', hook * 2, vel=100)
    drum_bars(s, 3, punk)
    end_section(s, 4)
    strum(s, 'gtr', ['E'], step=4, vel=100)
    s.note('drums', s.at(0), 4, CRASH, 120)
    s.note('drums', s.at(0), 1, KICK, 120)
    end_section(s, 1)
    return s


def shop5():
    """Maddox and the Reapers, 1981: new romantic. Lush strings, a sax line,
    big gated toms, a piano. F sharp minor, 116 BPM."""
    s = Song('Maddox and the Reapers', 116)
    s.part('bass', 0, 38)
    s.part('pad', 1, 48)
    s.part('piano', 2, 0)
    s.part('sax', 3, 65)            # alto sax
    s.part('drums', 9, 0)
    big = {KICK: 'x.......x.x.....', SNARE: '....X.......X...', HAT: 'x.x.x.x.x.x.x.x.'}
    line = [(0, .75, 0), (.75, .75, 0), (1.5, .5, 12), (2, .75, 0), (2.75, .75, 7), (3.5, .5, 12)]
    V = ['F#m', 'D', 'A', 'E'] * 2
    C = ['Bm', 'D', 'E', 'E', 'Bm', 'D', 'F#m', 'F#m']
    # the strings swell, the toms announce him
    pad(s, 'pad', ['F#m', 'D', 'A', 'E'], vel=56)
    drum_bars(s, 1, {TOM_HI: 'x.x.x.x.........', TOM_MID: '........x.x.....', TOM_LO: '............xxxx'}, start=3, vel=110)
    end_section(s, 4)
    for sax, end in [
            ('C#5:1.5 B4:.5 A4:1 F#4:1 | A4:2 F#4:2 | E4:1.5 F#4:.5 A4:1 C#5:1 | B4:4 |'
             'C#5:1.5 B4:.5 A4:1 F#4:1 | D5:2 C#5:1 B4:1 | A4:1 B4:1 C#5:1 E5:1 | E5:4', 'C#5:4 | r:4'),
            ('F#5:1.5 E5:.5 C#5:1 A4:1 | D5:2 A4:2 | E5:1.5 D5:.5 C#5:1 E5:1 | B4:4 |'
             'F#5:1.5 E5:.5 C#5:1 A4:1 | F#5:2 E5:1 D5:1 | C#5:1 D5:1 E5:1 G#5:1 | A5:4', 'F#5:4 | r:4')]:
        bass(s, 'bass', V, line)
        pad(s, 'pad', V, vel=40)
        stabs(s, 'piano', V, [0, 1.5, 3], vel=52, octave=1, length=.6)
        drum_bars(s, 8, big)
        s.melody('sax', sax, vel=88)
        end_section(s, 8)
        bass(s, 'bass', C, line)
        pad(s, 'pad', C, vel=60)
        stabs(s, 'piano', C, [0, 1, 2, 3], vel=56, octave=1, length=.6)
        drum_bars(s, 8, big)
        s.note('drums', s.at(0), 1, CRASH, 100)
        s.melody('sax', 'D5:2 F#5:2 | A5:2 F#5:1 E5:1 | E5:1 F#5:1 G#5:1 B5:1 | B5:2 A5:1 G#5:1 |'
                        'D5:2 F#5:2 | A5:2 B5:1 A5:1 |' + end, vel=96)
        fill(s, 7)
        end_section(s, 8)
    pad(s, 'pad', ['F#m', 'D', 'E', 'F#m'], vel=50)
    s.melody('sax', 'C#5:2 B4:2 | A4:2 F#4:2 | G#4:2 B4:2 | F#4:4', vel=80)
    drum_bars(s, 2, big)
    end_section(s, 4)
    return s


SONGS = [('Downtown', downtown), ('Sewers', sewers), ('Factory', factory), ('Tower', tower),
         ('Shop1', shop1), ('Shop2', shop2), ('Shop3', shop3), ('Shop4', shop4), ('Shop5', shop5)]

if __name__ == '__main__':
    out = os.path.join(os.path.dirname(__file__), '..', '..', 'disk', 'rexrocket', 'music')
    for name, make in SONGS:
        song = make()
        write(song, os.path.join(out, name + '.mid'))
        secs = song.bar * song.beats * 60 / song.bpm
        print(f'{name}.mid: {song.title}, {song.bar} bars, {secs:.0f} s')
