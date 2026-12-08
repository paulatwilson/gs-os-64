"""A rat back from its hole (Ratbags): a little pop and a squeak, up.

Made by tools/build-sounds.py into build/sounds/ratbags/respawn.wav, which
goes in the package as Sounds/respawn.wav.
"""

FILE = "respawn"
LENGTH = 0.15
ATTACK = 0.004
RELEASE = 0.02
PEAK_DB = -16

# A pure whistle.
SINE = [(1.0, 1.00, 5.0), (2.0, 0.06, 5.0)]

PARTIALS = SINE

NOTES = [
    {"noise": True, "at": 0.0, "length": 0.02, "bright": 0.5, "decay": 0.008, "gain": 0.6, "seed": 9},
    {"note": 900, "at": 0.01, "length": 0.09, "slide": 24, "attack": 0.01, "gain": 1.0},
]
