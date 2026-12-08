"""A house cleared (Ratbags): plucks up the major chord into a ringing celesta.

Made by tools/build-sounds.py into build/sounds/ratbags/jingle-clear.wav, which
goes in the package as Sounds/jingle-clear.wav.
"""

FILE = "jingle-clear"
LENGTH = 2.2
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -7

# A plucked string (pizzicato, an upright bass): bright, then gone.
PLUCK = [(1.0, 1.00, 0.30), (2.0, 0.50, 0.14), (3.0, 0.25, 0.08), (4.0, 0.12, 0.05)]

# A celesta: a soft bell, with a glassy partial high up.
BELL = [(1.0, 1.00, 0.70), (2.0, 0.20, 0.40), (4.0, 0.30, 0.18), (6.8, 0.08, 0.07)]

PARTIALS = PLUCK

NOTES = [
    {"note": "C3", "at": 0.0, "gain": 0.8, "partials": PLUCK},
    {"note": "C5", "at": 0.0, "gain": 0.8, "pan": -0.3, "partials": PLUCK},
    {"note": "E5", "at": 0.09, "gain": 0.8, "pan": -0.09999999999999998, "partials": PLUCK},
    {"note": "G5", "at": 0.18, "gain": 0.8, "pan": 0.10000000000000003, "partials": PLUCK},
    {"note": "C6", "at": 0.27, "gain": 0.8, "pan": 0.3000000000000001, "partials": PLUCK},
    {"note": "C6", "at": 0.45, "gain": 0.7, "pan": -0.2, "partials": BELL},
    {"note": "E6", "at": 0.45, "gain": 0.55, "pan": 0.2, "partials": BELL},
    {"note": "G6", "at": 0.45, "gain": 0.45, "pan": 0.0, "partials": BELL},
    {"note": "G2", "at": 0.45, "gain": 0.7, "partials": PLUCK},
]
