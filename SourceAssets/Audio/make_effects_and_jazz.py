# Original procedural audio for Nocturne: ambience, effects and a 12-bar noir jazz loop.
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt, sosfiltfilt
SR = 32000
import os
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "")
rng = np.random.default_rng(7)

def save(name, x, peak=0.89):
    x = x / (np.max(np.abs(x)) + 1e-9) * peak
    wavfile.write(OUT + name + ".wav", SR, (x * 32767).astype(np.int16))
    print(name, round(len(x) / SR, 2), "s")

def filt(x, lo=None, hi=None, order=2):
    if lo and hi: sos = butter(order, [lo, hi], btype="band", fs=SR, output="sos")
    elif lo: sos = butter(order, lo, btype="high", fs=SR, output="sos")
    else: sos = butter(order, hi, btype="low", fs=SR, output="sos")
    return sosfilt(sos, x)

def loopify(x, fade):
    n = len(x) - fade; w = np.linspace(0, 1, fade)
    y = x[:n].copy(); y[:fade] = x[:fade] * w + x[n:n + fade] * (1 - w); return y

# ---- ambience
n = SR * 9
noise = rng.standard_normal(n + SR)
rain = filt(noise, 900, 9000) * 0.7 + filt(noise, 200, 900) * 0.5 + filt(rng.standard_normal(n + SR), None, 180) * 0.8
drops = np.zeros(n + SR)
for _ in range(900):
    i = rng.integers(0, n + SR - 400); L = rng.integers(60, 300)
    drops[i:i + L] += rng.standard_normal(L) * np.exp(-np.arange(L) / (L * 0.25)) * rng.uniform(0.2, 1.0)
rain += filt(drops, 2500, 12000) * 1.4
rain *= 1 + 0.12 * np.sin(2 * np.pi * np.arange(n + SR) / (SR * 4.5))
save("S_RainLoop", loopify(rain, SR))

n = SR * 8; t = np.arange(n + SR) / SR
w1 = filt(rng.standard_normal(n + SR), 90, 500) * (0.6 + 0.4 * np.sin(2 * np.pi * t / 8))
w2 = filt(rng.standard_normal(n + SR), 400, 1600) * (0.35 + 0.3 * np.sin(2 * np.pi * t / 4 + 1.0))
save("S_WindLoop", loopify(w1 + 0.5 * w2, SR))

for k, (dur, seed) in enumerate(((6.0, 3), (7.5, 11)), 1):
    r = np.random.default_rng(seed); n = int(SR * dur); t = np.arange(n) / SR
    x = filt(r.standard_normal(n), None, 140, 3) * np.exp(-t / (dur * 0.33)) * (1 + 0.6 * np.sin(2 * np.pi * t * r.uniform(1.5, 3)))
    crack = filt(r.standard_normal(n), 300, 3500) * np.exp(-t / 0.12) * 0.9
    for d in (0.18, 0.42, 0.9): 
        s = int(d * SR); crack[s:] += filt(r.standard_normal(n - s), 200, 2000) * np.exp(-t[:n - s] / 0.2) * 0.4
    y = x * 3 + crack; y[: int(0.01 * SR)] *= np.linspace(0, 1, int(0.01 * SR)); y[-SR:] *= np.linspace(1, 0, SR)
    save("S_Thunder%d" % k, y)

# ---- effects
n = int(SR * 0.3); t = np.arange(n) / SR
thwip = filt(rng.standard_normal(n), 1500, 9000) * np.exp(-t / 0.05) + 0.5 * np.sin(2 * np.pi * (700 * t + 4500 * t * t)) * np.exp(-t / 0.07)
save("S_Web", thwip, 0.8)
n = int(SR * 0.35); t = np.arange(n) / SR
save("S_Land", np.sin(2 * np.pi * (90 * t - 60 * t * t)) * np.exp(-t / 0.07) + filt(rng.standard_normal(n), None, 600) * np.exp(-t / 0.03) * 0.6, 0.85)
n = int(SR * 0.6); t = np.arange(n) / SR
save("S_Trick", (np.sin(2 * np.pi * 880 * t) + 0.5 * np.sin(2 * np.pi * 1318.5 * t) + 0.25 * np.sin(2 * np.pi * 1760 * t)) * np.exp(-t / 0.16), 0.5)

# ---- 12-bar noir jazz loop, C minor, 84 bpm, swung (original composition generated from the rules below)
BPM = 84.0; beat = 60.0 / BPM; bars = 12; N = int(round(bars * 4 * beat * SR)); mix = np.zeros(N)
def hz(m): return 440.0 * 2 ** ((m - 69) / 12.0)
def add(buf, start, sig):
    i = int(round(start * SR)) % N; idx = (i + np.arange(len(sig))) % N; np.add.at(buf, idx, sig)
def env(n, a, d): t = np.arange(n) / SR; return np.minimum(t / a, 1.0) * np.exp(-t / d)
chords = [("Cm9", 36, [51, 58, 62, 67]), ("Fm9", 41, [51, 56, 60, 67]), ("Cm9", 36, [51, 58, 62, 65]), ("C7#9", 36, [52, 58, 63, 68]),
          ("Fm9", 41, [51, 56, 60, 63]), ("Fm6", 41, [50, 56, 60, 65]), ("Cm9", 36, [51, 55, 58, 62]), ("Ebmaj7", 39, [50, 55, 58, 62]),
          ("Dm7b5", 38, [53, 56, 60, 65]), ("G7b9", 43, [53, 56, 59, 65]), ("Cm6", 36, [51, 55, 57, 62]), ("G7#5", 43, [51, 53, 59, 63])]
