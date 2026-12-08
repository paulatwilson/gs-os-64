"""The cat is coming (Ratbags): a nervous tritone on the celesta, over a low pluck.

Made by tools/build-sounds.py into build/sounds/ratbags/warn.wav, which
goes in the package as Sounds/warn.wav.
"""

FILE = "warn"
LENGTH = 1.1
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -10

# A celesta: a soft bell, with a glassy partial high up.
BELL = [(1.0, 1.00, 0.70), (2.0, 0.20, 0.40), (4.0, 0.30, 0.18), (6.8, 0.08, 0.07)]

# A plucked string (pizzicato, an upright bass): bright, then gone.
PLUCK = [(1.0, 1.00, 0.30), (2.0, 0.50, 0.14), (3.0, 0.25, 0.08), (4.0, 0.12, 0.05)]

PARTIALS = BELL

NOTES = [
    {"note": "D3", "at": 0.0, "gain": 0.9, "partials": PLUCK},
    {"note": "D6", "at": 0.0, "gain": 0.8, "pan": 0.3},
    {"note": "G#5", "at": 0.12, "gain": 0.68, "pan": -0.3},
    {"note": "D6", "at": 0.24, "gain": 0.56, "pan": 0.3},
    {"note": "G#5", "at": 0.36, "gain": 0.44000000000000006, "pan": -0.3},
    {"note": "D6", "at": 0.48, "gain": 0.32000000000000006, "pan": 0.3},
]
