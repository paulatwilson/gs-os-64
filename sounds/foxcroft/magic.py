"""The toll paid (Little Foxcroft): a long shimmer, rising."""
FILE = "magic"
LENGTH = 3.6
ATTACK = 0.01
RELEASE = 0.5
PEAK_DB = -12
PARTIALS = [(1.0, 1.0, 1.4), (2.0, 0.3, 0.8), (3.0, 0.15, 0.5)]
_n = ["D5", "F5", "A5", "C6", "E6", "D6", "F6", "A6", "C7", "E7", "D7"]
NOTES = [{"note": n, "at": k * 0.12, "gain": 0.6, "pan": -0.6 + k * 0.12, "vibrato": (5, 0.08)} for k, n in enumerate(_n)] + [
    {"note": "D4", "at": 0.0, "gain": 0.6, "attack": 0.6, "partials": [(1.0, 1.0, 2.5), (1.5, 0.4, 2.0)]}]
