"""Game over (Ratbags): slow plucks creeping down, and a bassoon sigh.

Made by tools/build-sounds.py into build/sounds/ratbags/jingle-over.wav, which
goes in the package as Sounds/jingle-over.wav.
"""

FILE = "jingle-over"
LENGTH = 2.6
ATTACK = 0.004
RELEASE = 0.3
PEAK_DB = -8

# A plucked string (pizzicato, an upright bass): bright, then gone.
PLUCK = [(1.0, 1.00, 0.30), (2.0, 0.50, 0.14), (3.0, 0.25, 0.08), (4.0, 0.12, 0.05)]

# A reed (a bassoon, a cat): the odd partials, held.
REED = [(1.0, 1.00, 4.0), (3.0, 0.45, 4.0), (5.0, 0.25, 4.0), (7.0, 0.12, 4.0)]

PARTIALS = PLUCK

NOTES = [
    {"note": "E4", "at": 0.0, "gain": 0.8, "partials": PLUCK},
    {"note": "D#4", "at": 0.3, "gain": 0.8, "partials": PLUCK},
    {"note": "D4", "at": 0.6, "gain": 0.8, "partials": PLUCK},
    {"note": "C#4", "at": 0.8999999999999999, "gain": 0.8, "partials": PLUCK},
    {"note": "A2", "at": 1.2, "gain": 0.9, "partials": PLUCK},
    {"note": "A3", "at": 1.2, "length": 1.1, "attack": 0.05, "vibrato": (4.5, 0.2), "gain": 0.7, "partials": REED},
]
