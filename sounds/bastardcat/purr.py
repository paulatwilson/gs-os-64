"""A purr, settling into a nap.

Made by tools/build-sounds.py into build/sounds/bastardcat/purr.wav, which
goes in the package as Sounds/purr.wav. (Written by Bastard Cat's sound
maker; change it here, or by hand.)
"""

FILE = "purr"
LENGTH = 1.2
ATTACK = 0.004
RELEASE = 0.3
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
    {'noise': True, 'at': 0.0, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 70},
    {'noise': True, 'at': 0.042, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 71},
    {'noise': True, 'at': 0.084, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 72},
    {'noise': True, 'at': 0.126, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 73},
    {'noise': True, 'at': 0.168, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 74},
    {'noise': True, 'at': 0.21, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 70},
    {'noise': True, 'at': 0.252, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 71},
    {'noise': True, 'at': 0.294, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 72},
    {'noise': True, 'at': 0.336, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 73},
    {'noise': True, 'at': 0.378, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 74},
    {'noise': True, 'at': 0.42, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 70},
    {'noise': True, 'at': 0.462, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 71},
    {'noise': True, 'at': 0.504, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 72},
    {'noise': True, 'at': 0.546, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 73},
    {'noise': True, 'at': 0.588, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 74},
    {'noise': True, 'at': 0.63, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 70},
    {'noise': True, 'at': 0.672, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 71},
    {'noise': True, 'at': 0.714, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 72},
    {'noise': True, 'at': 0.756, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 73},
    {'noise': True, 'at': 0.798, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 74},
    {'noise': True, 'at': 0.84, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 70},
    {'noise': True, 'at': 0.882, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 71},
    {'noise': True, 'at': 0.924, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 72},
    {'noise': True, 'at': 0.966, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 73},
    {'noise': True, 'at': 1.008, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 74},
    {'noise': True, 'at': 1.05, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 1.0, 'seed': 70},
    {'noise': True, 'at': 1.092, 'length': 0.035, 'attack': 0.01, 'bright': 0.18, 'low': 0.0, 'decay': 0.03, 'gain': 0.5, 'seed': 71},
]
