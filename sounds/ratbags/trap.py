"""A rat drops into a hole (Ratbags): a startled squeak, then a soft thump.

Made by tools/build-sounds.py into build/sounds/ratbags/trap.wav, which
goes in the package as Sounds/trap.wav.
"""

FILE = "trap"
LENGTH = 0.5
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -10

# A pure whistle.
SINE = [(1.0, 1.00, 5.0), (2.0, 0.06, 5.0)]

# Something soft landing: low, and over at once.
THUD = [(1.0, 1.00, 0.10), (1.5, 0.30, 0.05)]

PARTIALS = SINE

NOTES = [
    {"note": 1050, "at": 0.0, "length": 0.11, "slide": 14, "vibrato": (18, 0.3), "gain": 0.6, "attack": 0.01},
    {"note": 1250, "at": 0.11, "length": 0.09, "slide": -24, "gain": 0.45, "attack": 0.01},
    {"note": 110, "at": 0.2, "slide": -12, "gain": 1.0, "partials": THUD},
    {"noise": True, "at": 0.2, "length": 0.15, "bright": 0.15, "decay": 0.05, "gain": 0.8, "seed": 7},
]
