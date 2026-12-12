"""sing_test.py: can tiny-voca sing to notes? A one-off experiment for
VoxBox (GS/OS 64), not part of GS/OS.

tiny-voca (Muhammed Nazeem, Apache 2.0) reads phonemes and guesses each
sound's length and pitch. Here its guesses are replaced: each vowel is
given one note, as VoxBox does, so the vowel starts on the note and holds
to the next; the consonants keep the lengths tiny-voca gave them, and
come just before. The pitch is the notes', with a little glide between
and a singer's vibrato on long notes. Everything else (voicing,
loudness, the mouth's shape) is still tiny-voca's own.

It sings Off By One's chorus, Paul's words, to the tune in
music/offbyone.tnkl, in both voices, and says it too, to compare:

    python sing_test.py --weights weights --out out
"""
import argparse
import math
import wave
from pathlib import Path

import torch

from tiny_voca.infer import load_model, match_frontend
from tiny_voca.text import SYMBOLS, phonemize

TEMPO = 128
# The chorus: words, and the notes (beat from the line's start, MIDI pitch,
# beats), one note per vowel, as in music/offbyone.tnkl ("should've" is two
# vowels to tiny-voca, one to VoxBox: its note split in two).
CHORUS = [
    ("Off by one, off by one",
     [[0, 60, 0.5], [0.5, 60, 0.5], [1, 57, 1.5], [4, 62, 0.5], [4.5, 62, 0.5], [5, 59, 2]]),
    ("Started at zero, should've started at one",
     [[0, 60, 0.5], [0.5, 60, 0.5], [1, 59, 0.5], [1.5, 60, 1], [2.5, 55, 1],
      [3.5, 55, 0.25], [3.75, 55, 0.25], [4, 57, 0.5], [4.5, 57, 0.5], [5, 55, 0.5], [5.5, 60, 2]]),
    ("Or was it one when it should have been none?",
     [[0, 57, 0.5], [0.5, 57, 0.5], [1, 57, 0.5], [1.5, 60, 1], [2.5, 57, 0.5],
      [3, 57, 0.5], [3.5, 59, 0.5], [4, 59, 0.5], [4.5, 59, 0.5], [5, 62, 2.5]]),
    ("Close enough, ship it, off by one",
     [[0, 60, 0.5], [0.5, 59, 0.5], [1, 57, 1], [2, 55, 0.5], [2.5, 57, 1],
      [4, 60, 0.5], [4.5, 60, 0.5], [5, 60, 2.5]]),
]
LEAD_BEATS = 1          # room before the first note for its consonants
PAUSES = {",", ".", "?", "!", ";", ":", "<sp>"}
HELD_MOST = 14          # frames (about 0.15 s): the longest vowel tiny-voca is shown
HELD_BREATH = 0.5       # the breath while a note is held (half: 6 dB less)
RELEASE = 3             # frames kept after a held vowel, into the next sound


def fit_notes(notes, count):
    """As many notes as vowels: the longest split in two while too few, the
    last ones merged into one while too many."""
    notes = [list(n) for n in notes]
    if count <= 0:
        return []
    while len(notes) < count:
        k = max(range(len(notes)), key=lambda i: notes[i][2])
        at, pitch, length = notes[k]
        notes[k:k + 1] = [[at, pitch, length / 2], [at + length / 2, pitch, length / 2]]
    while len(notes) > count:
        last = notes.pop()
        notes[-1][2] = last[0] + last[2] - notes[-1][0]
    return notes


def log_pitch(model, midi):
    hz = 440 * 2 ** ((midi - 69) / 12)
    return math.log(hz / model.config.pitch_reference_hz)


def blend_of(voice):
    """How much woman in a voice: "M2" 0, "F2" 1, "blend:0.3" 0.3; None if not a blend."""
    if voice.startswith("blend:"):
        return min(1.0, max(0.0, float(voice[6:])))
    return None


@torch.no_grad()
def sing(model, text, notes, voice, transpose, seed=0, tempo=TEMPO, word_notes=None):
    """voice: "M2", "F2", or "blend:X", a voice X of the way from the man to
    the woman: inside the model each voice is a row of numbers (its
    embedding, in two places), and a blend is those rows mixed."""
    x = blend_of(voice)
    if x is None:
        return _sing(model, text, notes, voice, transpose, seed, tempo, word_notes)
    man, woman = model.config.speakers.index("M2"), model.config.speakers.index("F2")
    tables = (model.voices.weight, model.frame_voices.weight)
    kept = [t[man].clone() for t in tables]
    try:
        for t in tables:
            t[man] = t[man] * (1 - x) + t[woman] * x
        return _sing(model, text, notes, "M2", transpose, seed, tempo, word_notes)
    finally:
        for t, k in zip(tables, kept):
            t[man] = k


