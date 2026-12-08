"""Picking up a wedge of cheese (Ratbags): a soft twinkle, up a fifth.

Made by tools/build-sounds.py into build/sounds/ratbags/cheese.wav, which
goes in the package as Sounds/cheese.wav.
"""

FILE = "cheese"
LENGTH = 0.9
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -10

# A celesta: a soft bell, with a glassy partial high up.
BELL = [(1.0, 1.00, 0.70), (2.0, 0.20, 0.40), (4.0, 0.30, 0.18), (6.8, 0.08, 0.07)]

PARTIALS = BELL

NOTES = [
    {"note": "E6", "at": 0.0, "gain": 1.0, "pan": -0.2},
    {"note": "B6", "at": 0.07, "gain": 0.8, "pan": 0.2},
    {"note": "E7", "at": 0.14, "gain": 0.35, "pan": 0.0},
]
