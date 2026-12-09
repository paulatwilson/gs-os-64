"""Claws on the sofa: rrrip, rrrip.

Made by tools/build-sounds.py into build/sounds/bastardcat/scratch.wav, which
goes in the package as Sounds/scratch.wav. (Written by Bastard Cat's sound
maker; change it here, or by hand.)
"""

FILE = "scratch"
LENGTH = 0.6
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -10

BELL = [(1.0, 1.0, 0.7), (2.0, 0.2, 0.4), (4.0, 0.3, 0.18), (6.8, 0.08, 0.07)]
GLASS = [(1.0, 1.0, 0.35), (2.32, 0.6, 0.22), (4.25, 0.4, 0.12), (6.63, 0.25, 0.07)]
PLUCK = [(1.0, 1.0, 0.3), (2.0, 0.5, 0.14), (3.0, 0.25, 0.08), (4.0, 0.12, 0.05)]
REED = [(1.0, 1.0, 4.0), (3.0, 0.45, 4.0), (5.0, 0.25, 4.0), (7.0, 0.12, 4.0)]
BRASS = [(1.0, 1.0, 3.0), (2.0, 0.7, 3.0), (3.0, 0.5, 3.0), (4.0, 0.3, 3.0), (5.0, 0.2, 3.0)]
WOOD = [(1.0, 1.0, 0.04), (2.7, 0.5, 0.02), (5.4, 0.2, 0.01)]
SQUARE = [(1.0, 1.0, 5.0), (3.0, 0.33, 5.0), (5.0, 0.2, 5.0), (7.0, 0.14, 5.0)]

PARTIALS = BELL

NOTES = [
    {'noise': True, 'at': 0.0, 'length': 0.11, 'attack': 0.02, 'bright': 0.75, 'bright_to': 0.45, 'low': 0.5, 'decay': 0.08, 'gain': 0.8, 'pan': -0.3, 'seed': 10},
    {'noise': True, 'at': 0.13, 'length': 0.11, 'attack': 0.02, 'bright': 0.75, 'bright_to': 0.45, 'low': 0.5, 'decay': 0.08, 'gain': 0.8, 'pan': -0.09999999999999998, 'seed': 11},
    {'noise': True, 'at': 0.26, 'length': 0.11, 'attack': 0.02, 'bright': 0.75, 'bright_to': 0.45, 'low': 0.5, 'decay': 0.08, 'gain': 0.8, 'pan': 0.10000000000000003, 'seed': 12},
    {'noise': True, 'at': 0.39, 'length': 0.11, 'attack': 0.02, 'bright': 0.75, 'bright_to': 0.45, 'low': 0.5, 'decay': 0.08, 'gain': 0.8, 'pan': 0.3000000000000001, 'seed': 13},
]
