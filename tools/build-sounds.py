#!/usr/bin/env python3
"""build-sounds.py: make GS/OS 64's sounds as WAV files.

    python3 tools/build-sounds.py OUTPUT_FOLDER [NAME...]

Each sound is a recipe in sounds/<name>.py (like the font's letters in
fonts/ada64): which notes to play, when, how loud, and the timbre. A
program's own sounds go in a folder of their own: sounds/ratbags/gnaw.py
is the name ratbags/gnaw. This script is the instrument that plays them. It uses only Python's own
library, so it runs on any Mac with Python 3 and needs no setting up.

The WAV files are standard: 48,000 samples a second, 16 bits, stereo.
GS/OS plays them with libgs (gs_play_sound), and any other program can
play them too.

How a note is made (additive synthesis, the way a bell is built up):
each note is a few sine waves ("partials") at multiples of its pitch.
Each partial has its own loudness and dies away at its own rate, the high
ones fastest, as a real bell's do. A short attack stops it clicking at
the start; a short fade stops it clicking at the end. Notes are placed a
little left or right, so the chord feels wide.

A note may also have, beyond "note", "at", "gain", "pan" and "sustain":
  "partials"  its own, in place of the recipe's PARTIALS (a pluck, a reed)
  "attack"    its own, in seconds
  "length"    seconds, then a quick fade: for notes that stop, not ring
  "slide"     semitones a second, up or down (a whistle, a squeak)
  "vibrato"   (times a second, semitones): a wobble
A noise note ({"noise": True, ...}) is a hiss shaped by filters, for
scrapes, crunches, thuds and wind: "bright" (0 to 1, how much top it
keeps), "bright_to" (where that ends up, for a sweep), "low" (0 to 1, how
much bottom it takes away), "decay" (seconds to fall to a third),
"length", "attack", "gain", "pan" and "seed" (which hiss).
"""

import importlib.util
import math
import os
import random
import struct
import sys
import wave

RATE = 48000


def load_recipe(name):
    here = os.path.dirname(os.path.abspath(__file__))
    path = os.path.join(here, "..", "sounds", name + ".py")
    spec = importlib.util.spec_from_file_location("recipe_" + name, path)
    recipe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(recipe)
    return recipe


def note_hz(name):
    """'A4' -> 440.0, 'Db3', 'F#5' and so on (equal temperament)."""
    letters = {"C": -9, "D": -7, "E": -5, "F": -4, "G": -2, "A": 0, "B": 2}
    n = letters[name[0]]
    rest = name[1:]
    while rest and rest[0] in "#b":
        n += 1 if rest[0] == "#" else -1
        rest = rest[1:]
    octave = int(rest)
    return 440.0 * 2 ** ((n + 12 * (octave - 4)) / 12)


def place(pan, gain):
    return gain * math.cos((pan + 1) * math.pi / 4), gain * math.sin((pan + 1) * math.pi / 4)


def tone(recipe, note, left, right):
    """A note: its partials, each dying away at its own rate."""
    length = len(left)
    hz = note_hz(note["note"]) if isinstance(note["note"], str) else note["note"]
    start = int(note.get("at", 0.0) * RATE)
    end = min(length, start + int(note["length"] * RATE)) if "length" in note else length
    lg, rg = place(note.get("pan", 0.0), note.get("gain", 1.0))
    attack = max(1, int(note.get("attack", recipe.ATTACK) * RATE))
    cut = int(0.008 * RATE)                        # a stopped note's own fade
    slide = note.get("slide", 0.0)
    vib_rate, vib_depth = note.get("vibrato", (0.0, 0.0))
    for ratio, amp, decay in note.get("partials", recipe.PARTIALS):
        f = hz * ratio
        if f >= RATE / 2 * 0.9:
            continue                               # too high to play cleanly
        # The partial's own decay: `decay` seconds to fall to about a
        # third (1/e), scaled by the note's sustain.
        tau = decay * note.get("sustain", 1.0)
        step = 2 * math.pi * f / RATE
        fall = math.exp(-1.0 / (tau * RATE))
        level = amp
        phase = note.get("phase", 0.0)
        bends = slide or vib_depth
        for i in range(start, end):
            t = i - start
            env = level
            if t < attack:
                env *= 0.5 - 0.5 * math.cos(math.pi * t / attack)
            if "length" in note and end - i < cut:
                env *= (end - i) / cut
            s = env * math.sin(phase)
            left[i] += s * lg
            right[i] += s * rg
            if bends:
                semis = slide * t / RATE + vib_depth * math.sin(2 * math.pi * vib_rate * t / RATE)
                phase += step * 2 ** (semis / 12)
                if f * 2 ** (semis / 12) >= RATE / 2 * 0.9:
                    break
            else:
                phase += step
            level *= fall
            if level < 1e-5:
                break


