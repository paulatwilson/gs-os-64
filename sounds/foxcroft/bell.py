"""St Aldhelm's bell (Little Foxcroft): three slow tolls. Of thirteen."""
FILE = "bell"
LENGTH = 6.5
ATTACK = 0.004
RELEASE = 0.4
PEAK_DB = -12
PARTIALS = [(0.5, 0.6, 3.0), (1.0, 1.0, 2.2), (1.19, 0.5, 1.6), (1.5, 0.35, 1.2), (2.0, 0.4, 0.9), (2.74, 0.2, 0.5), (4.1, 0.1, 0.3)]
NOTES = [{"note": "D4", "at": t, "gain": 1.0, "pan": 0.4} for t in (0.0, 2.0, 4.0)]