def _sing(model, text, notes, voice, transpose, seed=0, tempo=TEMPO, word_notes=None):
    c = model.config
    fps = c.sample_rate / c.hop                         # frames a second
    beat = 60 / tempo * fps                             # frames a beat
    phones = phonemize(text)
    ids = phones.ids
    tokens = torch.tensor([ids])
    stress = torch.tensor([phones.stress])
    lengths = torch.tensor([len(ids)])
    speaker = torch.tensor([c.speakers.index(voice)])
    hidden, mask = model.encode(tokens, stress, lengths, speaker)
    guessed = model.predict_durations(hidden, mask, tokens, 1.0)[0].tolist()

    vowels = [i for i, t in enumerate(ids) if bool(model.vowel_tokens[t])]
    if len(vowels) != len(notes):
        # Fitted word by word when we know each word's notes (VoxBox's
        # syllables), so a word with an extra vowel doesn't push the rest out.
        word_of, word, gap = [], 0, False
        for i, t in enumerate(ids):
            sym = SYMBOLS[t]
            if sym in PAUSES or sym.startswith("<"):
                gap = True
                continue
            if gap and word_of:
                word += 1
            gap = False
            word_of.append((i, word))
        vowel_words = [w for i, w in word_of if i in vowels]
        words = word_of[-1][1] + 1 if word_of else 0
        if word_notes and len(word_notes) == words and sum(word_notes) == len(notes):
            fitted, at = [], 0
            for w, count in enumerate(word_notes):
                mine = notes[at:at + count]
                at += count
                want = vowel_words.count(w)
                if want and not mine:           # no note of its own: share the one before
                    mine = [list(fitted[-1])] if fitted else [list(notes[0])]
                fitted += fit_notes(mine, want) if want else []
            notes = fitted
            how = "word by word"
        else:
            notes = fit_notes(notes, len(vowels))
            how = "by the longest note"
        print(f"  note: {len(vowels)} vowels for {sum(word_notes) if word_notes else len(notes)} notes in \"{text}\": fitted {how}")
    start = [round((LEAD_BEATS + n[0]) * beat) for n in notes]
    end = [round((LEAD_BEATS + n[0] + n[2]) * beat) for n in notes]

    def is_phone(i):
        return SYMBOLS[ids[i]] not in PAUSES and not SYMBOLS[ids[i]].startswith("<")

    dur = [0] * len(ids)
    # Before the first vowel: its consonants as guessed, the rest silence.
    lead = [i for i in range(vowels[0]) if is_phone(i)]
    for i in lead:
        dur[i] = guessed[i]
    dur[0] += max(0, start[0] - sum(dur))
    at = sum(dur)
    for k, v in enumerate(vowels):
        last = k + 1 == len(vowels)
        between = range(v + 1, len(ids) if last else vowels[k + 1])
        consonants = sum(guessed[i] for i in between if is_phone(i))
        if last:
            dur[v] = max(3, end[k] - at - consonants)
        else:
            rest = max(0, start[k + 1] - end[k])
            pause = next((i for i in between if SYMBOLS[ids[i]] in {",", ".", "?", "!", ";", ":"}), None)
            held = start[k + 1] - at - consonants - (rest if pause is not None else 0)
            dur[v] = max(3, held)
            if pause is not None:
                dur[pause] = rest
        at += dur[v]
        for i in between:
            if is_phone(i):
                dur[i] = guessed[i]
                at += dur[i]
            elif dur[i]:
                at += dur[i]
    # The song's timing, frame by frame (dur), and what tiny-voca is shown
    # (shown): a vowel no longer than it learned. It was trained on speech,
    # where a vowel lasts about a tenth of a second; shown a long one, it
    # treats it as a phrase's end and lets the voice fade into breath (heard
    # as a whisper on held notes). So each long vowel is made short, then its
    # steady middle is held for the rest of the note, as a singer holds a
    # vowel: the start and the end (into the next sound) stay as made.
    shown = [min(d, HELD_MOST) if i in vowels else d for i, d in enumerate(dur)]

    def stretch(hold_at):
        """Each frame of the song: which frame made. hold_at(i, first, count)
        picks the frame of vowel i to hold, from those made for it."""
        index, held, made = [], [], 0
        for i, (d, m) in enumerate(zip(dur, shown)):
            if d == m:
                index += range(made, made + m)
                held += [False] * m
            else:
                # Its start as made, the held frame for as long as the note
                # needs, then only its last few frames into the next sound:
                # the frames between are tiny-voca already fading the vowel.
                h = hold_at(i, made, m)
                tail = list(range(max(h + 1, made + m - RELEASE), made + m))
                hold = d - (h - made) - len(tail)
                index += list(range(made, h)) + [h] * hold + tail
                held += [False] * (h - made) + [True] * hold + [False] * len(tail)
            made += m
        return index, held

    index, held = stretch(lambda i, first, count: first + count // 2)
    n = len(index)
    durations = torch.tensor([dur])
    ends = durations.cumsum(1)[0]
    owner = torch.searchsorted(ends, torch.arange(n), right=True).clamp(max=len(ids) - 1)

    # Each frame's note: its vowel's, or the next vowel's for a consonant.
    note_of = []
    for f in range(n):
        o = int(owner[f])
        k = next((j for j, v in enumerate(vowels) if v >= o), len(vowels) - 1)
        note_of.append(k)
    target = [log_pitch(model, notes[k][1] + transpose) for k in note_of]
    pitch = []
    p = target[0]
    for f, t in enumerate(target):                      # a short glide, about 30 ms
        p += (t - p) * 0.35
        pitch.append(p)
    # Vibrato on held vowels after a quarter second: 5.5 a second, a third of a semitone.
    for k, v in enumerate(vowels):
        first = int(ends[v - 1]) if v else 0
        for f in range(first, int(ends[v])):
            held = (f - first) / fps
            if held > 0.25:
                depth = min(1.0, (held - 0.25) / 0.2) * 0.33 * 0.0578
                pitch[f] += depth * math.sin(2 * math.pi * 5.5 * held)
    pitch = torch.tensor([pitch])

    # tiny-voca makes the short version, with the song's pitch where it's heard.
    frames, frame_mask, made_lengths = model.expand(hidden, torch.tensor([shown]), mask, speaker)
    prosody_hidden, prosody = model.predict_prosody(frames, frame_mask)
    first_use = {}
    for f, j in enumerate(index):
        first_use.setdefault(j, f)
    near, last = [], 0                                  # a frame not heard takes its neighbour's pitch
    for j in range(frames.shape[1]):
        last = first_use.get(j, last)
        near.append(last)
    made_pitch = torch.tensor([[float(pitch[0, f]) for f in near]], dtype=prosody.dtype)
    made_owner = torch.searchsorted(torch.tensor([shown]).cumsum(1)[0], torch.arange(frames.shape[1]),
                                    right=True).clamp(max=len(ids) - 1)
    vowel_frame = model.vowel_tokens[tokens].gather(1, made_owner[None]) & frame_mask
    voiced = torch.where(vowel_frame, prosody[..., 1].clamp_min(2.0), prosody[..., 1])
    prosody = torch.cat((made_pitch[..., None], voiced[..., None], prosody[..., 2:]), dim=-1) * frame_mask[..., None]
    acoustic = model.decode(prosody_hidden, model.hard_prosody(prosody), frame_mask)
    # The frame held is the vowel's clearest: the most voice against breath,
    # away from its edges. ("Heart" and "start" glide from "ah" into an r; the
    # middle is already on its way, half breath.)
    voice_level = model.vocoder.harmonic(acoustic)[0, :, 0]
    breath_level = model.vocoder.noise(acoustic)[0, :, 0]
    clear = (voice_level - breath_level).tolist()

    def clearest(i, first, count):
        lo, hi = first + max(1, count // 4), first + count - max(2, count // 4)
        return max(range(lo, max(lo + 1, hi)), key=lambda f: clear[f])

    index, held = stretch(clearest)
    # Then stretched to the song's timing, and sounded at the song's pitch.
    acoustic = acoustic[:, torch.tensor(index)]
    frame_lengths = torch.tensor([n])
    noise = torch.randn(n * c.hop, generator=torch.Generator().manual_seed(seed))
    # Less breath while a note is held: a sung tone, not a sigh. Eased in and
    # out over a few frames.
    calm = torch.tensor([HELD_BREATH if h else 1.0 for h in held])
    calm = torch.nn.functional.avg_pool1d(calm[None, None], 5, 1, 2, count_include_pad=False)[0, 0]
    noise = (noise.view(n, c.hop) * calm[:, None]).reshape(1, -1)
    hz = model.frequency(pitch.to(acoustic.dtype))
    audio = model.vocoder(acoustic, hz, frame_lengths, noise=noise)
    sing.last_hz = hz[0]                                # the pitch, a frame at a time, for vocode()
    lead_samples = start[0] * c.hop
    return audio[0, :int(frame_lengths[0]) * c.hop], lead_samples


@torch.no_grad()
def vocode(model, audio, hz, amount, bands=20, seed=0):
    """A little robot: a channel vocoder, as early 80s records had. The
    voice's shape, band by band, is laid onto a synth buzz playing its own
    notes (hz, a frame at a time), with a little noise in the buzz so its
    S and T come through; then mixed with the voice itself (amount 0: the
    voice alone, 1: the vocoder alone)."""
    if amount <= 0:
        return audio
    c = model.config
    from tiny_voca.model import pulse_train
    n = len(audio)
    frames = (n + c.hop - 1) // c.hop
    f = hz[:frames]
    if len(f) < frames:
        f = torch.cat((f, f[-1:].expand(frames - len(f))))
    buzz = pulse_train(f[None], c.sample_rate, c.hop)[0][:n]
    buzz = buzz + 0.15 * torch.randn(n, generator=torch.Generator().manual_seed(seed))
    fft, hop = 1024, 256
    window = torch.hann_window(fft)
    voice = torch.stft(audio, fft, hop, window=window, return_complex=True)
    carrier = torch.stft(buzz, fft, hop, window=window, return_complex=True)
    # Bands spaced as the ear spaces them, 80 Hz to 9 kHz.
    freq = torch.linspace(0, c.sample_rate / 2, fft // 2 + 1)
    edges = torch.exp(torch.linspace(math.log(80), math.log(9000), bands + 1))
    gain = torch.zeros_like(voice.real)
    for b in range(bands):
        band = (freq >= edges[b]) & (freq < edges[b + 1])
        if not band.any():
            continue
        v = voice[band].abs().pow(2).mean(0)
        k = carrier[band].abs().pow(2).mean(0)
        g = torch.sqrt(v / (k + 1e-9))
        g = torch.nn.functional.avg_pool1d(g[None, None], 3, 1, 1, count_include_pad=False)[0, 0]  # about 30 ms smoothing
        gain[band] = g
    robot = torch.istft(carrier * gain, fft, hop, window=window, length=n)
    robot = robot * (audio.norm() / max(float(robot.norm()), 1e-9))
    return audio * (1 - amount) + robot * amount


@torch.no_grad()
def say(model, text, voice):
    c = model.config
    phones = phonemize(text)
    audio, lengths, _ = model.synthesize(torch.tensor([phones.ids]), torch.tensor([phones.stress]),
                                         torch.tensor([len(phones.ids)]),
                                         torch.tensor([c.speakers.index(voice)]))
    return audio[0, :int(lengths[0])]


def save(path, audio, rate):
    peak = float(audio.abs().max()) or 1.0
    audio = (audio / max(peak, 1.0) * 0.95).clamp(-1, 1)
    data = (audio * 32767).round().to(torch.int16).numpy().tobytes()
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(data)
    print(f"  {path}: {len(audio) / rate:.1f} s")


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--weights", type=Path, default=Path("weights"))
    a.add_argument("--out", type=Path, default=Path("out"))
    args = a.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    checkpoint = args.weights / "tiny-voca.pt"
    match_frontend(checkpoint)
    model = load_model(checkpoint)
    rate = model.config.sample_rate
    line_samples = round(8 * 60 / TEMPO * rate)        # each line takes two bars
    # His notes sit low (VoxBox's range); the woman's voice sings them an octave up.
    for voice, transpose in (("M2", 0), ("F2", 12)):
        print(f"{voice}: singing")
        whole = torch.zeros(line_samples * len(CHORUS) + rate * 2)
        for k, (words, notes) in enumerate(CHORUS):
            audio, lead = sing(model, words, notes, voice, transpose, seed=k)
            at = k * line_samples + round(rate * 0.5) - lead
            piece = audio[max(0, -at):]
            at = max(0, at)
            piece = piece[:len(whole) - at]
            whole[at:at + len(piece)] += piece
        save(args.out / f"sung-{voice}.wav", whole, rate)
        print(f"{voice}: speaking")
        spoken = torch.cat([torch.cat((say(model, w, voice), torch.zeros(rate // 3))) for w, _ in CHORUS])
        save(args.out / f"spoken-{voice}.wav", spoken, rate)


if __name__ == "__main__":
    main()