def noise(recipe, note, left, right):
    """A hiss through two simple filters: one keeps the top it's allowed
    (bright), the other takes the bottom away (low)."""
    length = len(left)
    start = int(note.get("at", 0.0) * RATE)
    end = min(length, start + int(note.get("length", recipe.LENGTH) * RATE))
    lg, rg = place(note.get("pan", 0.0), note.get("gain", 1.0))
    attack = max(1, int(note.get("attack", 0.002) * RATE))
    fall = math.exp(-1.0 / (note.get("decay", 0.1) * RATE))
    bright = note.get("bright", 0.5)
    bright_to = note.get("bright_to", bright)
    low = note.get("low", 0.0)
    rng = random.Random(note.get("seed", 1))
    cut = int(0.006 * RATE)
    y = floor = 0.0
    level = 1.0
    for i in range(start, end):
        t = i - start
        k = bright + (bright_to - bright) * t / max(1, end - start)
        y += k * k * (rng.uniform(-1.0, 1.0) - y)  # squared: the dial feels even
        floor += low * low * 0.2 * (y - floor)
        env = level
        if t < attack:
            env *= t / attack
        if end - i < cut:
            env *= (end - i) / cut
        s = (y - floor) * env * (1.5 + 2 * (1 - k))   # darker hiss is quieter: make up for it
        left[i] += s * lg
        right[i] += s * rg
        level *= fall
        if level < 1e-5:
            break


def render(recipe):
    length = int(recipe.LENGTH * RATE)
    left = [0.0] * length
    right = [0.0] * length
    for note in recipe.NOTES:
        (noise if note.get("noise") else tone)(recipe, note, left, right)
    # A short fade at the very end, then scale to the loudness wanted.
    release = int(recipe.RELEASE * RATE)
    for i in range(max(0, length - release), length):
        k = (length - i) / release
        left[i] *= k
        right[i] *= k
    peak = max(max(abs(x) for x in left), max(abs(x) for x in right), 1e-9)
    scale = 10 ** (recipe.PEAK_DB / 20) / peak
    frames = bytearray()
    for l, r in zip(left, right):
        frames += struct.pack("<hh", int(round(l * scale * 32767)), int(round(r * scale * 32767)))
    return bytes(frames)


def build(name, folder):
    recipe = load_recipe(name)
    lead_frames = int(getattr(recipe, "LEAD_IN", 0) * RATE)
    data = render(recipe)
    path = os.path.join(folder, recipe.FILE + ".wav")
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(RATE)
        if lead_frames:
            w.writeframesraw(bytes(lead_frames * 4))
        w.writeframes(data)
    print(f"  {path}: {recipe.LENGTH + lead_frames / RATE:.1f} s")


def main():
    if len(sys.argv) < 2:
        sys.exit("usage: build-sounds.py OUTPUT_FOLDER [NAME...]")
    folder = sys.argv[1]
    os.makedirs(folder, exist_ok=True)
    names = sys.argv[2:] or ["startup"]
    for name in names:
        build(name, folder)


if __name__ == "__main__":
    main()
