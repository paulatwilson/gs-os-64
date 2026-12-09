#!/usr/bin/env python3
"""Bastard Cat's music: six songs, written here as code and saved as
standard MIDI files in disk/bastardcat/music/, played by Music Shop.
Uses Rex Rocket's small MIDI writer and building blocks
(tools/rexrocket/music.py). Run from the top of the tree:

    python3 tools/bastardcat/music.py

  Theme    the title: "Bad Kitty", slinky crime-jazz in E minor
  Day      the house by day: "Tiptoe", pizzicato sneaking
  Evening  telly time: "Sofa Noir", a lounge on the sofa
  Night    4 a.m.: "Witching Hour", a music box and strings
  Turf     an intruder at the window: "Turf War", fast punk
  Results  the day is done: "Absolute Bastard", a big band strut

All our own tunes. Each loops as a whole."""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '../rexrocket'))
from music import (Song, write, pad, bass, arp, stabs, strum, drum_bars, fill, end_section,
                   KICK, SIDE, SNARE, CLAP, HAT, HAT_OPEN, RIDE, CRASH, SHAKER, TOM_LO, TOM_MID, TOM_HI)

# General MIDI programs
AC_BASS, FINGER_BASS, PICK_BASS = 32, 33, 34
ALTO_SAX, TENOR_SAX, MUTED_TPT, TRUMPET, TROMBONE, BRASS = 65, 66, 59, 56, 57, 61
PIANO, EPIANO, VIBES, MUSIC_BOX, CELESTA = 0, 4, 11, 10, 8
STRINGS, PIZZ, CLARINET, FLUTE, BASSOON = 48, 45, 71, 73, 70
OVERDRIVE, DISTORTION, ORGAN = 29, 30, 16

WALK = [(0, 1, 0), (1, 1, 'third'), (2, 1, 7), (3, 1, 6)]          # a walking bass, the last note leaning in
SWING = {RIDE: 'x..x.xx..x.xx..x', KICK: 'x.......x.......', SIDE: '....x.......x...', HAT: '....x.......x...'}


