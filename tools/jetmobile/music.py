#!/usr/bin/env python3
"""Jetmobile's music: the title theme, written over the opening broadcast.

Writes standard MIDI files into disk/jetmobile/music/, played by Music Shop on
its own chip (docs/music-shop-spec.md, "Songs"). Uses Rex Rocket's small MIDI
writer and building blocks (tools/rexrocket/music.py), so there's one writer.
Run from the top of the tree:

    python3 tools/jetmobile/music.py

80s chiptune: an octave-pumping bass, a square-wave lead, a thin arpeggio,
gated drums with handclaps, and an orchestra hit when the logo lands. The
song's sections line up with the opening (docs/jetmobile-spec.md, "The opening"):

    bars  0-3   the TV warms up: the bass pulse alone, getting louder
    bars  4-11  the narration: bass, arpeggio and drums, no tune
    bars 12-19  the tune, over shots of the Jetmobile
    bars 20-27  the tune, higher, with a harmony
    bars 28-31  the logo lands: a hit, the last note held, a final hit

The title screen loops bars 12-27.
"""
import os, sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'rexrocket'))
from music import (Song, write, bass, arp, pad, stabs, drum_bars, fill, end_section,
                   KICK, SNARE, CLAP, HAT, HAT_OPEN, CRASH, TOM_HI, TOM_MID, TOM_LO)

BPM = 140
ORCH_HIT = 55

PUMP = [(k * .25, .25, 0 if k % 2 == 0 else 12) for k in range(16)]
UP = [0, 1, 2, 3, 4, 3, 2, 1]
GROOVE = {KICK: 'x...x...x...x...', SNARE: '....X.......X...', HAT: 'x.x.x.x.x.x.x.x.'}
CLAPS = {**GROOVE, CLAP: '....x.......x...'}
DRIVE = {KICK: 'x...x...x...x.x.', SNARE: '....X.......X...', CLAP: '....x.......x..o', HAT: 'xoxoxoxoxoxoxoxo', HAT_OPEN: '..............x.'}

VERSE = ['Am', 'F', 'G', 'Em', 'Am', 'F', 'G', 'E']
CHORUS = ['F', 'G', 'Am', 'Am', 'F', 'G', 'E', 'E']

TUNE = ('E5:1 A5:.5 B5:.5 C6:1 B5:.5 A5:.5 | C6:1.5 A5:.5 F5:1 A5:1 |'
        'B5:1 D6:.5 C6:.5 B5:1 G5:1 | E5:2 G5:1 B5:1 |'
        'A5:1 C6:.5 E6:.5 D6:1 C6:.5 B5:.5 | C6:1 A5:1 F6:1 E6:1 |'
        'D6:1 B5:1 G5:1 B5:.5 D6:.5 | E6:2 G#5:1 B5:1')
HIGH = ('C6:.5 F6:1 E6:.5 F6:1 A6:1 | G6:1.5 F6:.5 E6:1 D6:1 |'
        'E6:1 C6:1 A5:1 C6:.5 E6:.5 | A6:3 G6:.5 E6:.5 |'
        'F6:1 E6:.5 C6:.5 A5:1 C6:1 | D6:1 G6:1 F6:1 D6:1 |'
        'E6:1 G#6:1 B6:1 G#6:1 | E6:4')
HARMONY = ('A5:.5 C6:1 C6:.5 C6:1 F6:1 | D6:1.5 D6:.5 C6:1 B5:1 |'
           'C6:1 A5:1 E5:1 A5:.5 C6:.5 | E6:3 D6:.5 C6:.5 |'
           'C6:1 C6:.5 A5:.5 F5:1 A5:1 | B5:1 D6:1 D6:1 B5:1 |'
           'B5:1 E6:1 G#6:1 E6:1 | B5:4')


