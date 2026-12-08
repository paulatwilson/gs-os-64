"""A small 80s synth studio in numpy.

Songs are written as notes (bars and beats), rendered with our own synth
voices (detuned saws, pulse bass, FM bells, gated-reverb drums) and also
saved as standard MIDI files, so the same music can be opened in any DAW.
"""
import numpy as np
from scipy import signal
import mido, wave, os

SR = 44100
rng = np.random.default_rng(64)

NAMES = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}


def pitch(n):
    k = NAMES[n[0]]
    i = 1
    while i < len(n) and n[i] in '#b':
        k += 1 if n[i] == '#' else -1
        i += 1
    return 12 * (int(n[i:]) + 1) + k


def hz(p):
    return 440.0 * 2 ** ((p - 69) / 12)


QUAL = {'': (0, 4, 7), 'm': (0, 3, 7), '7': (0, 4, 7, 10), 'm7': (0, 3, 7, 10), 'maj7': (0, 4, 7, 11),
        'sus4': (0, 5, 7), 'sus2': (0, 2, 7), 'add9': (0, 4, 7, 14), 'm9': (0, 3, 7, 10, 14),
        'maj9': (0, 4, 7, 11, 14), '6': (0, 4, 7, 9), '5': (0, 7, 12)}


def chord(name, octave=3):
    i = 2 if len(name) > 1 and name[1] in '#b' else 1
    root = pitch(name[:i] + str(octave))
    return root, QUAL[name[i:]]

# ---------------------------------------------------------------- oscillators


def _blep(t, dt):
    out = np.zeros_like(t)
    m = t < dt
    x = t[m] / dt[m]
    out[m] = x + x - x * x - 1
    m2 = t > 1 - dt
    x = (t[m2] - 1) / dt[m2]
    out[m2] = x * x + x + x + 1
    return out


def phase(f, n, ph0=0.0):
    f = np.broadcast_to(np.asarray(f, float), (n,))
    inc = f / SR
    return (ph0 + np.cumsum(inc)) % 1.0, inc


def saw(f, n, ph0=None):
    ph0 = rng.random() if ph0 is None else ph0
    t, dt = phase(f, n, ph0)
    return 2 * t - 1 - _blep(t, dt)


def square(f, n, width=0.5, ph0=None):
    ph0 = rng.random() if ph0 is None else ph0
    t, dt = phase(f, n, ph0)
    t2 = (t + (1 - width)) % 1.0
    s1 = 2 * t - 1 - _blep(t, dt)
    s2 = 2 * t2 - 1 - _blep(t2, dt)
    return (s1 - s2) * 0.5


def tri(f, n):
    t, _ = phase(f, n, 0.0)
    return 2 * np.abs(2 * t - 1) - 1


def sine(f, n, ph0=0.0):
    t, _ = phase(f, n, ph0)
    return np.sin(2 * np.pi * t)


def adsr(n, a, d, s, r, gate):
    """gate in samples (note held); total n includes release."""
    env = np.zeros(n)
    a_n, d_n, g = int(a * SR) + 1, int(d * SR) + 1, min(int(gate), n)
    i = np.arange(n)
    env = np.where(i < a_n, i / a_n, s + (1 - s) * np.exp(-(i - a_n) / max(d_n, 1) * 3))
    held = env[g - 1] if g > 0 else 0
    rel = i >= g
    env[rel] = held * np.exp(-(i[rel] - g) / max(r * SR, 1) * 5)
    return env


def lp(x, cut, q=0.7):
    cut = min(cut, SR * 0.45)
    sos = signal.butter(2, cut, 'low', fs=SR, output='sos')
    return signal.sosfilt(sos, x)


def hp(x, cut):
    sos = signal.butter(2, cut, 'high', fs=SR, output='sos')
    return signal.sosfilt(sos, x)


def bp(x, lo, hi):
    sos = signal.butter(2, [lo, hi], 'band', fs=SR, output='sos')
    return signal.sosfilt(sos, x)


def sweep_lp(x, env, lo, hi):
    """Envelope-swept low-pass, by crossfading a few fixed filters."""
    cuts = np.geomspace(lo, hi, 5)
    outs = [lp(x, c) for c in cuts]
    pos = np.clip(env, 0, 1) * 4
    out = np.zeros_like(x)
    for k in range(4):
        w = np.clip(1 - np.abs(pos - k - 0.5) * 1.0, 0, 1)
        m = (pos >= k) & (pos <= k + 1)
        frac = pos - k
        out = np.where(m, outs[k] * (1 - frac) + outs[k + 1] * frac, out)
    return out