r = np.random.default_rng(42)
bass = np.zeros(N); keys = np.zeros(N); lead = np.zeros(N); drums = np.zeros(N)
for b, (name, root, voicing) in enumerate(chords):
    t0 = b * 4 * beat; nxt = chords[(b + 1) % bars][1]
    walk = [root, root + r.choice([3, 7, 10]), root + r.choice([5, 7, 12]), nxt + r.choice([-1, 1, 2])]
    for q, m in enumerate(walk):
        n = int(beat * 1.05 * SR); t = np.arange(n) / SR; f = hz(m)
        s = (np.sin(2 * np.pi * f * t) + 0.45 * np.sin(4 * np.pi * f * t) + 0.18 * np.sin(6 * np.pi * f * t)) * env(n, 0.006, 0.42)
        s += filt(r.standard_normal(n), 600, 2500) * np.exp(-t / 0.012) * 0.15
        add(bass, t0 + q * beat + r.normal(0, 0.006), s * r.uniform(0.85, 1.0))
    for (pos, dur) in [[(1.67, 1.2), (3.0, 0.9)], [(0.0, 1.6), (2.67, 1.0)], [(0.67, 0.8), (2.0, 1.6)]][b % 3]:
        n = int(dur * beat * SR); t = np.arange(n) / SR; s = np.zeros(n)
        for m in voicing:
            f = hz(m + 12 if m < 55 else m)
            s += np.sin(2 * np.pi * f * t + 1.6 * np.exp(-t / 0.25) * np.sin(2 * np.pi * f * 2 * t)) * r.uniform(0.7, 1.0)
        s *= env(n, 0.004, dur * beat * 0.55) * (1 + 0.25 * np.sin(2 * np.pi * 4.6 * t))
        add(keys, t0 + pos * beat + r.normal(0, 0.008), s * 0.22)
    for q in range(4):
        hits = [(q, 1.0)] + ([(q + 0.67, 0.55)] if q in (1, 3) else [])
        for pos, g in hits:
            n = int(0.5 * SR); t = np.arange(n) / SR
            add(drums, t0 + pos * beat, filt(r.standard_normal(n), 5000, 13000) * np.exp(-t / 0.16) * g * 0.5 + np.sin(2 * np.pi * 6200 * t) * np.exp(-t / 0.05) * 0.04 * g)
        n = int(beat * SR); t = np.arange(n) / SR
        sw = filt(r.standard_normal(n), 1800, 7000) * (0.5 - 0.5 * np.cos(2 * np.pi * t / beat)) ** 1.5
        add(drums, t0 + q * beat, sw * (0.34 if q in (1, 3) else 0.2))
    if b % 2 == 0:
        n = int(0.3 * SR); t = np.arange(n) / SR; add(drums, t0, np.sin(2 * np.pi * (58 * t - 40 * t * t)) * np.exp(-t / 0.08) * 0.5)
scale = [60, 63, 65, 66, 67, 70, 72, 75, 77, 79]
for (b0, nb) in ((0, 2), (4, 2), (8, 3)):
    tcur = b0 * 4 * beat + beat * r.choice([0.0, 0.67, 1.0]); tend = (b0 + nb) * 4 * beat - beat; idx = r.integers(3, 7)
    while tcur < tend:
        dur = beat * r.choice([0.33, 0.67, 0.67, 1.0, 1.33, 2.0]); idx = int(np.clip(idx + r.choice([-2, -1, -1, 1, 1, 2]), 0, len(scale) - 1))
        if r.random() < 0.18: tcur += dur; continue
        n = int((dur * 0.95) * SR); t = np.arange(n) / SR; f = hz(scale[idx])
        vib = 1 + 0.006 * np.sin(2 * np.pi * 5.2 * t) * np.minimum(t / 0.25, 1)
        ph = 2 * np.pi * np.cumsum(f * vib) / SR
        s = sum(np.sin(k * ph) / k ** 1.25 for k in range(1, 9))
        s = filt(s, 500, 2600) * np.minimum(t / 0.035, 1) * np.minimum((t[-1] - t) / 0.06, 1) * (0.75 + 0.25 * np.exp(-t / 0.3))
        s += filt(r.standard_normal(n), 2500, 6000) * 0.02 * np.minimum(t / 0.02, 1) * np.minimum((t[-1] - t) / 0.05, 1)
        add(lead, tcur + r.normal(0, 0.01), s * r.uniform(0.7, 1.0)); tcur += dur
bass = filt(bass, None, 1400); keys = filt(keys, 180, 3800)
dry = bass * 0.95 + keys * 0.9 + lead * 0.42 + drums * 0.5
ir_n = int(1.6 * SR); ir = rng.standard_normal(ir_n) * np.exp(-np.arange(ir_n) / (0.35 * SR)); ir = filt(ir, 300, 5000); ir /= np.sqrt(np.sum(ir ** 2))
irp = np.zeros(N); irp[:ir_n] = ir
wet = np.real(np.fft.ifft(np.fft.fft(dry) * np.fft.fft(irp)))
mix = dry + 0.22 * wet
crackle = np.zeros(N); pos = rng.integers(0, N, 260); crackle[pos] = rng.uniform(-1, 1, 260)
mix += filt(crackle, 1500, 9000) * 0.05 + filt(rng.standard_normal(N), 200, 6000) * 0.004
mix = np.tanh(mix * 1.1 / np.max(np.abs(mix)) * 1.4)
save("S_JazzLoop", mix, 0.8)
