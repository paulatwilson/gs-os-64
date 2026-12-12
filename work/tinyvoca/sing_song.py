"""sing_song.py: tiny-voca singing a whole Tinker song, over its backing.
A one-off experiment for VoxBox (GS/OS 64), not part of GS/OS.

The song comes as tools/promo/song.js writes it (tempo, the parts, and
each line's words with its notes, in beats from the song's start); the
backing is that song played by tools/promo/song.c with its lines taken
out. Each line is sung by tiny-voca (sing_test.sing: one note a vowel)
and laid in at its beat, then the two are mixed.

    python sing_song.py --song S.song --backing B.wav --out MIX.wav \
        [--voice M2|F2|duet] [--transpose N] [--voice-gain G] [--reverb R]

duet: each line by whoever the song says sings it (a "who" line after it:
man, woman or both); the man as written, the woman an octave up.
"""
import argparse
import wave
from pathlib import Path

import torch
import torch.nn.functional as F

from tiny_voca.infer import load_model, match_frontend
from sing_test import blend_of, sing, vocode


def read_song(path):
    tempo, lines = 120.0, []
    for raw in open(path, encoding="utf-8"):
        raw = raw.rstrip("\n")
        if raw.startswith("tempo "):
            tempo = float(raw[6:])
        elif raw.startswith("line "):
            lines.append([raw[5:], [], "both"])
        elif raw.startswith("who ") and lines:
            lines[-1][2] = raw[4:].strip()
        elif raw.startswith("sung ") and lines:
            at, length, pitch = (float(v) for v in raw[5:].split())
            lines[-1][1].append([at, int(round(pitch)), length])
    return tempo, lines


def reverb(dry, rate, seconds=1.8, predelay=0.025, seed=7):
    """A room's tail, from a made-up impulse: noise dying away (by 60 dB in
    `seconds`), darker as it dies, after a short gap. Convolved by FFT."""
    n = int(seconds * rate)
    t = torch.arange(n) / rate
    g = torch.Generator().manual_seed(seed)
    tail = torch.randn(n, generator=g) * torch.pow(10.0, -3 * t / seconds)
    # Darker as it goes: a one-pole low-pass whose corner falls from 8 kHz to 1.5 kHz.
    out, y = torch.zeros(n), 0.0
    corner = 8000 * torch.pow(1500 / 8000, t / seconds)
    k = 1 - torch.exp(-2 * torch.pi * corner / rate)
    tail_l, k_l = tail.tolist(), k.tolist()
    vals = []
    for x, a in zip(tail_l, k_l):
        y += (x - y) * a
        vals.append(y)
    impulse = torch.cat((torch.zeros(int(predelay * rate)), torch.tensor(vals)))
    impulse = impulse / impulse.norm()
    size = 1 << (len(dry) + len(impulse)).bit_length()
    wet = torch.fft.irfft(torch.fft.rfft(dry, size) * torch.fft.rfft(impulse, size), size)[:len(dry)]
    return wet


def read_syllables(path):
    """VoxBox's syllables in each word of each line (song.c writes them)."""
    found = {}
    if path and Path(path).exists():
        for raw in open(path, encoding="utf-8"):
            words, _, counts = raw.rstrip("\n").partition("\t")
            found[words] = [int(c) for c in counts.split()]
    return found


def read_wav(path):
    with wave.open(str(path)) as w:
        rate, n, ch = w.getframerate(), w.getnframes(), w.getnchannels()
        data = torch.frombuffer(bytearray(w.readframes(n)), dtype=torch.int16).float() / 32768
    return data.view(-1, ch).mean(1), rate


