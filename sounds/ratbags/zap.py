"""Live wiring (Ratbags): a fat electric buzz, crackling.

Made by tools/build-sounds.py into build/sounds/ratbags/zap.wav, which
goes in the package as Sounds/zap.wav.
"""

FILE = "zap"
LENGTH = 0.55
ATTACK = 0.004
RELEASE = 0.05
PEAK_DB = -9

# Mains hum through a rat: every odd partial, strong.
BUZZ = [(1.0, 1.0, 0.4), (3.0, 0.7, 0.4), (5.0, 0.55, 0.4), (7.0, 0.4, 0.4), (9.0, 0.3, 0.4), (11.0, 0.2, 0.4)]

PARTIALS = BUZZ

NOTES = [
    {"note": 110, "at": 0.0, "length": 0.45, "vibrato": (30, 0.6), "gain": 0.7, "attack": 0.005, "partials": BUZZ},
    {"noise": True, "at": 0.0, "length": 0.012, "bright": 0.95, "low": 0.6, "decay": 0.006, "gain": 0.9, "pan": 0.0, "seed": 30},
    {"noise": True, "at": 0.03, "length": 0.012, "bright": 0.95, "low": 0.6, "decay": 0.006, "gain": 0.9, "pan": -0.3, "seed": 31},
    {"noise": True, "at": 0.07, "length": 0.012, "bright": 0.95, "low": 0.6, "decay": 0.006, "gain": 0.9, "pan": 0.3, "seed": 32},
    {"noise": True, "at": 0.12, "length": 0.012, "bright": 0.95, "low": 0.6, "decay": 0.006, "gain": 0.9, "pan": 0.0, "seed": 33},
    {"noise": True, "at": 0.16, "length": 0.012, "bright": 0.95, "low": 0.6, "decay": 0.006, "gain": 0.9, "pan": -0.2, "seed": 34},
    {"noise": True, "at": 0.22, "length": 0.012, "bright": 0.95, "low": 0.6, "decay": 0.006, "gain": 0.9, "pan": 0.2, "seed": 35},
    {"noise": True, "at": 0.27, "length": 0.012, "bright": 0.95, "low": 0.6, "decay": 0.006, "gain": 0.9, "pan": 0.0, "seed": 36},
    {"noise": True, "at": 0.33, "length": 0.012, "bright": 0.95, "low": 0.6, "decay": 0.006, "gain": 0.9, "pan": -0.3, "seed": 37},
    {"noise": True, "at": 0.38, "length": 0.012, "bright": 0.95, "low": 0.6, "decay": 0.006, "gain": 0.9, "pan": 0.3, "seed": 38},
    {"noise": True, "at": 0.44, "length": 0.012, "bright": 0.95, "low": 0.6, "decay": 0.006, "gain": 0.9, "pan": 0.0, "seed": 39},
]
