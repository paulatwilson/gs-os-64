"""Caught: a sad trombone, down and down, with a wobble on the end.

Made by tools/build-sounds.py into build/sounds/bastardcat/caught.wav, which
goes in the package as Sounds/caught.wav. (Written by Bastard Cat's sound
maker; change it here, or by hand.)
"""

FILE = "caught"
LENGTH = 1.6
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -7

BELL = [(1.0, 1.0, 0.7), (2.0, 0.2, 0.4), (4.0, 0.3, 0.18), (6.8, 0.08, 0.07)]
GLASS = [(1.0, 1.0, 0.35), (2.32, 0.6, 0.22), (4.25, 0.4, 0.12), (6.63, 0.25, 0.07)]
PLUCK = [(1.0, 1.0, 0.3), (2.0, 0.5, 0.14), (3.0, 0.25, 0.08), (4.0, 0.12, 0.05)]
REED = [(1.0, 1.0, 4.0), (3.0, 0.45, 4.0), (5.0, 0.25, 4.0), (7.0, 0.12, 4.0)]
BRASS = [(1.0, 1.0, 3.0), (2.0, 0.7, 3.0), (3.0, 0.5, 3.0), (4.0, 0.3, 3.0), (5.0, 0.2, 3.0)]
WOOD = [(1.0, 1.0, 0.04), (2.7, 0.5, 0.02), (5.4, 0.2, 0.01)]
SQUARE = [(1.0, 1.0, 5.0), (3.0, 0.33, 5.0), (5.0, 0.2, 5.0), (7.0, 0.14, 5.0)]

PARTIALS = BRASS

NOTES = [
    {'note': 'E4', 'at': 0.0, 'length': 0.28, 'attack': 0.03, 'gain': 0.8, 'partials': BRASS},
    {'note': 'D#4', 'at': 0.3, 'length': 0.28, 'attack': 0.03, 'gain': 0.8, 'partials': BRASS},
    {'note': 'D4', 'at': 0.6, 'length': 0.28, 'attack': 0.03, 'gain': 0.8, 'partials': BRASS},
    {'note': 'C#4', 'at': 0.9, 'length': 0.65, 'attack': 0.03, 'vibrato': (6, 0.5), 'gain': 0.9, 'partials': BRASS},
    {'note': 'C#2', 'at': 0.9, 'length': 0.65, 'attack': 0.03, 'gain': 0.5, 'partials': BRASS},
]