def write_wav(path, audio, rate):
    data = (audio.clamp(-1, 1) * 32767).round().to(torch.int16).numpy().tobytes()
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(data)


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--weights", type=Path, default=Path("tiny-voca/weights"))
    a.add_argument("--song", type=Path, required=True)
    a.add_argument("--backing", type=Path, required=True)
    a.add_argument("--syllables", type=Path, help="VoxBox's syllables per word (song.c's SYLLABLES file)")
    a.add_argument("--out", type=Path, required=True)
    a.add_argument("--voice", default="M2", help='M2, F2, duet, or blend:X (X of the way from him to her, 0 to 1)')
    a.add_argument("--transpose", type=int, default=None, help="semitones (default: 0 for M2, 12 for F2)")
    a.add_argument("--voice-gain", type=float, default=1.0, help="the voice against the backing (1: as loud)")
    a.add_argument("--woman-gain", type=float, default=1.3, help="in a duet, the woman against the man (1.3: about 2 dB up)")
    a.add_argument("--robot", type=float, default=0.0, help="a vocoder over the voice, 0 (none) to 1 (all vocoder)")
    a.add_argument("--reverb", type=float, default=0.0, help="the voice's room, 0 (none) to 1 (as loud as the voice)")
    args = a.parse_args()
    def transpose_of(voice):
        if args.transpose is not None and args.voice != "duet":
            return args.transpose
        x = blend_of(voice)
        if x is not None:
            return 12 if x >= 0.5 else 0     # whole octaves only: anything else leaves the key
        return 12 if voice == "F2" else 0

    checkpoint = args.weights / "tiny-voca.pt"
    match_frontend(checkpoint)
    model = load_model(checkpoint)
    tempo, lines = read_song(args.song)
    syllables = read_syllables(args.syllables)
    backing, rate = read_wav(args.backing)
    voice = torch.zeros(len(backing) + rate * 4)
    seconds = 60 / tempo
    for k, (words, notes, who) in enumerate(lines):
        first = notes[0][0]
        relative = [[n[0] - first, n[1], n[2]] for n in notes]
        if args.voice != "duet":
            singers = [args.voice]
        else:
            singers = {"man": ["M2"], "woman": ["F2"]}.get(who, ["M2", "F2"])
        for singer in singers:
            audio, lead = sing(model, words, relative, singer, transpose_of(singer), seed=k, tempo=tempo,
                               word_notes=syllables.get(words))
            audio = vocode(model, audio, sing.last_hz, args.robot, seed=k)
            # tiny-voca sings at 24,000 a second; the backing is at `rate`.
            scale = rate / model.config.sample_rate
            audio = F.interpolate(audio[None, None], scale_factor=scale, mode="linear", align_corners=False)[0, 0]
            if args.voice == "duet" and singer == "F2":
                audio = audio * args.woman_gain
            if len(singers) > 1:
                audio = audio * 0.75             # two together, not twice as loud
            at = round(first * seconds * rate - lead * scale)
            piece = audio[max(0, -at):]
            at = max(0, at)
            piece = piece[:len(voice) - at]
            voice[at:at + len(piece)] += piece
        print(f"  {first:6.1f} beats  {'+'.join(singers):6} {words}")
    voice = voice[:len(backing)]
    if args.reverb > 0:
        wet = reverb(voice, rate)
        voice = voice + wet * (args.reverb * float(voice.norm()) / max(float(wet.norm()), 1e-9))

    # The voice as loud as the backing (times --voice-gain), by their loudness
    # where both sound; then a gentle limit, so peaks lean over, not clip.
    both = (voice.abs() > 1e-4)
    level = lambda x: float(x[both].pow(2).mean().sqrt()) if both.any() else 1.0
    voice = voice * (level(backing) / max(level(voice), 1e-9)) * args.voice_gain
    mix = backing + voice
    mix = mix / (1 + mix.abs() * 0.6)
    mix = mix * (0.95 / max(float(mix.abs().max()), 1e-9))
    write_wav(args.out, mix, rate)
    write_wav(args.out.with_name(args.out.stem + "-voice.wav"), voice * (0.95 / max(float(voice.abs().max()), 1e-9)), rate)
    print(f"  {args.out}: {len(mix) / rate:.1f} s (and the voice alone beside it)")


if __name__ == "__main__":
    main()
