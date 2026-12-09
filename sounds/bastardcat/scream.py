"""Screaming for food, the bowl already full: MRRRAAAOOOW.

Made by tools/build-sounds.py into build/sounds/bastardcat/scream.wav, which
goes in the package as Sounds/scream.wav. (Written by Bastard Cat's sound
maker; change it here, or by hand.)
"""

FILE = "scream"
LENGTH = 1.4
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -5

BELL = [(1.0, 1.0, 0.7), (2.0, 0.2, 0.4), (4.0, 0.3, 0.18), (6.8, 0.08, 0.07)]
GLASS = [(1.0, 1.0, 0.35), (2.32, 0.6, 0.22), (4.25, 0.4, 0.12), (6.63, 0.25, 0.07)]
PLUCK = [(1.0, 1.0, 0.3), (2.0, 0.5, 0.14), (3.0, 0.25, 0.08), (4.0, 0.12, 0.05)]
REED = [(1.0, 1.0, 4.0), (3.0, 0.45, 4.0), (5.0, 0.25, 4.0), (7.0, 0.12, 4.0)]
BRASS = [(1.0, 1.0, 3.0), (2.0, 0.7, 3.0), (3.0, 0.5, 3.0), (4.0, 0.3, 3.0), (5.0, 0.2, 3.0)]
WOOD = [(1.0, 1.0, 0.04), (2.7, 0.5, 0.02), (5.4, 0.2, 0.01)]
SQUARE = [(1.0, 1.0, 5.0), (3.0, 0.33, 5.0), (5.0, 0.2, 5.0), (7.0, 0.14, 5.0)]

PARTIALS = REED

NOTES = [
    {'note': 420, 'at': 0.0, 'length': 0.3, 'slide': 16, 'attack': 0.05, 'gain': 0.8, 'partials': REED},
    {'note': 640, 'at': 0.25, 'length': 0.75, 'slide': 3, 'vibrato': (7, 0.6), 'attack': 0.04, 'gain': 1.0, 'partials': REED},
    {'note': 700, 'at': 0.95, 'length': 0.4, 'slide': -22, 'vibrato': (8, 0.5), 'attack': 0.02, 'gain': 0.9, 'partials': REED},
    {'noise': True, 'at': 0.25, 'length': 1.0, 'attack': 0.05, 'bright': 0.5, 'low': 0.6, 'decay': 0.6, 'gain': 0.12, 'seed': 31},
]
