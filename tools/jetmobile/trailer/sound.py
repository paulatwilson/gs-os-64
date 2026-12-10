#!/usr/bin/env python3
"""The trailer's sound: Theme.mid played on a little chiptune band, plus the
effects (TV static, the rolls, Colin's bottles, the spray can).

    python3 sound.py out.wav
"""
import math, sys, wave
import numpy as np
import mido
import opening as o

SR = 44100
N = int((o.END + .5) * SR)
L = np.zeros(N); Rt = np.zeros(N)
rng = np.random.default_rng(1)


def env(n, a=.005, d=.08, s=.6, r=.05):
    e = np.full(n, s)
    na, nd, nr = int(a * SR), int(d * SR), int(r * SR)
    na, nd = min(na, n), min(nd, max(0, n - na))
    e[:na] = np.linspace(0, 1, na, endpoint=False)
    e[na:na + nd] = np.linspace(1, s, nd, endpoint=False)
    if nr and n > nr:
        e[-nr:] *= np.linspace(1, 0, nr)
    return e


def pulse(f, n, duty, vib=0.0):
    t = np.arange(n) / SR
    fi = f * (1 + vib * .007 * np.sin(2 * np.pi * 5.5 * t) * np.clip((t - .12) * 4, 0, 1))
    ph = np.cumsum(fi) / SR
    return np.where((ph % 1.0) < duty, 1.0, -1.0)


def saw(f, n):
    t = np.arange(n) / SR
    return 2 * ((f * t) % 1) - 1


def noise(n): return rng.uniform(-1, 1, n)


def lowpass(x, a):
    y = np.empty_like(x); acc = 0.0
    for i in range(len(x)):
        acc += a * (x[i] - acc); y[i] = acc
    return y


def lp(x, cutoff):
    """A cheap one-pole low pass, done in blocks with numpy (via an IIR filter)."""
    from scipy.signal import lfilter
    a = 1 - math.exp(-2 * math.pi * cutoff / SR)
    return lfilter([a], [1, a - 1], x)


def hp(x, cutoff):
    return x - lp(x, cutoff)


def put(x, at, pan=0.0, g=1.0):
    i = int(at * SR)
    if i >= N: return
    x = x[:N - i] * g
    L[i:i + len(x)] += x * (1 - pan * .6)
    Rt[i:i + len(x)] += x * (1 + pan * .6)


# ---------------------------------------------------------------- the band
def drum(note, vel):
    g = vel / 127
    if note == 36:      # kick
        n = int(.32 * SR); t = np.arange(n) / SR
        f = 50 + 120 * np.exp(-t * 30)
        return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * 9) * .9 * g
    if note in (38, 40):   # gated snare
        n = int(.22 * SR); t = np.arange(n) / SR
        x = hp(noise(n), 900) * np.exp(-t * 14) * .5 + np.sin(2 * np.pi * 190 * t) * np.exp(-t * 25) * .35
        return x * g
    if note == 39:      # handclap: three quick bursts and a tail
        n = int(.2 * SR); t = np.arange(n) / SR
        e = np.zeros(n)
        for k, off in enumerate((0, .011, .022)):
            j = int(off * SR); e[j:] += np.exp(-(t[:n - j]) * (120 if k < 2 else 22))
        return hp(noise(n), 1200) * e * .3 * g
    if note in (42, 44):   # closed hat
        n = int(.05 * SR); t = np.arange(n) / SR
        return hp(noise(n), 6000) * np.exp(-t * 80) * .22 * g
    if note == 46:      # open hat
        n = int(.3 * SR); t = np.arange(n) / SR
        return hp(noise(n), 5000) * np.exp(-t * 9) * .2 * g
    if note == 49:      # crash
        n = int(1.6 * SR); t = np.arange(n) / SR
        return hp(noise(n), 4000) * np.exp(-t * 2.5) * .3 * g
    if note in (41, 45, 48):  # toms
        f0 = {41: 90, 45: 130, 48: 180}[note]
        n = int(.3 * SR); t = np.arange(n) / SR
        f = f0 + f0 * np.exp(-t * 20)
        return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * 10) * .6 * g
    return np.zeros(1)


