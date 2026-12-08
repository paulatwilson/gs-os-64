"""A wren (Little Foxcroft): small, loud, a trill that goes on too long."""
FILE = "bird2"
LENGTH = 1.4
ATTACK = 0.003
RELEASE = 0.04
PEAK_DB = -22
PARTIALS = [(1.0, 1.0, 0.2)]
NOTES = [{"note": ("D7" if k % 2 else "A7"), "at": 0.03 + k * 0.045, "length": 0.035, "slide": -40, "gain": 0.8, "pan": 0.5}
         for k in range(18)] + [{"note": "F7", "at": 0.95, "length": 0.18, "slide": -30, "vibrato": (40, 0.8), "gain": 0.7, "pan": 0.5}]
