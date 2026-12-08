"""Gnawing through brick (Ratbags): quick, uneven nibbles, each a crunch with a tooth click.

Made by tools/build-sounds.py into build/sounds/ratbags/gnaw.wav, which
goes in the package as Sounds/gnaw.wav.
"""

FILE = "gnaw"
LENGTH = 0.34
ATTACK = 0.004
RELEASE = 0.02
PEAK_DB = -11

# A woodblock: hollow and short, its partials not in tune with each other.
WOOD = [(1.0, 1.00, 0.04), (2.7, 0.50, 0.02), (5.4, 0.20, 0.01)]

PARTIALS = WOOD

NOTES = [
    {"noise": True, "at": 0.0, "length": 0.045, "bright": 0.6, "low": 0.35, "decay": 0.018, "gain": 1.0, "pan": -0.1, "seed": 10},
    {"noise": True, "at": 0.06, "length": 0.045, "bright": 0.6, "low": 0.35, "decay": 0.018, "gain": 0.7, "pan": 0.1, "seed": 11},
    {"noise": True, "at": 0.13, "length": 0.045, "bright": 0.6, "low": 0.35, "decay": 0.018, "gain": 0.9, "pan": 0.0, "seed": 12},
    {"noise": True, "at": 0.17, "length": 0.045, "bright": 0.6, "low": 0.35, "decay": 0.018, "gain": 0.6, "pan": -0.1, "seed": 13},
    {"noise": True, "at": 0.25, "length": 0.045, "bright": 0.6, "low": 0.35, "decay": 0.018, "gain": 0.8, "pan": 0.1, "seed": 14},
    {"note": 2200, "at": 0.0, "gain": 0.25, "partials": WOOD},
    {"note": 2000, "at": 0.13, "gain": 0.25, "partials": WOOD},
    {"note": 2350, "at": 0.25, "gain": 0.25, "partials": WOOD},
]