def bad_kitty():
    """The title. Crime jazz: a creeping bass, brushes, a sax that knows what it did."""
    s = Song('Bad Kitty', 116)
    s.part('bass', 0, AC_BASS)
    s.part('sax', 1, TENOR_SAX)
    s.part('horns', 2, MUTED_TPT)
    s.part('vibes', 3, VIBES)
    s.part('piano', 4, PIANO)
    s.part('drums', 9, 0)
    creep = [(0, .75, 0), (.75, .25, 0), (1, 1, 3), (2, .75, 5), (2.75, .25, 6), (3, 1, 7)]
    # intro: the bass alone, tiptoeing, then a finger click
    bass(s, 'bass', ['Em', 'Em', 'Em', 'Em'], creep, vel=92)
    drum_bars(s, 2, {SIDE: '....x.......x...'}, start=2, vel=70)
    s.note('horns', s.at(3, 2), 1.5, 71, 90)
    s.note('horns', s.at(3, 2), 1.5, 74, 80)
    end_section(s, 4)
    # the groove
    ch = ['Em', 'Em', 'C7', 'B7'] * 2
    bass(s, 'bass', ch, creep)
    drum_bars(s, 8, SWING, vel=80)
    stabs(s, 'piano', ch, [1.5, 3.5], vel=60, octave=1, length=.25)
    s.note('drums', s.at(0), 1, CRASH, 90)
    end_section(s, 8)
    # the tune: the sax, sly
    ch = ['Em', 'Em', 'Am', 'Am', 'C7', 'B7', 'Em', 'B7']
    bass(s, 'bass', ch, WALK)
    drum_bars(s, 8, SWING, vel=80)
    stabs(s, 'piano', ch, [1.5, 3.5], vel=56, octave=1, length=.25)
    s.melody('sax', 'E4:.75 G4:.25 B4:1 A#4:.5 B4:1.5 | r:1 E5:.5 D5:.5 B4:1 G4:1 |'
                    'A4:.75 C5:.25 E5:1 D#5:.5 E5:1.5 | r:1 G5:.5 F#5:.5 E5:1 C5:1 |'
                    'C5:1 E5:1 G5:1 Bb5:1 | B5:1.5 A5:.5 F#5:1 D#5:1 | E5:3 r:1 | r:2 B4:.5 D#5:.5 F#5:1', vel=98)
    for b in (1, 3, 5):
        s.note('horns', s.at(b, 3), .5, 76, 92)
    fill(s, 7, 'snare')
    end_section(s, 8)
    # the bridge: the horns shout, the vibes glint
    ch = ['Am', 'Am', 'Em', 'Em', 'F', 'F', 'B7', 'B7']
    bass(s, 'bass', ch, WALK, vel=100)
    drum_bars(s, 8, {RIDE: 'x.x.x.x.x.x.x.x.', KICK: 'x...x...x...x...', SNARE: '....x.......x...'}, vel=86)
    stabs(s, 'horns', ch, [0, 2.5], vel=96, octave=1, length=.4)
    arp(s, 'vibes', ch, [0, 1, 2, 3, 2, 1, 2, 3], step=.5, vel=50, octave=2)
    s.note('drums', s.at(0), 1, CRASH, 100)
    fill(s, 7)
    end_section(s, 8)
    # the tune again, a little dirtier, then the bass alone to loop back
    ch = ['Em', 'Em', 'Am', 'Am', 'C7', 'B7', 'Em', 'Em']
    bass(s, 'bass', ch, WALK)
    drum_bars(s, 8, SWING, vel=84)
    stabs(s, 'piano', ch, [1.5, 3.5], vel=56, octave=1, length=.25)
    s.melody('sax', 'E5:.75 G5:.25 B5:1 A#5:.5 B5:1.5 | r:1 E5:.5 D5:.5 B4:1 G4:1 |'
                    'A4:.75 C5:.25 E5:1 D#5:.5 E5:1.5 | r:1 G5:.5 F#5:.5 E5:1 C5:1 |'
                    'C5:1 E5:1 G5:1 Bb5:1 | B5:1 C6:.5 B5:.5 A5:1 F#5:1 | E5:4 | r:4', vel=100)
    s.note('horns', s.at(6), 2, 64, 90)
    s.note('horns', s.at(6), 2, 71, 90)
    s.note('horns', s.at(6), 2, 75, 90)
    end_section(s, 8)
    return s


def tiptoe():
    """The house by day: pizzicato sneaking, a clarinet up to no good. Quiet, so the effects carry."""
    s = Song('Tiptoe', 104)
    s.part('bass', 0, PIZZ)
    s.part('lead', 1, CLARINET)
    s.part('vibes', 2, VIBES)
    s.part('low', 3, BASSOON)
    s.part('drums', 9, 0)
    step = [(0, .5, 0), (1, .5, 7), (2, .5, 0), (3, .5, 7)]
    brush = {SIDE: '....x.......x...', SHAKER: 'x.x.x.x.x.x.x.x.'}
    for rep in range(2):
        ch = ['Dm', 'Dm', 'A7', 'Dm', 'Gm', 'Dm', 'E7', 'A7']
        bass(s, 'bass', ch, step, vel=80, octave=1)
        drum_bars(s, 8, brush, vel=60)
        if rep == 0:
            s.melody('lead', 'D5:.5 r:.5 F5:.5 r:.5 A5:1 G#5:1 | A5:.5 r:.5 F5:.5 r:.5 D5:2 |'
                             'E5:.5 r:.5 G5:.5 r:.5 C#5:1 E5:1 | D5:3 r:1 |'
                             'Bb4:.5 r:.5 D5:.5 r:.5 G5:1 F5:1 | F5:.5 r:.5 D5:.5 r:.5 A4:2 |'
                             'G#4:1 B4:1 D5:1 F5:1 | E5:2 C#5:2', vel=78)
        else:
            s.melody('low', 'D3:1 r:1 A2:1 r:1 | D3:1 F3:1 A3:2 | C#3:1 r:1 E3:1 r:1 | D3:4 |'
                            'G2:1 r:1 Bb2:1 r:1 | D3:1 F3:1 A3:2 | E3:2 G#3:2 | A3:2 C#3:2', vel=74)
            s.melody('vibes', 'r:2 A5:.5 r:1.5 | r:2 D6:.5 r:1.5 | r:2 E6:.5 r:1.5 | r:2 F6:.5 r:1.5 |'
                              'r:2 G5:.5 r:1.5 | r:2 A5:.5 r:1.5 | r:2 B5:.5 r:1.5 | r:2 C#6:.5 r:1.5', vel=60)
        end_section(s, 8)
    # tiptoe down, very quiet, then round
    ch = ['Gm', 'Dm', 'Gm', 'A7']
    bass(s, 'bass', ch, [(0, .5, 0), (2, .5, 0)], vel=70, octave=1)
    s.melody('lead', 'G4:2 Bb4:2 | A4:4 | G4:2 Bb4:1 D5:1 | C#5:4', vel=64)
    end_section(s, 4)
    return s


