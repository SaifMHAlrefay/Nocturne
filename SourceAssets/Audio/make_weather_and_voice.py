# Nocturne, second sound pass: weather you can hear (stereo rain, downpour, gusting wind, three thunders),
# an air-rush loop for speed, and the runner's voice (whoops and falling yells). Everything here is synthesised
# from noise and sine partials; nothing is sampled or recorded.
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt, fftconvolve
SR = 44100
import os
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "")
rng = np.random.default_rng(21)


def save(name, x, peak=0.89, bed=None):
    x = np.asarray(x, dtype=np.float64)
    if bed:
        # A bed of weather should sit at a steady loudness: bring it up and round off the stray peaks.
        x = np.tanh(x / np.sqrt(np.mean(x ** 2)) * bed / 0.7) * 0.7
    x = x / (np.max(np.abs(x)) + 1e-9) * peak
    wavfile.write(OUT + name + ".wav", SR, (x * 32767).astype(np.int16))
    rms = np.sqrt(np.mean(x ** 2))
    print("%-16s %5.2fs  %s  rms %.3f" % (name, len(x) / SR, "stereo" if x.ndim == 2 else "mono", rms))


def filt(x, lo=None, hi=None, order=2):
    if lo and hi: sos = butter(order, [lo, hi], btype="band", fs=SR, output="sos")
    elif lo: sos = butter(order, lo, btype="high", fs=SR, output="sos")
    else: sos = butter(order, hi, btype="low", fs=SR, output="sos")
    return sosfilt(sos, x, axis=0)


def loopify(x, fade):
    n = len(x) - fade
    w = np.sqrt(np.linspace(0, 1, fade))            # equal-power: the seam keeps its loudness
    if x.ndim == 2: w = w[:, None]
    y = x[:n].copy()
    y[:fade] = x[:fade] * w + x[n:n + fade] * w[::-1]
    return y


def slow(n, period, r, depth=1.0):
    """Smooth random movement between 0 and 1, changing about once every `period` seconds."""
    pts = int(n / (period * SR)) + 3
    v = r.random(pts)
    t = np.linspace(0, pts - 1, n)
    i = np.floor(t).astype(int); f = t - i; f = f * f * (3 - 2 * f)
    i1 = np.minimum(i + 1, pts - 1)
    return 1 - depth + depth * (v[i] * (1 - f) + v[i1] * f)


def stereo(fn):
    return np.stack([fn(0), fn(1)], axis=1)


def drops(n, count, r, lo, hi, short, long, lo_gain=0.2):
    d = np.zeros(n)
    pos = r.integers(0, n - long - 1, count)
    for i in pos:
        L = int(r.integers(short, long))
        d[i:i + L] += r.standard_normal(L) * np.exp(-np.arange(L) / (L * 0.22)) * r.uniform(lo_gain, 1.0) ** 2
    return filt(d, lo, hi)


# ------------------------------------------------------------------ rain: steady
def rain_side(ch):
    r = np.random.default_rng(100 + ch)
    n = SR * 15
    hiss = filt(r.standard_normal(n), 2200, 11000) * 0.55          # the sheet of rain in the air
    body = filt(r.standard_normal(n), 350, 2200) * 0.42            # rain on stone and roofs
    low = filt(r.standard_normal(n), None, 220) * 0.35             # the weight of it
    pat = drops(n, 5200, r, 1800, 9000, 80, 500) * 2.2             # single drops close by
    tick = drops(n, 380, r, 700, 3200, 300, 1400, 0.4) * 1.6       # fat drops off ledges and gutters
    x = (hiss + body + low) * (0.82 + 0.18 * slow(n, 3.5, r)) + pat + tick
    return x
save("S_RainLoop", loopify(stereo(rain_side), SR * 2), 0.8, bed=0.17)


# ------------------------------------------------------------------ rain: downpour
def pour_side(ch):
    r = np.random.default_rng(200 + ch)
    n = SR * 14
    roar = filt(r.standard_normal(n), 180, 1400) * 0.9
    hiss = filt(r.standard_normal(n), 1400, 12000) * 0.75
    low = filt(r.standard_normal(n), None, 160, 3) * 0.7
    pat = drops(n, 14000, r, 1500, 9500, 60, 380) * 2.0
    splash = drops(n, 900, r, 500, 2600, 500, 2400, 0.4) * 1.5
    surge = 0.7 + 0.3 * slow(n, 2.2, r)                            # sheets of rain coming in waves
    return (roar + hiss + low) * surge + pat * surge + splash
save("S_DownpourLoop", loopify(stereo(pour_side), SR * 2), 0.89, bed=0.2)


