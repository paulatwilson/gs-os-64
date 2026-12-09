"""The plant going over: a thud, a pot cracking, soil everywhere.

Made by tools/build-sounds.py into build/sounds/bastardcat/crash.wav, which
goes in the package as Sounds/crash.wav. (Written by Bastard Cat's sound
maker; change it here, or by hand.)
"""

FILE = "crash"
LENGTH = 0.9
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -6

BELL = [(1.0, 1.0, 0.7), (2.0, 0.2, 0.4), (4.0, 0.3, 0.18), (6.8, 0.08, 0.07)]
GLASS = [(1.0, 1.0, 0.35), (2.32, 0.6, 0.22), (4.25, 0.4, 0.12), (6.63, 0.25, 0.07)]
PLUCK = [(1.0, 1.0, 0.3), (2.0, 0.5, 0.14), (3.0, 0.25, 0.08), (4.0, 0.12, 0.05)]
REED = [(1.0, 1.0, 4.0), (3.0, 0.45, 4.0), (5.0, 0.25, 4.0), (7.0, 0.12, 4.0)]
BRASS = [(1.0, 1.0, 3.0), (2.0, 0.7, 3.0), (3.0, 0.5, 3.0), (4.0, 0.3, 3.0), (5.0, 0.2, 3.0)]
WOOD = [(1.0, 1.0, 0.04), (2.7, 0.5, 0.02), (5.4, 0.2, 0.01)]
SQUARE = [(1.0, 1.0, 5.0), (3.0, 0.33, 5.0), (5.0, 0.2, 5.0), (7.0, 0.14, 5.0)]

PARTIALS = BELL

NOTES = [
    {'noise': True, 'at': 0.0, 'length': 0.3, 'bright': 0.25, 'low': 0.0, 'decay': 0.08, 'gain': 1.0, 'seed': 3},
    {'note': 90, 'at': 0.0, 'length': 0.25, 'gain': 0.9, 'partials': WOOD, 'slide': -12},
    {'note': 900, 'at': 0.02, 'gain': 0.6, 'partials': WOOD},
    {'note': 1300, 'at': 0.06, 'gain': 0.5, 'partials': WOOD},
    {'noise': True, 'at': 0.08, 'length': 0.6, 'bright': 0.55, 'low': 0.4, 'decay': 0.25, 'gain': 0.35, 'seed': 4, 'pan': 0.3},
]