def sofa_noir():
    """Evening on the sofa: lounge chords, a flute, the telly on in the next room."""
    s = Song('Sofa Noir', 84)
    s.part('bass', 0, FINGER_BASS)
    s.part('keys', 1, EPIANO)
    s.part('lead', 2, FLUTE)
    s.part('pad', 3, STRINGS)
    s.part('drums', 9, 0)
    beat = {KICK: 'x......x..x.....', SIDE: '....x.......x...', HAT: 'x.x.x.x.x.x.x.x.'}
    ch = ['Fmaj7', 'Em7', 'Dm7', 'Cmaj7'] * 2
    for rep in range(2):
        bass(s, 'bass', ch, [(0, 1.5, 0), (1.5, .5, 7), (2, 1, 12), (3.5, .5, 7)], vel=86)
        stabs(s, 'keys', ch, [0, 1.5, 2.5], vel=58, octave=1, length=.9)
        drum_bars(s, 8, beat, vel=64)
        if rep:
            pad(s, 'pad', ch, vel=40)
            s.melody('lead', 'A5:1.5 G5:.5 E5:2 | G5:1.5 F5:.5 D5:2 | F5:1 E5:1 C5:1 A4:1 | B4:3 r:1 |'
                             'A5:1.5 G5:.5 E5:2 | B5:1.5 A5:.5 G5:2 | F5:1 E5:1 D5:1 C5:1 | C5:4', vel=82)
        end_section(s, 8)
    return s


def witching_hour():
    """4 a.m.: a music box over slow strings, everything asleep but you."""
    s = Song('Witching Hour', 66, 3)
    s.part('box', 0, MUSIC_BOX)
    s.part('pad', 1, STRINGS)
    s.part('bass', 2, PIZZ)
    ch = ['Am', 'Am', 'F', 'E', 'Am', 'Dm', 'E', 'E']
    for rep in range(2):
        pad(s, 'pad', ch, vel=38, octave=0, beats_each=3)
        bass(s, 'bass', ch, [(0, 1, 0)], vel=60, octave=1)
        s.melody('box', 'E6:1 A5:1 C6:1 | B5:2 A5:1 | C6:1 A5:1 F5:1 | G#5:3 |'
                        'E6:1 A5:1 C6:1 | D6:2 F6:1 | E6:1 D6:1 B5:1 | G#5:3', octave=-rep, vel=70)
        end_section(s, 8)
    return s


