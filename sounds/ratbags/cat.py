"""The cat, looking (Ratbags): a low, long "mrrrow".

Made by tools/build-sounds.py into build/sounds/ratbags/cat.wav, which
goes in the package as Sounds/cat.wav.
"""

FILE = "cat"
LENGTH = 0.85
ATTACK = 0.004
RELEASE = 0.1
PEAK_DB = -10

# A reed (a bassoon, a cat): the odd partials, held.
REED = [(1.0, 1.00, 4.0), (3.0, 0.45, 4.0), (5.0, 0.25, 4.0), (7.0, 0.12, 4.0)]

PARTIALS = REED

NOTES = [
    {"note": 300, "at": 0.0, "length": 0.26, "slide": 10, "attack": 0.05, "gain": 0.7, "partials": REED},
    {"note": 400, "at": 0.22, "length": 0.5, "slide": -14, "vibrato": (7, 0.3), "attack": 0.04, "gain": 0.8, "partials": REED},
]
