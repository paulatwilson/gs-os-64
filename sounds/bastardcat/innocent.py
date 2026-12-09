"""Looking innocent: a harp twinkle, all the way up to heaven.

Made by tools/build-sounds.py into build/sounds/bastardcat/innocent.wav, which
goes in the package as Sounds/innocent.wav. (Written by Bastard Cat's sound
maker; change it here, or by hand.)
"""

FILE = "innocent"
LENGTH = 0.9
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -12

BELL = [(1.0, 1.0, 0.7), (2.0, 0.2, 0.4), (4.0, 0.3, 0.18), (6.8, 0.08, 0.07)]
GLASS = [(1.0, 1.0, 0.35), (2.32, 0.6, 0.22), (4.25, 0.4, 0.12), (6.63, 0.25, 0.07)]
PLUCK = [(1.0, 1.0, 0.3), (2.0, 0.5, 0.14), (3.0, 0.25, 0.08), (4.0, 0.12, 0.05)]
REED = [(1.0, 1.0, 4.0), (3.0, 0.45, 4.0), (5.0, 0.25, 4.0), (7.0, 0.12, 4.0)]
BRASS = [(1.0, 1.0, 3.0), (2.0, 0.7, 3.0), (3.0, 0.5, 3.0), (4.0, 0.3, 3.0), (5.0, 0.2, 3.0)]
WOOD = [(1.0, 1.0, 0.04), (2.7, 0.5, 0.02), (5.4, 0.2, 0.01)]
SQUARE = [(1.0, 1.0, 5.0), (3.0, 0.33, 5.0), (5.0, 0.2, 5.0), (7.0, 0.14, 5.0)]

PARTIALS = BELL

NOTES = [
    {'note': 'C6', 'at': 0.0, 'gain': 0.7, 'pan': -0.5, 'partials': BELL},
    {'note': 'E6', 'at': 0.05, 'gain': 0.7, 'pan': -0.35, 'partials': BELL},
    {'note': 'G6', 'at': 0.1, 'gain': 0.7, 'pan': -0.2, 'partials': BELL},
    {'note': 'B6', 'at': 0.15000000000000002, 'gain': 0.7, 'pan': -0.050000000000000044, 'partials': BELL},
    {'note': 'D7', 'at': 0.2, 'gain': 0.7, 'pan': 0.09999999999999998, 'partials': BELL},
    {'note': 'G7', 'at': 0.25, 'gain': 0.7, 'pan': 0.25, 'partials': BELL},
]
