"""A fish breaking the millpond's surface (Little Foxcroft): a hollow
plunk rising, a drip, a little splash."""
FILE = "kloop"
LENGTH = 0.7
ATTACK = 0.003
RELEASE = 0.05
PEAK_DB = -12
PLUNK = [(1.0, 1.00, 0.09), (2.02, 0.25, 0.05), (3.1, 0.08, 0.03)]
PARTIALS = PLUNK
NOTES = [
    {"note": 260, "at": 0.0, "length": 0.16, "slide": 55, "gain": 1.0, "pan": 0.1},
    {"note": 700, "at": 0.07, "length": 0.07, "slide": 70, "gain": 0.45, "pan": 0.2},
    {"noise": True, "at": 0.0, "length": 0.25, "bright": 0.45, "low": 0.3, "decay": 0.06, "gain": 0.35, "pan": 0.1, "seed": 3},
    {"note": 1500, "at": 0.24, "length": 0.05, "slide": 40, "gain": 0.18, "pan": -0.2, "partials": [(1.0, 1.0, 0.03)]},
    {"note": 1900, "at": 0.36, "length": 0.04, "slide": 40, "gain": 0.1, "pan": 0.3, "partials": [(1.0, 1.0, 0.025)]},
]
