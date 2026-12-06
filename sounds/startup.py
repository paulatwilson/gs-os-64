"""The startup chime: "Swell" (GS/OS 64's own; Paul's choice, 5 Dec 2026).

E-flat major seventh with a ninth on top (Eb, Bb, G, D, F), in a mellow,
organ-like tone that swells in gently rather than striking, then dies
away. It's our own: not any Apple chime (those are other chords), and
chosen over a bell ("Warm bell") and a quick rising spread ("Glass").

Made by tools/build-sounds.py into build/sounds/Startup.wav, which goes
on the disk as System/Sounds/Startup (type WAV).
"""

FILE = "Startup"
LEAD_IN = 1.3         # seconds of playback before the chord, for sleeping headphones
LENGTH = 3.2          # seconds, including the fade at the end
ATTACK = 0.12         # seconds to swell up to full strength
RELEASE = 0.5         # seconds of fade at the end
PEAK_DB = -3.0        # loudest moment, below the most a WAV can hold

# Each partial: (times the note's pitch, loudness, seconds to die away).
# Mellow: mostly the fundamental, with soft octaves above, like a pipe.
PARTIALS = [
    (1.0, 1.00, 2.20),
    (2.0, 0.35, 1.50),
    (3.0, 0.15, 1.00),
    (4.0, 0.06, 0.60),
]
NOTES = [
    {"note": "Eb3", "at": 0.00, "gain": 0.85, "pan": -0.20},
    {"note": "Bb3", "at": 0.00, "gain": 0.65, "pan":  0.20},
    {"note": "G4",  "at": 0.00, "gain": 0.55, "pan": -0.30},
    {"note": "D5",  "at": 0.00, "gain": 0.45, "pan":  0.30},
    {"note": "F5",  "at": 0.00, "gain": 0.30, "pan":  0.00},
]