# ------------------------------------------------------------------ wind between tall buildings
def wind_side(ch):
    r = np.random.default_rng(300 + ch)
    n = SR * 18
    gust = slow(n, 2.6, r) ** 1.8                                  # gusts build and die away
    base = filt(r.standard_normal(n), 60, 420) * (0.35 + 0.65 * gust)
    air = filt(r.standard_normal(n), 420, 2200) * (0.1 + 0.5 * gust ** 1.5) * 0.6
    # The moan and whistle of wind round a cornice: narrow bands of noise whose pitch follows the gusts.
    x = base + air
    src = r.standard_normal(n)
    for centre, width, gain, seed in ((310, 0.10, 0.55, 1), (540, 0.07, 0.4, 2), (930, 0.05, 0.22, 3)):
        rr = np.random.default_rng(310 + ch * 7 + seed)
        bend = centre * (0.8 + 0.5 * (0.6 * gust + 0.4 * slow(n, 1.7, rr)))
        # a swept band-pass, done by moving the noise down to zero frequency and back
        ph = 2 * np.pi * np.cumsum(bend) / SR
        lo = filt(src * np.cos(ph), None, centre * width) * np.cos(ph) + filt(src * np.sin(ph), None, centre * width) * np.sin(ph)
        x = x + lo * gain * 6.0 * gust ** 2 * (0.4 + 0.6 * slow(n, 4.0, rr))
    return x
save("S_WindLoop", loopify(stereo(wind_side), SR * 3), 0.85, bed=0.15)


# ------------------------------------------------------------------ air rushing past at speed (pitched by the game)
def rush_side(ch):
    r = np.random.default_rng(400 + ch)
    n = SR * 9
    x = filt(r.standard_normal(n), 250, 3800) * (0.75 + 0.25 * slow(n, 0.35, r)) + filt(r.standard_normal(n), 60, 300) * 0.8 * (0.7 + 0.3 * slow(n, 0.6, r))
    return x
save("S_AirLoop", loopify(stereo(rush_side), SR), 0.85)


# ------------------------------------------------------------------ thunder
def room(seconds, lo, hi, r, decay):
    n = int(seconds * SR)
    ir = r.standard_normal((n, 2)) * np.exp(-np.arange(n) / (decay * SR))[:, None]
    ir = filt(ir, lo, hi)
    return ir / np.sqrt(np.sum(ir ** 2, axis=0))


def thunder(dur, seed, distance):
    r = np.random.default_rng(seed)
    n = int(SR * dur); t = np.arange(n) / SR
    x = np.zeros(n)
    # the strike: a handful of cracks close together, sharper when the strike is near
    for k in range(int(r.integers(3, 7))):
        at = r.uniform(0.0, 0.5) if k else 0.0
        s = int(at * SR); L = n - s; tt = t[:L]
        crack = filt(r.standard_normal(L), 200, 5200 - 3800 * distance) * np.exp(-tt / r.uniform(0.04, 0.16))
        x[s:] += crack * r.uniform(0.4, 1.0) * (1.2 - distance)
    # the roll: low noise that swells, staggers and dies away over the rooftops
    roll = filt(r.standard_normal(n), 28, 170, 3) * 5.0 + filt(r.standard_normal(n), 170, 520) * 0.9
    shape = np.exp(-t / (dur * 0.3)) * np.minimum(t / (0.05 + 0.5 * distance), 1.0)
    stagger = 0.45 + 0.55 * slow(n, 0.28, r) ** 2
    x = x + roll * shape * stagger * 0.5
    x = np.stack([x, x], axis=1)
    wet = fftconvolve(x, room(3.2, 60, 2600, r, 0.9), axes=0)[:n + int(1.5 * SR)]
    y = np.zeros_like(wet); y[:n] += x; y += wet * 0.8
    y[-SR:] *= np.linspace(1, 0, SR)[:, None]
    y[:int(0.004 * SR)] *= np.linspace(0, 1, int(0.004 * SR))[:, None]
    return y
save("S_Thunder1", thunder(6.5, 3, 0.15))
save("S_Thunder2", thunder(8.0, 11, 0.55))
save("S_Thunder3", thunder(9.5, 29, 0.95), 0.75)


# ------------------------------------------------------------------ the runner's voice
# A voice built from first principles: a stack of harmonics on a moving pitch, each one weighted by where it falls
# among the resonances of a mouth shape (the formants), plus breath. The mouth shapes glide between vowels.
VOWELS = {                    # resonances (Hz) and their strengths
    "u": ((340, 850, 2350, 3300), (1.0, 0.45, 0.10, 0.05)),
    "o": ((480, 900, 2500, 3400), (1.0, 0.55, 0.12, 0.06)),
    "a": ((860, 1320, 2750, 3600), (1.0, 0.75, 0.32, 0.16)),
    "e": ((520, 1900, 2650, 3500), (1.0, 0.55, 0.30, 0.12)),
    "i": ((320, 2300, 3050, 3700), (1.0, 0.45, 0.30, 0.12)),
    "h": ((700, 1400, 2600, 3500), (1.0, 0.7, 0.4, 0.2)),
}


