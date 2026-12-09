"""Glass, smashing on the floor: a crack, then shards tinkling everywhere.

Made by tools/build-sounds.py into build/sounds/bastardcat/smash.wav, which
goes in the package as Sounds/smash.wav. (Written by Bastard Cat's sound
maker; change it here, or by hand.)
"""

FILE = "smash"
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
    {'noise': True, 'at': 0.0, 'length': 0.25, 'bright': 0.95, 'bright_to': 0.6, 'low': 0.5, 'decay': 0.07, 'gain': 1.0, 'seed': 1},
    {'noise': True, 'at': 0.0, 'length': 0.06, 'bright': 0.5, 'low': 0.1, 'decay': 0.02, 'gain': 0.8, 'seed': 2},
    {'note': 3500, 'at': 0.038, 'gain': 0.5, 'pan': -0.17, 'partials': GLASS},
    {'note': 2600, 'at': 0.047, 'gain': 0.47, 'pan': 0.06, 'partials': GLASS},
    {'note': 3500, 'at': 0.097, 'gain': 0.45, 'pan': 0.66, 'partials': GLASS},
    {'note': 3100, 'at': 0.116, 'gain': 0.42, 'pan': -0.11, 'partials': GLASS},
    {'note': 2600, 'at': 0.157, 'gain': 0.4, 'pan': 0.08, 'partials': GLASS},
    {'note': 2600, 'at': 0.21, 'gain': 0.38, 'pan': -0.6, 'partials': GLASS},
    {'note': 3100, 'at': 0.239, 'gain': 0.35, 'pan': 0.13, 'partials': GLASS},
    {'note': 2600, 'at': 0.272, 'gain': 0.32, 'pan': -0.17, 'partials': GLASS},
    {'note': 3100, 'at': 0.291, 'gain': 0.3, 'pan': 0.57, 'partials': GLASS},
    {'note': 3500, 'at': 0.338, 'gain': 0.28, 'pan': 0.07, 'partials': GLASS},
    {'note': 4700, 'at': 0.369, 'gain': 0.25, 'pan': 0.51, 'partials': GLASS},
    {'note': 3100, 'at': 0.398, 'gain': 0.22, 'pan': 0.11, 'partials': GLASS},
    {'note': 3100, 'at': 0.441, 'gain': 0.2, 'pan': 0.08, 'partials': GLASS},
    {'note': 2600, 'at': 0.482, 'gain': 0.17, 'pan': 0.19, 'partials': GLASS},
]
