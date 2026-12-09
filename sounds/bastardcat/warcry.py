"""The war cry: a low yowl winding up into a horrible little shriek.

Made by tools/build-sounds.py into build/sounds/bastardcat/warcry.wav, which
goes in the package as Sounds/warcry.wav. (Written by Bastard Cat's sound
maker; change it here, or by hand.)
"""

FILE = "warcry"
LENGTH = 1.6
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
    {'note': 180, 'at': 0.0, 'length': 0.7, 'slide': 6, 'vibrato': (11, 0.8), 'attack': 0.1, 'gain': 0.8, 'partials': REED},
    {'note': 300, 'at': 0.6, 'length': 0.6, 'slide': 18, 'vibrato': (9, 1.0), 'attack': 0.05, 'gain': 1.0, 'partials': REED},
    {'note': 900, 'at': 1.15, 'length': 0.4, 'slide': -10, 'vibrato': (12, 1.2), 'gain': 0.8, 'partials': REED},
    {'noise': True, 'at': 0.0, 'length': 1.5, 'attack': 0.2, 'bright': 0.5, 'low': 0.3, 'decay': 1.2, 'gain': 0.2, 'seed': 50},
]
