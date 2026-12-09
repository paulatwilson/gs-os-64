"""A cat sitting on a keyboard: gggggggggggggg.

Made by tools/build-sounds.py into build/sounds/bastardcat/laptop.wav, which
goes in the package as Sounds/laptop.wav. (Written by Bastard Cat's sound
maker; change it here, or by hand.)
"""

FILE = "laptop"
LENGTH = 0.6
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

PARTIALS = WOOD

NOTES = [
    {'note': 2100, 'at': 0.0, 'gain': 0.4, 'partials': WOOD, 'pan': 0.18},
    {'note': 2100, 'at': 0.03, 'gain': 0.4, 'partials': WOOD, 'pan': 0.28},
    {'note': 2100, 'at': 0.06, 'gain': 0.4, 'partials': WOOD, 'pan': 0.09},
    {'note': 2100, 'at': 0.09, 'gain': 0.4, 'partials': WOOD, 'pan': -0.14},
    {'note': 1800, 'at': 0.12, 'gain': 0.4, 'partials': WOOD, 'pan': 0.29},
    {'note': 2500, 'at': 0.15, 'gain': 0.4, 'partials': WOOD, 'pan': 0.28},
    {'note': 1800, 'at': 0.18, 'gain': 0.4, 'partials': WOOD, 'pan': 0.07},
    {'note': 2500, 'at': 0.21, 'gain': 0.4, 'partials': WOOD, 'pan': -0.0},
    {'note': 2100, 'at': 0.24, 'gain': 0.4, 'partials': WOOD, 'pan': 0.23},
    {'note': 2100, 'at': 0.27, 'gain': 0.4, 'partials': WOOD, 'pan': 0.11},
    {'note': 1800, 'at': 0.3, 'gain': 0.4, 'partials': WOOD, 'pan': -0.38},
    {'note': 2100, 'at': 0.33, 'gain': 0.4, 'partials': WOOD, 'pan': -0.34},
    {'note': 2100, 'at': 0.36, 'gain': 0.4, 'partials': WOOD, 'pan': -0.35},
    {'note': 2100, 'at': 0.39, 'gain': 0.4, 'partials': WOOD, 'pan': -0.08},
    {'note': 2500, 'at': 0.42, 'gain': 0.4, 'partials': WOOD, 'pan': -0.42},
    {'note': 2500, 'at': 0.45, 'gain': 0.4, 'partials': WOOD, 'pan': 0.07},
    {'note': 2100, 'at': 0.48, 'gain': 0.4, 'partials': WOOD, 'pan': -0.16},
    {'note': 2100, 'at': 0.51, 'gain': 0.4, 'partials': WOOD, 'pan': 0.09},
]
