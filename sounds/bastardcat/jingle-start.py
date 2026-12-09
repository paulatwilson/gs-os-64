"""A day begins: a sneaky bass creeping up, and a sly brass chord.

Made by tools/build-sounds.py into build/sounds/bastardcat/jingle-start.wav, which
goes in the package as Sounds/jingle-start.wav. (Written by Bastard Cat's sound
maker; change it here, or by hand.)
"""

FILE = "jingle-start"
LENGTH = 2.0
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

PARTIALS = BELL

NOTES = [
    {'note': 'E2', 'at': 0.0, 'gain': 0.9, 'partials': PLUCK},
    {'note': 'G2', 'at': 0.22, 'gain': 0.9, 'partials': PLUCK},
    {'note': 'A2', 'at': 0.44, 'gain': 0.9, 'partials': PLUCK},
    {'note': 'A#2', 'at': 0.66, 'gain': 0.9, 'partials': PLUCK},
    {'note': 'B2', 'at': 0.88, 'gain': 0.9, 'partials': PLUCK},
    {'note': 'E4', 'at': 1.1, 'length': 0.6, 'gain': 0.5, 'partials': BRASS, 'vibrato': (5, 0.15)},
    {'note': 'G4', 'at': 1.1, 'length': 0.6, 'gain': 0.5, 'partials': BRASS, 'vibrato': (5, 0.15)},
    {'note': 'B4', 'at': 1.1, 'length': 0.6, 'gain': 0.5, 'partials': BRASS, 'vibrato': (5, 0.15)},
    {'note': 'D5', 'at': 1.1, 'length': 0.6, 'gain': 0.5, 'partials': BRASS, 'vibrato': (5, 0.15)},
    {'note': 'E2', 'at': 1.1, 'gain': 0.9, 'partials': PLUCK},
    {'noise': True, 'at': 1.1, 'length': 0.8, 'bright': 0.9, 'low': 0.8, 'decay': 0.4, 'gain': 0.25, 'seed': 110},
]
