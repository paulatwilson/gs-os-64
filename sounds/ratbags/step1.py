"""A soft paw on the floor (Ratbags), the left one: a muffled pat. The mouse runs on its toes, so the two steps alternate and differ a little.

Made by tools/build-sounds.py into build/sounds/ratbags/step1.wav, which
goes in the package as Sounds/step1.wav.
"""

FILE = "step1"
LENGTH = 0.08
ATTACK = 0.004
RELEASE = 0.01
PEAK_DB = -24

# Something soft landing: low, and over at once.
THUD = [(1.0, 1.00, 0.10), (1.5, 0.30, 0.05)]

PARTIALS = THUD

NOTES = [
    {"noise": True, "at": 0.0, "length": 0.05, "bright": 0.25, "low": 0.05, "decay": 0.016, "gain": 0.8, "pan": -0.15, "seed": 1},
    {"note": 150, "at": 0.0, "length": 0.05, "gain": 0.7, "pan": -0.15, "partials": THUD},
]
