"""A blue tit (Little Foxcroft): 'tee-tee-chirrr'."""
FILE = "bird3"
LENGTH = 1.0
ATTACK = 0.004
RELEASE = 0.04
PEAK_DB = -22
PARTIALS = [(1.0, 1.0, 0.2)]
NOTES = [
    {"note": "B7", "at": 0.0, "length": 0.08, "slide": -20, "gain": 0.8, "pan": 0.1},
    {"note": "B7", "at": 0.14, "length": 0.08, "slide": -20, "gain": 0.8, "pan": 0.1},
] + [{"note": "F#7", "at": 0.3 + k * 0.03, "length": 0.025, "slide": -60, "gain": 0.6, "pan": 0.1} for k in range(12)]
