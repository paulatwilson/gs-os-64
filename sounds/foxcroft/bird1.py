"""A robin in the willow (Little Foxcroft): a liquid, wandering phrase."""
FILE = "bird1"
LENGTH = 1.6
ATTACK = 0.006
RELEASE = 0.05
PEAK_DB = -20
PARTIALS = [(1.0, 1.0, 0.2), (2.0, 0.08, 0.1)]
_p = [("E7", 0.00, .07, -30), ("B6", 0.09, .09, 20), ("G7", 0.22, .05, -60), ("D7", 0.30, .12, 8),
      ("F#7", 0.50, .06, -40), ("A6", 0.58, .14, 12), ("C#7", 0.80, .05, 50), ("E7", 0.87, .05, 50),
      ("G#6", 0.98, .2, -6), ("B7", 1.25, .04, -80)]
NOTES = [{"note": n, "at": t, "length": l, "slide": s, "vibrato": (28, 0.4), "gain": 0.9, "pan": -0.4} for n, t, l, s in _p]
