"""An intruder: a stab of alarm, dun-DUN.

Made by tools/build-sounds.py into build/sounds/bastardcat/alert.wav, which
goes in the package as Sounds/alert.wav. (Written by Bastard Cat's sound
maker; change it here, or by hand.)
"""

FILE = "alert"
LENGTH = 0.8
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
    {'note': 'A3', 'at': 0.0, 'length': 0.14, 'gain': 0.8, 'partials': BRASS},
    {'note': 'E4', 'at': 0.0, 'length': 0.14, 'gain': 0.6, 'partials': BRASS},
    {'note': 'A#3', 'at': 0.2, 'length': 0.45, 'gain': 0.9, 'partials': BRASS, 'vibrato': (7, 0.3)},
    {'note': 'F4', 'at': 0.2, 'length': 0.45, 'gain': 0.7, 'partials': BRASS, 'vibrato': (7, 0.3)},
    {'noise': True, 'at': 0.2, 'length': 0.3, 'bright': 0.9, 'low': 0.7, 'decay': 0.2, 'gain': 0.3, 'seed': 80},
]