def track(points, n):
    """points: [(time 0..1, value)] -> smooth curve of n samples."""
    ts = np.array([p[0] for p in points]); vs = np.array([p[1] for p in points], dtype=float)
    x = np.linspace(0, 1, n)
    y = np.interp(x, ts, vs)
    k = int(0.02 * SR) | 1
    return np.convolve(np.pad(y, k // 2, mode="edge"), np.ones(k) / k, mode="valid")


def voice(dur, pitch, vowels, loud, seed, effort=0.5, rasp=0.0, wobble=(5.5, 0.01, 0.01), breath=0.05):
    """pitch / loud: [(t, value)], vowels: [(t, name)]. effort brightens the tone; rasp roughens it."""
    r = np.random.default_rng(seed)
    n = int(dur * SR); t = np.arange(n) / SR
    f0 = track(pitch, n)
    rate, d0, d1 = wobble
    f0 = f0 * (1 + np.linspace(d0, d1, n) * np.sin(2 * np.pi * rate * t + r.uniform(0, 6)))
    f0 = f0 * (1 + 0.012 * (slow(n, 0.07, r) - 0.5))               # the small unsteadiness of a real throat
    amp = track(loud, n)
    # formant tracks
    ts = [v[0] for v in vowels]
    F = np.stack([track([(tt, VOWELS[name][0][k]) for tt, name in vowels], n) for k in range(4)])
    G = np.stack([track([(tt, VOWELS[name][1][k]) for tt, name in vowels], n) for k in range(4)])
    F[0] = np.maximum(F[0], f0 * 0.95)                             # a shout opens the mouth to follow the pitch
    bw = np.array([90.0, 120.0, 170.0, 240.0])[:, None] * (1 + 0.4 * effort)

    def envelope(freq):
        e = np.zeros(n)
        for k in range(4):
            e += G[k] / (1.0 + ((freq - F[k]) / bw[k]) ** 2)
        return e

    phase = 2 * np.pi * np.cumsum(f0) / SR
    tilt = 1.75 - 0.75 * effort                                    # harder push = brighter source
    out = np.zeros(n)
    kmax = int(SR * 0.45 / np.min(f0))
    for k in range(1, kmax + 1):
        fk = f0 * k
        a = envelope(fk) / k ** tilt
        a = np.where(fk < SR * 0.45, a, 0.0)
        out += a * np.sin(k * phase + r.uniform(0, 0.3))
    if isinstance(rasp, list) or rasp > 0:
        # a strained voice breaks up: the folds slap at half the pitch and the level flutters
        sub = np.zeros(n)
        for k in range(1, 2 * kmax, 2):
            fk = f0 * k * 0.5
            sub += np.where(fk < SR * 0.45, envelope(fk) / (k * 0.5) ** tilt, 0.0) * np.sin(k * 0.5 * phase)
        grit = track(rasp if isinstance(rasp, list) else [(0, rasp), (1, rasp)], n)
        out = out * (1 - 0.35 * grit) + sub * 0.5 * grit
        out *= 1 + 0.35 * grit * (slow(n, 0.012, r) - 0.5) * 2
    # breath through the same mouth
    noise = r.standard_normal(n)
    air = np.zeros(n)
    for k in range(4):
        fc = float(np.mean(F[k])); width = max(0.5 * fc * 0.25, 60.0)
        air += filt(noise, max(fc - width, 40.0), fc + width) * float(np.mean(G[k]))
    out = out / (np.max(np.abs(out)) + 1e-9)
    out = (out + air / (np.max(np.abs(air)) + 1e-9) * breath * (1 + 2 * effort)) * amp
    out = np.tanh(out * (1.2 + 1.3 * effort)) / np.tanh(1.2 + 1.3 * effort)   # the edge of a real shout
    return filt(out, 140, 9000)


def outdoors(x, seed, wet=0.22, tail=1.1):
    """Mono voice -> stereo, with the slap of the street coming back off the buildings."""
    r = np.random.default_rng(seed)
    n = len(x) + int(tail * SR)
    dry = np.zeros((n, 2)); dry[:len(x), 0] = x; dry[:len(x), 1] = x
    echo = np.zeros((n, 2))
    for delay, gain, pan in ((0.11, 0.30, 0.25), (0.19, 0.22, 0.8), (0.31, 0.14, 0.4), (0.47, 0.08, 0.65)):
        s = int(delay * SR)
        e = filt(x, 300, 3200) * gain
        echo[s:s + len(x), 0] += e * (1 - pan); echo[s:s + len(x), 1] += e * pan
    ir = room(tail, 300, 4200, r, 0.28)
    wetv = fftconvolve(dry, ir, axes=0)[:n]
    y = dry + echo * 0.8 + wetv * wet
    y[-int(0.1 * SR):] *= np.linspace(1, 0, int(0.1 * SR))[:, None]
    return y


# "Wooo!" - one long rising whoop
w1 = voice(1.15, [(0, 330), (0.12, 560), (0.45, 640), (0.8, 600), (1, 470)], [(0, "u"), (0.5, "u"), (1, "o")],
           [(0, 0), (0.05, 0.8), (0.3, 1), (0.75, 0.85), (1, 0)], seed=1, effort=0.55, wobble=(6.0, 0.0, 0.018))
save("S_Whoo1", outdoors(w1, 1), 0.8)

# "Woo-hoo!" - two notes, the second one higher
a = voice(0.42, [(0, 400), (0.3, 560), (1, 520)], [(0, "u"), (1, "u")], [(0, 0), (0.1, 0.9), (0.7, 0.8), (1, 0)], seed=2, effort=0.5)
h = voice(0.12, [(0, 500), (1, 560)], [(0, "h"), (1, "u")], [(0, 0), (0.4, 0.25), (1, 0.1)], seed=3, effort=0.2, breath=0.9)
b = voice(0.95, [(0, 520), (0.15, 740), (0.6, 700), (1, 500)], [(0, "u"), (0.6, "u"), (1, "o")],
          [(0, 0.1), (0.08, 1), (0.6, 0.9), (1, 0)], seed=4, effort=0.65, wobble=(6.2, 0.0, 0.02))
w2 = np.concatenate([a, h, b])
save("S_Whoo2", outdoors(w2, 2), 0.8)

# "Yee-haa!"
a = voice(0.5, [(0, 420), (0.25, 620), (1, 660)], [(0, "i"), (1, "i")], [(0, 0), (0.1, 0.9), (0.8, 0.9), (1, 0.3)], seed=5, effort=0.55)
h = voice(0.1, [(0, 600), (1, 560)], [(0, "h"), (1, "a")], [(0, 0.2), (0.5, 0.3), (1, 0.15)], seed=6, effort=0.2, breath=0.9)
b = voice(1.0, [(0, 560), (0.12, 620), (0.5, 540), (1, 380)], [(0, "a"), (0.8, "a"), (1, "o")],
          [(0, 0.2), (0.08, 1), (0.55, 0.9), (1, 0)], seed=7, effort=0.7, rasp=0.15, wobble=(5.5, 0.0, 0.015))
w3 = np.concatenate([a, h, b])
save("S_Whoo3", outdoors(w3, 3), 0.8)

# "Aaaaaah!" - the long fall: pitch climbs with the panic, the voice starts to crack, then runs out of air
f1 = voice(2.7, [(0, 300), (0.08, 430), (0.45, 470), (0.8, 520), (1, 440)], [(0, "a"), (0.85, "a"), (1, "e")],
           [(0, 0), (0.04, 0.9), (0.2, 1), (0.85, 0.9), (1, 0)], seed=8, effort=0.85,
           rasp=[(0, 0.1), (0.5, 0.25), (0.85, 0.6), (1, 0.5)], wobble=(7.5, 0.004, 0.035))
save("S_Aah1", outdoors(f1, 4, wet=0.26), 0.86)

# "Waaaah-ah-ah!" - a yell that shakes as it goes
f2 = voice(2.2, [(0, 360), (0.1, 500), (0.5, 480), (1, 330)], [(0, "u"), (0.08, "a"), (0.9, "a"), (1, "o")],
           [(0, 0), (0.05, 1), (0.7, 0.9), (1, 0)], seed=9, effort=0.8,
           rasp=[(0, 0.15), (0.6, 0.35), (1, 0.5)], wobble=(9.0, 0.0, 0.06))
save("S_Aah2", outdoors(f2, 5, wet=0.26), 0.86)

# "Whoa-oh!" - the stomach-drop at the top of a big fall, between a yell and a laugh
f3 = voice(1.6, [(0, 380), (0.15, 560), (0.4, 430), (0.6, 520), (1, 300)], [(0, "u"), (0.12, "o"), (0.5, "a"), (1, "o")],
           [(0, 0), (0.06, 1), (0.4, 0.75), (0.6, 0.95), (1, 0)], seed=10, effort=0.7, rasp=0.2, wobble=(6.5, 0.0, 0.03))
save("S_Aah3", outdoors(f3, 6), 0.84)

# "Oof" - a bad landing
o = voice(0.32, [(0, 210), (0.3, 170), (1, 110)], [(0, "u"), (1, "o")], [(0, 0), (0.08, 1), (0.5, 0.5), (1, 0)], seed=11, effort=0.35, breath=0.25)
save("S_Oof", outdoors(o, 7, wet=0.12, tail=0.5), 0.75)
