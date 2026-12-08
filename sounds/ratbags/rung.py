"""A ladder rung under a paw (Ratbags): a small hollow tock.

Made by tools/build-sounds.py into build/sounds/ratbags/rung.wav, which
goes in the package as Sounds/rung.wav.
"""

FILE = "rung"
LENGTH = 0.1
ATTACK = 0.004
RELEASE = 0.01
PEAK_DB = -22

# A woodblock: hollow and short, its partials not in tune with each other.
WOOD = [(1.0, 1.00, 0.04), (2.7, 0.50, 0.02), (5.4, 0.20, 0.01)]

PARTIALS = WOOD

NOTES = [
    {"note": "A5", "at": 0.0, "gain": 1.0, "partials": WOOD},
    {"noise": True, "at": 0.0, "length": 0.01, "bright": 0.8, "low": 0.5, "decay": 0.004, "gain": 0.3, "seed": 3},
]
