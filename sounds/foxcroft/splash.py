"""A bigger fish, a bigger splash (Little Foxcroft)."""
FILE = "splash"
LENGTH = 0.9
ATTACK = 0.004
RELEASE = 0.08
PEAK_DB = -14
PARTIALS = [(1.0, 1.0, 0.1), (2.1, 0.3, 0.05)]
NOTES = [
    {"note": 180, "at": 0.0, "length": 0.18, "slide": 40, "gain": 0.9},
    {"noise": True, "at": 0.01, "length": 0.6, "bright": 0.6, "bright_to": 0.3, "low": 0.35, "decay": 0.16, "gain": 0.7, "seed": 8},
    {"noise": True, "at": 0.3, "length": 0.4, "bright": 0.5, "low": 0.5, "decay": 0.09, "gain": 0.25, "seed": 9, "pan": 0.3},
]