def turf_war():
    """An intruder: fast punk. Guitars, shouting drums, no plan."""
    s = Song('Turf War', 178)
    s.part('gtr', 0, DISTORTION)
    s.part('gtr2', 1, OVERDRIVE)
    s.part('bass', 2, PICK_BASS)
    s.part('drums', 9, 0)
    punk = {KICK: 'x.x.x.x.x.x.x.x.', SNARE: '..x...x...x...x.', HAT: 'xxxxxxxxxxxxxxxx'}
    eighths = [(i * .5, .5, 0) for i in range(8)]
    # count in
    for i in range(4):
        s.note('drums', s.at(0, i), .25, SIDE, 110)
    end_section(s, 1)
    for rep in range(2):
        ch = ['E5', 'E5', 'G5', 'A5', 'E5', 'E5', 'C5', 'B5']
        strum(s, 'gtr', ch, step=.5, vel=96, octave=0)
        bass(s, 'bass', [c[:-1] for c in ch], eighths, vel=104)
        drum_bars(s, 8, punk, vel=104)
        s.note('drums', s.at(0), 1, CRASH, 120)
        if rep:
            s.melody('gtr2', 'B5:1 B5:.5 A5:.5 G5:1 E5:1 | G5:1 A5:1 B5:2 | D6:1 B5:1 G5:1 B5:1 | A5:4 |'
                             'B5:1 B5:.5 A5:.5 G5:1 E5:1 | G5:1 A5:1 B5:1 D6:1 | E6:2 D6:1 C6:1 | B5:2 D#6:2', vel=100)
        fill(s, 7)
        end_section(s, 8)
    # the breakdown: stops, then everyone in
    ch = ['A5', 'A5', 'C5', 'B5']
    stabs(s, 'gtr', [c[:-1] for c in ch], [0, 1.5, 3], vel=110, octave=0, length=.4)
    bass(s, 'bass', [c[:-1] for c in ch], [(0, .4, 0), (1.5, .4, 0), (3, .4, 0)], vel=110)
    drum_bars(s, 4, {KICK: 'x.....x.....x...', CRASH: 'x.....x.....x...', SNARE: '............xxxx'}, vel=110)
    end_section(s, 4)
    return s


def absolute_bastard():
    """The results: a big band strut. You did this. Be proud."""
    s = Song('Absolute Bastard', 124)
    s.part('bass', 0, AC_BASS)
    s.part('brass', 1, BRASS)
    s.part('sax', 2, ALTO_SAX)
    s.part('piano', 3, PIANO)
    s.part('drums', 9, 0)
    ch = ['E7', 'E7', 'A7', 'A7', 'E7', 'C7', 'B7', 'B7']
    for rep in range(2):
        bass(s, 'bass', ch, WALK, vel=100)
        drum_bars(s, 8, {RIDE: 'x..x.xx..x.xx..x', KICK: 'x.......x.......', SNARE: '....x.......x...'}, vel=90)
        stabs(s, 'brass', ch, [0, 1.5], vel=104, octave=1, length=.35)
        stabs(s, 'piano', ch, [2.5, 3.5], vel=60, octave=1, length=.2)
        s.melody('sax', 'B4:.5 D5:.5 E5:1 G5:1 E5:1 | D5:.5 E5:.5 D5:.5 B4:.5 G4:2 |'
                        'C#5:.5 E5:.5 G5:1 A5:1 G5:1 | E5:4 | B4:.5 D5:.5 E5:1 G5:1 B5:1 |'
                        'Bb5:1 G5:1 E5:1 C5:1 | B4:1 D#5:1 F#5:1 A5:1 | B5:4', octave=rep, vel=100)
        s.note('drums', s.at(0), 1, CRASH, 110)
        fill(s, 7)
        end_section(s, 8)
    return s


SONGS = [('Theme', bad_kitty), ('Day', tiptoe), ('Evening', sofa_noir), ('Night', witching_hour),
         ('Turf', turf_war), ('Results', absolute_bastard)]

if __name__ == '__main__':
    out = os.path.join(HERE, '..', '..', 'disk', 'bastardcat', 'music')
    os.makedirs(out, exist_ok=True)
    for name, make in SONGS:
        song = make()
        write(song, os.path.join(out, name + '.mid'))
        secs = song.bar * song.beats * 60 / song.bpm
        print(f'{name}.mid: {song.title}, {song.bar} bars, {secs:.0f} s')
