"""The mouse dropping (Ratbags): a slide whistle, down.

Made by tools/build-sounds.py into build/sounds/ratbags/fall.wav, which
goes in the package as Sounds/fall.wav.
"""

FILE = "fall"
LENGTH = 0.65
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -14

# A pure whistle.
SINE = [(1.0, 1.00, 5.0), (2.0, 0.06, 5.0)]

PARTIALS = SINE

NOTES = [
    {"note": "C6", "at": 0.0, "length": 0.6, "slide": -14, "vibrato": (6, 0.15), "attack": 0.02, "gain": 1.0},
]
