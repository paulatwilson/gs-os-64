"""The briars moving (Little Foxcroft): dry leaves, a creak."""
FILE = "rustle"
LENGTH = 1.4
ATTACK = 0.02
RELEASE = 0.1
PEAK_DB = -16
PARTIALS = [(1.0, 1.0, 0.2), (1.5, 0.4, 0.1)]
NOTES = [
    {"noise": True, "at": 0.0, "length": 1.2, "attack": 0.15, "bright": 0.55, "bright_to": 0.3, "low": 0.4, "decay": 0.5, "gain": 0.8, "pan": 0.4, "seed": 11},
    {"noise": True, "at": 0.35, "length": 0.6, "bright": 0.6, "low": 0.45, "decay": 0.2, "gain": 0.5, "pan": 0.6, "seed": 12},
    {"note": 90, "at": 0.5, "length": 0.4, "slide": -6, "vibrato": (18, 1.2), "gain": 0.25, "pan": 0.4},
]
