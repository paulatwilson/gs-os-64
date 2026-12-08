"""Caught (Ratbags): a gulp, then a sad bassoon going down.

Made by tools/build-sounds.py into build/sounds/ratbags/caught.wav, which
goes in the package as Sounds/caught.wav.
"""

FILE = "caught"
LENGTH = 1.7
ATTACK = 0.004
RELEASE = 0.15
PEAK_DB = -8

# A pure whistle.
SINE = [(1.0, 1.00, 5.0), (2.0, 0.06, 5.0)]

# A reed (a bassoon, a cat): the odd partials, held.
REED = [(1.0, 1.00, 4.0), (3.0, 0.45, 4.0), (5.0, 0.25, 4.0), (7.0, 0.12, 4.0)]

PARTIALS = SINE

NOTES = [
    {"note": 300, "at": 0.0, "length": 0.07, "slide": 30, "gain": 0.5},
    {"note": "Bb3", "at": 0.15, "length": 0.17, "attack": 0.02, "gain": 0.8, "partials": REED},
    {"note": "A3", "at": 0.35, "length": 0.17, "attack": 0.02, "gain": 0.8, "partials": REED},
    {"note": "Ab3", "at": 0.55, "length": 0.17, "attack": 0.02, "gain": 0.8, "partials": REED},
    {"note": "G3", "at": 0.75, "length": 0.8, "attack": 0.03, "vibrato": (5, 0.25), "gain": 0.9, "partials": REED},
]