# ---------------------------------------------------------------- voices
# Each voice: f(p, dur_seconds, vel) -> stereo array (n, 2)


def _st(x, pan=0.0):
    l = np.cos((pan + 1) * np.pi / 4)
    r = np.sin((pan + 1) * np.pi / 4)
    return np.stack([x * l, x * r], 1)


def pad(p, dur, vel, bright=2600, rel=0.9):
    n = int((dur + rel) * SR)
    f = hz(p)
    l = sum(saw(f * 2 ** (c / 1200), n) for c in (-11, 4, 14)) / 3
    r = sum(saw(f * 2 ** (c / 1200), n) for c in (-14, -3, 11)) / 3
    env = adsr(n, 0.25, 0.6, 0.8, rel, dur * SR)
    l, r = lp(l, bright), lp(r, bright)
    return np.stack([l * env, r * env], 1) * vel * 0.22


def strings(p, dur, vel):
    return pad(p, dur, vel, bright=4200, rel=0.6)


def brass(p, dur, vel):
    """Stabby 80s synth brass: saws with a filter blip."""
    n = int((dur + 0.25) * SR)
    f = hz(p)
    x = (saw(f, n) + saw(f * 1.004, n) + saw(f * 0.997, n)) / 3
    fe = adsr(n, 0.02, 0.18, 0.45, 0.2, dur * SR)
    x = sweep_lp(x, fe, 600, 6000)
    env = adsr(n, 0.01, 0.2, 0.75, 0.2, dur * SR)
    return _st(x * env * vel * 0.4)


def bass(p, dur, vel):
    n = int((dur + 0.06) * SR)
    f = hz(p)
    x = saw(f, n) * 0.6 + square(f * 0.5, n) * 0.5
    fe = adsr(n, 0.002, 0.14, 0.15, 0.05, dur * SR)
    x = sweep_lp(x, fe, 180, 2600)
    env = adsr(n, 0.003, 0.25, 0.7, 0.05, dur * SR)
    return _st(np.tanh(x * env * 1.6) * vel * 0.55)


def soft_bass(p, dur, vel):
    n = int((dur + 0.1) * SR)
    f = hz(p)
    x = sine(f, n) * 0.8 + tri(f, n) * 0.3
    env = adsr(n, 0.01, 0.4, 0.6, 0.1, dur * SR)
    return _st(x * env * vel * 0.6)


def arp(p, dur, vel, pan=0.0):
    n = int((dur + 0.12) * SR)
    f = hz(p)
    x = square(f, n, 0.3) * 0.7 + saw(f * 1.003, n) * 0.3
    fe = adsr(n, 0.001, 0.09, 0.0, 0.05, dur * SR)
    x = sweep_lp(x, fe, 900, 7000)
    env = adsr(n, 0.001, 0.12, 0.25, 0.08, dur * SR)
    return _st(x * env * vel * 0.28, pan)


def lead(p, dur, vel):
    n = int((dur + 0.35) * SR)
    f = hz(p)
    t = np.arange(n) / SR
    vib = 1 + 0.006 * np.sin(2 * np.pi * 5.6 * t) * np.clip((t - 0.25) / 0.3, 0, 1)
    x = saw(f * vib, n) * 0.55 + square(f * vib * 1.002, n, 0.5) * 0.45
    x = lp(x, 5200)
    env = adsr(n, 0.008, 0.25, 0.75, 0.3, dur * SR)
    return _st(x * env * vel * 0.36)


def fm(p, dur, vel, ratio=3.5, index=2.4, decay=1.2, rel=0.6, gain=0.32):
    """Two-operator FM: an 80s electric piano or bell."""
    n = int((dur + rel) * SR)
    f = hz(p)
    t = np.arange(n) / SR
    ienv = index * np.exp(-t / (decay * 0.35))
    mod = np.sin(2 * np.pi * f * ratio * t)
    x = np.sin(2 * np.pi * f * t + ienv * mod)
    x += 0.25 * np.sin(2 * np.pi * f * 2 * t + ienv * 0.3 * mod)       # a little shine
    env = np.exp(-t / decay) * adsr(n, 0.003, 0.1, 1.0, rel, dur * SR)
    return _st(x * env * vel * gain)


def epiano(p, dur, vel):
    return fm(p, dur, vel, ratio=1.0, index=1.6, decay=1.4, rel=0.4, gain=0.26)


def bell(p, dur, vel):
    return fm(p, dur, vel, ratio=3.5, index=3.0, decay=1.6, rel=1.2, gain=0.3)


