"""The pocket watch, ticking the wrong way (Little Foxcroft)."""
FILE = "tick"
LENGTH = 2.2
ATTACK = 0.001
RELEASE = 0.02
PEAK_DB = -18
PARTIALS = [(1.0, 1.0, 0.01), (2.3, 0.5, 0.008)]
NOTES = [{"note": ("B6" if k % 2 else "E7"), "at": k * 0.25, "gain": 0.9} for k in range(8)]
