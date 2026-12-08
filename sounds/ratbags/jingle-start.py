"""A house begins (Ratbags): tiptoe pizzicato up the chord, a sly step back, and a twinkle.

Made by tools/build-sounds.py into build/sounds/ratbags/jingle-start.wav, which
goes in the package as Sounds/jingle-start.wav.
"""

FILE = "jingle-start"
LENGTH = 1.8
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -8

# A plucked string (pizzicato, an upright bass): bright, then gone.
PLUCK = [(1.0, 1.00, 0.30), (2.0, 0.50, 0.14), (3.0, 0.25, 0.08), (4.0, 0.12, 0.05)]

# A celesta: a soft bell, with a glassy partial high up.
BELL = [(1.0, 1.00, 0.70), (2.0, 0.20, 0.40), (4.0, 0.30, 0.18), (6.8, 0.08, 0.07)]

PARTIALS = PLUCK

NOTES = [
    {"note": "A2", "at": 0.0, "gain": 0.8, "partials": PLUCK},
    {"note": "A3", "at": 0.0, "gain": 0.8, "pan": -0.2, "partials": PLUCK},
    {"note": "C4", "at": 0.18, "gain": 0.8, "pan": 0.0, "partials": PLUCK},
    {"note": "E4", "at": 0.36, "gain": 0.8, "pan": 0.2, "partials": PLUCK},
    {"note": "D#4", "at": 0.62, "gain": 0.8, "pan": 0.0, "partials": PLUCK},
    {"note": "E4", "at": 0.74, "gain": 0.8, "pan": 0.0, "partials": PLUCK},
    {"note": "E2", "at": 0.62, "gain": 0.7, "partials": PLUCK},
    {"note": "E5", "at": 0.95, "gain": 0.6, "partials": BELL},
    {"note": "A5", "at": 1.02, "gain": 0.4, "partials": BELL},
]
