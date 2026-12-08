"""The last wedge taken: the vent opens (Ratbags). A breath of air and a rising sparkle.

Made by tools/build-sounds.py into build/sounds/ratbags/vent.wav, which
goes in the package as Sounds/vent.wav.
"""

FILE = "vent"
LENGTH = 1.3
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -9

# A celesta: a soft bell, with a glassy partial high up.
BELL = [(1.0, 1.00, 0.70), (2.0, 0.20, 0.40), (4.0, 0.30, 0.18), (6.8, 0.08, 0.07)]

PARTIALS = BELL

NOTES = [
    {"noise": True, "at": 0.0, "length": 0.9, "attack": 0.3, "decay": 0.5, "bright": 0.08, "bright_to": 0.45, "low": 0.05, "gain": 0.6, "seed": 5},
    {"note": "A5", "at": 0.05, "gain": 0.9, "pan": -0.3},
    {"note": "C#6", "at": 0.12000000000000001, "gain": 0.8, "pan": -0.09999999999999998},
    {"note": "E6", "at": 0.19, "gain": 0.7, "pan": 0.10000000000000003},
    {"note": "A6", "at": 0.26, "gain": 0.6, "pan": 0.3000000000000001},
]