def chip_sq(p, dur, vel, width=0.25):
    """Arcade voice: a raw pulse with a little blip of vibrato."""
    n = int((dur + 0.02) * SR)
    f = hz(p)
    t = np.arange(n) / SR
    x = square(f * (1 + 0.004 * np.sin(2 * np.pi * 6 * t)), n, width, 0.0)
    env = adsr(n, 0.002, 0.1, 0.7, 0.02, dur * SR)
    return _st(x * env * vel * 0.2)


def chip_tri(p, dur, vel):
    n = int((dur + 0.02) * SR)
    x = tri(hz(p), n)
    env = adsr(n, 0.002, 0.05, 0.95, 0.02, dur * SR)
    return _st(x * env * vel * 0.4)

# ---------------------------------------------------------------- drums


def kick(vel=1.0):
    n = int(0.45 * SR)
    t = np.arange(n) / SR
    f = 48 + 110 * np.exp(-t / 0.035)
    x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.22)
    x += hp(rng.standard_normal(n), 3000) * np.exp(-t / 0.004) * 0.3
    return _st(np.tanh(x * 1.6) * vel * 0.75)


def snare_dry(vel=1.0):
    n = int(0.3 * SR)
    t = np.arange(n) / SR
    noise = bp(rng.standard_normal(n), 1200, 9000) * np.exp(-t / 0.09)
    tone = np.sin(2 * np.pi * 190 * t) * np.exp(-t / 0.05)
    return (noise * 0.7 + tone * 0.6) * vel


def tom(p, vel=1.0):
    n = int(0.5 * SR)
    t = np.arange(n) / SR
    f0 = hz(p)
    f = f0 * (1 + 0.6 * np.exp(-t / 0.04))
    x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.22)
    x += bp(rng.standard_normal(n), 300, 3000) * np.exp(-t / 0.02) * 0.2
    return x * vel * 0.7


def hat(vel=1.0, open_=False):
    n = int((0.35 if open_ else 0.06) * SR)
    t = np.arange(n) / SR
    x = hp(rng.standard_normal(n), 8000) * np.exp(-t / (0.12 if open_ else 0.015))
    return _st(x * vel * 0.22, 0.25)


def clap(vel=1.0):
    n = int(0.25 * SR)
    t = np.arange(n) / SR
    e = sum(np.exp(-np.clip(t - d, 0, None) / 0.008) * (t >= d) for d in (0, 0.011, 0.022))
    e += np.exp(-np.clip(t - 0.03, 0, None) / 0.07) * (t >= 0.03)
    x = bp(rng.standard_normal(n), 900, 5000) * e
    return x * vel * 0.6


def crash(vel=1.0, length=2.4):
    n = int(length * SR)
    t = np.arange(n) / SR
    x = hp(rng.standard_normal((n, 2)).T, 4500).T * np.exp(-t / (length * 0.32))[:, None]
    return x * vel * 0.28


def rim(vel=1.0):
    n = int(0.06 * SR)
    t = np.arange(n) / SR
    x = bp(rng.standard_normal(n), 1500, 6000) * np.exp(-t / 0.006) + np.sin(2 * np.pi * 820 * t) * np.exp(-t / 0.01)
    return _st(x * vel * 0.3, -0.2)


def noise_riser(length):
    n = int(length * SR)
    t = np.linspace(0, 1, n)
    x = rng.standard_normal((n, 2))
    lo = hp(x.T, 500).T
    hi = hp(x.T, 5000).T
    x = lo * (1 - t[:, None]) + hi * t[:, None]
    return x * (t ** 2)[:, None] * 0.35

# ---------------------------------------------------------------- effects


def reverb_ir(length, decay, seed=1, bright=6000):
    r = np.random.default_rng(seed)
    n = int(length * SR)
    t = np.arange(n) / SR
    ir = r.standard_normal((n, 2)) * np.exp(-t / decay)[:, None]
    ir = lp(ir.T, bright).T
    ir[:int(0.012 * SR)] *= np.linspace(0, 1, int(0.012 * SR))[:, None]
    return ir / np.sqrt((ir ** 2).sum(0))


def convolve(x, ir):
    return np.stack([signal.fftconvolve(x[:, c], ir[:, c])[:len(x)] for c in (0, 1)], 1)


def gated_snare(vel=1.0, gate=0.26):
    """The Phil Collins snare: a big room, cut off hard."""
    dry = snare_dry(vel)
    room = reverb_ir(1.2, 0.5, seed=9, bright=7000)
    n = int(0.6 * SR)
    x = np.zeros((n, 2))
    x[:len(dry)] += dry[:, None]
    wet = convolve(x, room) * 3.2
    g = np.ones(n)
    gi = int(gate * SR)
    g[gi:] = 0
    g[gi - 400:gi] = np.linspace(1, 0, 400)
    return (x * 0.7 + wet * g[:, None]) * 0.55