def theme():
    s = Song('Jetmobile', BPM)
    s.part('lead', 0, 80)           # square lead
    s.part('arp', 1, 80)
    s.part('bass', 2, 38)           # synth bass
    s.part('harmony', 3, 81)        # saw lead, quiet
    s.part('hit', 4, ORCH_HIT)
    s.part('drums', 9, 0)

    # 0-3: the TV warms up. The bass alone, getting louder; hats come in; a snare roll.
    s.markers.append((s.at(0), 'intro'))
    for i, v in enumerate((52, 64, 78, 92)):
        bass(s, 'bass', ['Am'], [(b + 0, l, iv) for b, l, iv in PUMP], vel=v)
        s.bar += 1
    s.bar -= 4
    drum_bars(s, 2, {HAT: 'x.x.x.x.x.x.x.x.'}, start=2, vel=70)
    fill(s, 3, kind='snare')
    end_section(s, 4)

    # 4-11: the narration. No tune: room for the words.
    s.markers.append((s.at(0), 'narration'))
    s.note('drums', s.at(0), 1, CRASH, 100)
    bass(s, 'bass', VERSE, PUMP)
    arp(s, 'arp', VERSE, UP, vel=54)
    drum_bars(s, 4, GROOVE, vel=92)
    drum_bars(s, 4, CLAPS, start=4, vel=92)
    fill(s, 7, kind='toms')
    end_section(s, 8)

    # 12-19: the tune.
    s.markers.append((s.at(0), 'theme'))
    s.note('drums', s.at(0), 1, CRASH, 110)
    bass(s, 'bass', VERSE, PUMP)
    arp(s, 'arp', VERSE, UP, vel=48)
    drum_bars(s, 8, CLAPS)
    s.melody('lead', TUNE, vel=100)
    fill(s, 7, kind='snare')
    s.drums(7, {CLAP: '........x.x.xxxx'}, vel=96)
    end_section(s, 8)

    # 20-27: higher, with a harmony, the drums driving.
    s.markers.append((s.at(0), 'chorus'))
    s.note('drums', s.at(0), 1, CRASH, 110)
    bass(s, 'bass', CHORUS, PUMP)
    arp(s, 'arp', CHORUS, UP, vel=48)
    drum_bars(s, 8, DRIVE)
    s.melody('lead', HIGH, vel=104)
    s.melody('harmony', HARMONY, vel=62)
    fill(s, 7, kind='toms')
    end_section(s, 8)

    # 28-31: the logo lands.
    s.markers.append((s.at(0), 'logo'))
    stabs(s, 'hit', ['Am'], [0], vel=120, octave=1, length=1.5)
    s.note('drums', s.at(0), 2, CRASH, 127)
    s.note('drums', s.at(0), .25, KICK, 127)
    s.melody('lead', 'E6:.5 r:.5 E6:.5 G6:.5 A6:2 | A6:4 | A6:4', vel=110)
    bass(s, 'bass', ['Am', 'Am', 'Am'], PUMP, vel=88)
    arp(s, 'arp', ['Am', 'F', 'Am'], UP, vel=44)
    drum_bars(s, 2, CLAPS, start=1)
    s.note('drums', s.at(0), .25, CLAP, 120)
    stabs(s, 'hit', ['Am'], [0], vel=127, octave=1, length=2)
    s.note('drums', s.at(3), 2, CRASH, 127)
    s.note('drums', s.at(3), .25, KICK, 127)
    s.note('bass', s.at(3), 1, 33, 110)
    end_section(s, 4)
    return s


SONGS = [('Theme', theme)]

if __name__ == '__main__':
    out = os.path.join(os.path.dirname(__file__), '..', '..', 'disk', 'jetmobile', 'music')
    os.makedirs(out, exist_ok=True)
    for name, make in SONGS:
        song = make()
        write(song, os.path.join(out, name + '.mid'))
        secs = song.bar * song.beats * 60 / song.bpm
        print(f'{name}.mid: {song.title}, {song.bar} bars, {secs:.0f} s')