def band(path):
    m = mido.MidiFile(path)
    t = 0.0
    on = {}
    for msg in m:
        t += msg.time
        if msg.type == 'note_on' and msg.velocity > 0:
            if msg.channel == 9:
                x = drum(msg.note, msg.velocity)
                put(x, t, pan={42: .4, 46: .4, 39: -.3}.get(msg.note, 0))
            else:
                on[(msg.channel, msg.note)] = (t, msg.velocity)
        elif msg.type in ('note_off', 'note_on'):
            k = (msg.channel, msg.note)
            if k not in on: continue
            st, vel = on.pop(k)
            dur = max(.04, t - st)
            f = 440 * 2 ** ((msg.note - 69) / 12)
            g = vel / 127
            ch = msg.channel
            if ch == 0:      # lead: square with vibrato
                n = int((dur + .08) * SR)
                x = pulse(f, n, .5, vib=1) * env(n, d=.1, s=.7, r=.08) * .16 * g
                put(x, st, -.1); put(x * .3, st + .32, .5)    # an echo
            elif ch == 1:    # arp: thin pulse
                n = int((dur + .02) * SR)
                put(pulse(f, n, .125) * env(n, d=.05, s=.4, r=.02) * .07 * g, st, .35)
            elif ch == 2:    # bass: octave-pumping pulse, filtered
                n = int((dur + .02) * SR)
                put(lp(pulse(f, n, .3), 1400) * env(n, d=.12, s=.7, r=.02) * .22 * g, st)
            elif ch == 3:    # harmony: quiet saw
                n = int((dur + .1) * SR)
                put(lp(saw(f, n), 2600) * env(n, a=.03, d=.1, s=.6, r=.1) * .08 * g, st, .3)
            elif ch == 4:    # orchestra hit
                n = int(1.4 * SR); tt = np.arange(n) / SR
                x = sum(saw(f * mm, n) for mm in (1, 2, 1.003, .5)) * np.exp(-tt * 3.2) * .14 * g
                put(lp(x, 3500), st)


# ---------------------------------------------------------------- effects
def tv_static():
    # the warm-up and the stand-by card
    n = int(o.BAR(4) * SR); t = np.arange(n) / SR
    e = np.clip((t - .6) * 3, 0, 1) * (1 - .6 * t / o.BAR(4))
    put(hp(noise(n), 2000) * e * .09, 0)
    # the hum of the set
    put(np.sin(2 * np.pi * 60 * t) * .03 * np.clip((t - .6) * 3, 0, 1), 0)
    # the line opening: a rising whine
    n2 = int(.8 * SR); t2 = np.arange(n2) / SR
    put(np.sin(2 * np.pi * np.cumsum(800 + 6000 * t2) / SR) * .04 * np.exp(-t2 * 3), .6)


def roll(at):
    n = int(.28 * SR); t = np.arange(n) / SR
    put(hp(noise(n), 1500) * np.exp(-t * 9) * .22, at)


def whoosh(at, big):
    n = int(.55 * SR); t = np.arange(n) / SR
    sweep = np.sin(np.pi * t / .55)
    x = (lp(noise(n), 900) * (1 - t / .55) + lp(noise(n), 3400) * t / .55) * sweep * (.35 if big else .22)
    put(x, at, -.4)


def smash(at, big):
    n = int(.5 * SR); t = np.arange(n) / SR
    x = hp(noise(n), 3500) * np.exp(-t * 11) * .3
    for k in range(10):   # glass tinkles
        f = rng.uniform(3000, 7000); j = rng.uniform(0, .25)
        m = int((.5 - j) * SR); tt = np.arange(m) / SR
        x[int(j * SR):int(j * SR) + m] += np.sin(2 * np.pi * f * tt) * np.exp(-tt * 30) * .06
    put(x * (1.4 if big else 1), at, -.5)