def delay(x, beats_t, feedback=0.35, mix=0.25, pingpong=True):
    d = int(beats_t * SR)
    out = np.zeros_like(x)
    tap = x.copy()
    for i in range(1, 6):
        tap = np.roll(tap, d, 0)
        tap[:d] = 0
        tap = tap * feedback
        if pingpong:
            tap = tap[:, ::-1]
        out += tap
    return x + lp(out.T, 4500).T * mix / feedback


def chorus(x, depth=0.003, rate=0.6, mix=0.5):
    n = len(x)
    t = np.arange(n) / SR
    out = np.zeros_like(x)
    for c, ph in ((0, 0), (1, np.pi / 2)):
        d = (0.008 + depth * (1 + np.sin(2 * np.pi * rate * t + ph)) / 2) * SR
        idx = np.arange(n) - d
        i0 = np.clip(idx.astype(int), 0, n - 1)
        fr = idx - np.floor(idx)
        i1 = np.clip(i0 + 1, 0, n - 1)
        out[:, c] = x[i0, c] * (1 - fr) + x[i1, c] * fr
    return x * (1 - mix) + out * mix

# ---------------------------------------------------------------- songs


class Song:
    """Parts are lists of (beat, beats, pitch, vel). Drums are (beat, name, vel)."""

    def __init__(self, title, bpm, bars, beats=4):
        self.title, self.bpm, self.beats = title, bpm, beats
        self.bars = bars
        self.parts = {}
        self.drums = []
        self.fx = []           # (beat, array) one-offs: risers, crashes
        self.tail = 2.5         # seconds after the last bar
        self.mix = {}

    @property
    def spb(self):
        return 60.0 / self.bpm

    def part(self, name, voice, gain=1.0, send=0.25, dly=0.0, cho=0.0, pan=0.0, midi=(0, 0)):
        self.parts[name] = dict(voice=voice, gain=gain, send=send, dly=dly, cho=cho, pan=pan, notes=[], midi=midi)

    def note(self, part, beat, beats, p, vel=0.9):
        if isinstance(p, str):
            p = pitch(p)
        self.parts[part]['notes'].append((beat, beats, p, vel))

    def melody(self, part, bar, text, octave=0, vel=0.9):
        b = bar * self.beats
        for tok in text.replace('|', ' ').split():
            nm, ln = tok.split(':')
            ln = float(ln)
            if nm != 'r':
                v = vel
                if nm.endswith('!'):
                    nm, v = nm[:-1], min(1.0, vel * 1.15)
                self.note(part, b, ln, pitch(nm) + 12 * octave, v)
            b += ln

    def chords(self, part, bar, prog, beats_each=None, octave=3, vel=0.8, inv=True):
        """prog: 'D Bm G A' one per bar, or 'G/2 A/2' for half bars."""
        b = bar * self.beats
        for tok in prog.split():
            nm, _, ln = tok.partition('/')
            ln = float(ln) if ln else (beats_each or self.beats)
            root, q = chord(nm, octave)
            ps = [root + i for i in q]
            if inv:   # keep voicings close around D4
                ps = [p - 12 if p > pitch('A4') else p for p in ps]
                ps = sorted(p + 12 if p < pitch('D3') else p for p in ps)
            for p in ps:
                self.note(part, b, ln, p, vel)
            b += ln

    def drum(self, bar, pattern, vel=1.0, steps=16):
        """pattern: {'k': 'x...x...', 's': ..., 'h': ..., 'o': ..., 'c': ...}"""
        for name, pat in pattern.items():
            for i, ch in enumerate(pat.replace(' ', '')):
                if ch in 'xX':
                    v = vel * (1.0 if ch == 'X' else 0.82)
                    self.drums.append((bar * self.beats + i * self.beats / steps, name, v))

    # -------------------------------------------------------- rendering

    def seconds(self, beat):
        return beat * self.spb

    def render(self):
        total = self.seconds(self.bars * self.beats) + self.tail
        n = int(total * SR)
        busses = {}
        dry = np.zeros((n, 2))
        rev_send = np.zeros((n, 2))
        for name, pt in self.parts.items():
            buf = np.zeros((n, 2))
            for beat, ln, p, vel in pt['notes']:
                s = int(self.seconds(beat) * SR)
                if s >= n:
                    continue
                v = pt['voice'](p, self.seconds(ln), vel)
                e = min(n, s + len(v))
                buf[s:e] += v[:e - s]
            if pt['cho']:
                buf = chorus(buf, mix=pt['cho'])
            if pt['dly']:
                buf = delay(buf, self.spb * pt['dly'], mix=0.3)
            if pt['pan']:
                buf = buf * np.array([1 - max(0, pt['pan']), 1 + min(0, pt['pan'])])
            buf *= pt['gain']
            dry += buf
            rev_send += buf * pt['send']
        dkit = {'k': kick, 'h': hat, 'c': clap, 'r': rim}
        for beat, name, vel in self.drums:
            s = int(self.seconds(beat) * SR)
            if name == 's':
                v = gated_snare(vel)
            elif name == 'o':
                v = hat(vel, True)
            elif name == 'C':
                v = crash(vel)
            elif name in ('t1', 't2', 't3'):
                tp = {'t1': 'A3', 't2': 'E3', 't3': 'A2'}[name]
                v = _st(tom(pitch(tp), vel), {'t1': -0.4, 't2': 0, 't3': 0.4}[name])
            elif name == 'c':
                v = _st(clap(vel))
            else:
                v = dkit[name](vel)
            if v.ndim == 1:
                v = _st(v)
            e = min(n, s + len(v))
            if s < n:
                dry[s:e] += v[:e - s] * self.mix.get('drums', 1.0)
                if name in ('s', 'c', 't1', 't2', 't3'):
                    rev_send[s:e] += v[:e - s] * 0.12
        for beat, arr in self.fx:
            s = int(self.seconds(beat) * SR)
            e = min(n, s + len(arr))
            if s < n:
                dry[s:e] += arr[:e - s]
                rev_send[s:e] += arr[:e - s] * 0.3
        hall = reverb_ir(3.2, 1.1, seed=3)
        out = dry + convolve(rev_send, hall) * 0.9
        out = hp(out.T, 28).T
        return out

    def master(self, x, peak=0.89):
        # a gentle glue: soft knee above 0.7 of peak, then normalised
        x = x / max(1e-9, np.abs(x).max())
        k = 0.7
        a = np.abs(x)
        y = np.where(a < k, a, k + (1 - k) * np.tanh((a - k) / (1 - k)))
        x = np.sign(x) * y
        return x / np.abs(x).max() * peak

    def write_midi(self, path):
        mid = mido.MidiFile(type=1, ticks_per_beat=480)
        meta = mido.MidiTrack()
        meta.append(mido.MetaMessage('track_name', name=self.title, time=0))
        meta.append(mido.MetaMessage('set_tempo', tempo=mido.bpm2tempo(self.bpm), time=0))
        meta.append(mido.MetaMessage('time_signature', numerator=self.beats, denominator=4, time=0))
        mid.tracks.append(meta)
        for name, pt in self.parts.items():
            ch, prog = pt['midi']
            tr = mido.MidiTrack()
            tr.append(mido.MetaMessage('track_name', name=name, time=0))
            tr.append(mido.Message('program_change', channel=ch, program=prog, time=0))
            ev = []
            for beat, ln, p, vel in pt['notes']:
                on = int(round(beat * 480))
                off = on + max(1, int(round(ln * 480)) - 6)
                ev.append((on, 1, mido.Message('note_on', channel=ch, note=int(p), velocity=max(1, min(127, int(vel * 120))))))
                ev.append((off, 0, mido.Message('note_off', channel=ch, note=int(p), velocity=0)))
            self._flush(tr, ev)
            mid.tracks.append(tr)
        gm = {'k': 36, 's': 38, 'h': 42, 'o': 46, 'C': 49, 'c': 39, 'r': 37, 't1': 50, 't2': 47, 't3': 43}
        tr = mido.MidiTrack()
        tr.append(mido.MetaMessage('track_name', name='drums', time=0))
        ev = []
        for beat, name, vel in self.drums:
            on = int(round(beat * 480))
            ev.append((on, 1, mido.Message('note_on', channel=9, note=gm[name], velocity=int(vel * 110))))
            ev.append((on + 60, 0, mido.Message('note_off', channel=9, note=gm[name], velocity=0)))
        self._flush(tr, ev)
        mid.tracks.append(tr)
        mid.save(path)

    @staticmethod
    def _flush(tr, ev):
        ev.sort(key=lambda e: (e[0], e[1]))
        last = 0
        for t, _, m in ev:
            tr.append(m.copy(time=t - last))
            last = t


def write_wav(path, x):
    y = (np.clip(x, -1, 1) * 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(y.tobytes())
