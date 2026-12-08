"""A hole knits back over a trapped rat (Ratbags): brick crumbling shut.

Made by tools/build-sounds.py into build/sounds/ratbags/bury.wav, which
goes in the package as Sounds/bury.wav.
"""

FILE = "bury"
LENGTH = 0.65
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -12

# Something soft landing: low, and over at once.
THUD = [(1.0, 1.00, 0.10), (1.5, 0.30, 0.05)]

PARTIALS = THUD

NOTES = [
    {"noise": True, "at": 0.0, "length": 0.55, "attack": 0.05, "decay": 0.22, "bright": 0.3, "bright_to": 0.12, "low": 0.1, "gain": 1.0, "seed": 8},
    {"noise": True, "at": 0.04, "length": 0.02, "bright": 0.75, "low": 0.5, "decay": 0.008, "gain": 0.5, "seed": 20},
    {"noise": True, "at": 0.11, "length": 0.02, "bright": 0.75, "low": 0.5, "decay": 0.008, "gain": 0.5, "seed": 21},
    {"noise": True, "at": 0.15, "length": 0.02, "bright": 0.75, "low": 0.5, "decay": 0.008, "gain": 0.5, "seed": 22},
    {"noise": True, "at": 0.23, "length": 0.02, "bright": 0.75, "low": 0.5, "decay": 0.008, "gain": 0.5, "seed": 23},
    {"noise": True, "at": 0.31, "length": 0.02, "bright": 0.75, "low": 0.5, "decay": 0.008, "gain": 0.5, "seed": 24},
    {"noise": True, "at": 0.4, "length": 0.02, "bright": 0.75, "low": 0.5, "decay": 0.008, "gain": 0.5, "seed": 25},
    {"note": 80, "at": 0.0, "slide": -6, "gain": 0.7, "partials": THUD},
]
