"""A ginger biscuit, changing hands (Little Foxcroft): a paper bag."""
FILE = "crunch"
LENGTH = 0.6
ATTACK = 0.002
RELEASE = 0.05
PEAK_DB = -18
PARTIALS = [(1.0, 1.0, 0.05)]
NOTES = [{"noise": True, "at": k * 0.07, "length": 0.06, "bright": 0.7, "low": 0.4, "decay": 0.02, "gain": 0.8, "seed": 20 + k} for k in range(6)]