def boom(at, big):
    n = int((2.8 if big else 1.4) * SR); t = np.arange(n) / SR
    f = 40 + (90 if big else 70) * np.exp(-t * 6)
    low = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * (1.6 if big else 4))
    rumble = lp(noise(n), 300 if big else 450) * np.exp(-t * (1.2 if big else 3)) * 2.2
    crack = hp(noise(n), 1000) * np.exp(-t * 25) * .5
    x = (low * .7 + rumble * .5 + crack) * (1.0 if big else .55)
    put(x, at, -.3)


def spray():
    # two rattles, then the hiss
    for at in (o.SPRAY - .95, o.SPRAY - .55):
        n = int(.32 * SR); t = np.arange(n) / SR
        e = np.zeros(n)
        for k in range(9):
            j = int(k * .033 * SR); e[j:] += np.exp(-(t[:n - j]) * 90)
        x = hp(noise(n), 2500) * e * .18 + np.sin(2 * np.pi * 2300 * t) * e * .05
        put(x, at, .2)
    n = int((o.SPRAY_FOR + .25) * SR); t = np.arange(n) / SR
    e = np.clip(t * 30, 0, 1) * np.clip((o.SPRAY_FOR + .25 - t) * 6, 0, 1)
    put(hp(noise(n), 4500) * e * .22, o.SPRAY, .2)


def engine():
    """The jet, under the float's scenes."""
    for st, en in ((o.BAR(12), o.BAR(20)), (o.BAR(24), o.BAR(28))):
        n = int((en - st) * SR); t = np.arange(n) / SR
        rise = np.clip(t / (3.3 if st == o.BAR(12) else .4), 0, 1)
        x = lp(noise(n), 500) * .3 + lp(noise(n), 2500) * .06
        e = rise * np.clip((en - st - t) * 4, 0, 1)
        put(x * e * .5, st)


def logo_slam():
    at = o.LOGO_AT + .24
    n = int(1.6 * SR); t = np.arange(n) / SR
    x = np.sin(2 * np.pi * np.cumsum(45 + 80 * np.exp(-t * 8)) / SR) * np.exp(-t * 3) * .5
    x += hp(noise(n), 2000) * np.exp(-t * 6) * .2
    put(x, at)
    # the milk splash
    n = int(.6 * SR); t = np.arange(n) / SR
    put(lp(noise(n), 1800) * np.exp(-t * 7) * .25, at + .05, .3)


if __name__ == '__main__':
    band('L/Theme.mid')
    tv_static()
    for c in o.CUTS:
        roll(c)
    engine()
    for i, st in enumerate(o.THROWS):
        whoosh(st + .36, False); smash(st + .36 + o.FLIGHT, False); boom(st + .36 + o.FLIGHT + .02, False)
    whoosh(o.BIG_THROW + .36, True); smash(o.BIG_THROW + .36 + o.FLIGHT, True); boom(o.BIG_THROW + .36 + o.FLIGHT + .02, True)
    spray()
    logo_slam()
    # after the theme: a held A minor chord under COMING SOON, and a crash
    end = o.BAR(32) - .02
    n = int((o.END - end + .4) * SR); tt = np.arange(n) / SR
    pad = sum(lp(saw(f, n) + saw(f * 1.004, n), 1800) for f in (110, 164.81, 220, 261.63, 329.63))
    put(pad * np.clip(tt * 8, 0, 1) * np.exp(-tt * .35) * .05, end)
    put(drum(49, 120), end); put(drum(36, 127), end)
    st = np.stack([L, Rt], 1)
    # fade with the picture
    t = np.arange(N) / SR
    st *= np.clip((o.END - t) / o.FADE, 0, 1)[:, None]
    st /= np.abs(st).max() * 1.05
    with wave.open(sys.argv[1], 'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((st * 32767).astype('<i2').tobytes())
