# Every sound in the game, synthesised from scratch. Run with Blender's Python (has numpy).
# Loops are built with circular filters, so the end joins the start without a click.
import numpy as np, wave, os, sys
OUT = sys.argv[1]; SR = 44100; rng = np.random.default_rng(5)
os.makedirs(OUT, exist_ok=True)
def T(s): return np.arange(int(s * SR)) / SR
def noise(s): return rng.standard_normal(int(s * SR))
def band(x, lo, hi, soft=.35):
    f = np.fft.rfftfreq(len(x), 1 / SR) + 1e-6
    g = 1 / (1 + (lo / f)**(2 / soft)) / (1 + (f / hi)**(2 / soft))
    return np.fft.irfft(np.fft.rfft(x) * g, len(x))
def ring(x, modes):
    """Circular convolution with decaying resonances: (Hz, decay s, gain)."""
    t = np.arange(len(x)) / SR; h = sum(g * np.exp(-t / d) * np.sin(2 * np.pi * f * t) for f, d, g in modes)
    return np.fft.irfft(np.fft.rfft(x) * np.fft.rfft(h), len(x))
def slow(s, n):
    """Smooth looping wobble, 0..1, with n humps' worth of detail."""
    t = T(s) / s; w = sum(np.sin(2 * np.pi * (k * t + rng.random())) / k**.5 for k in range(1, n + 1)); return (w - w.min()) / np.ptp(w)
def save(name, x, rms, loop):
    x = x - x.mean(); x = x * rms / (np.sqrt(np.mean(x**2)) + 1e-9); x = np.tanh(x * 1.1) / 1.1
    if not loop:
        n = int(.004 * SR); x[:n] *= np.linspace(0, 1, n); n = int(.05 * SR); x[-n:] *= np.linspace(1, 0, n)
    p = np.abs(x).max()
    if p > .95: x *= .95 / p
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype("<i2").tobytes())
    seam = abs(x[0] - x[-1]) / (np.abs(np.diff(x)).max() + 1e-9)
    print("SOUND %-12s %.1fs rms %.3f peak %.2f%s" % (name, len(x) / SR, np.sqrt(np.mean(x**2)), np.abs(x).max(), " seam %.2f" % seam if loop else ""))
def motor(hz, s, modes, rough, clatter):
    n = int(s * SR); x = np.zeros(n); k = int(round(hz * s)); k += k % 2
    for i in range(k):
        a = (1 if i % 2 else .8) * (1 + rough * rng.standard_normal()); p = int((i + .03 * rng.standard_normal()) / k * n) % n
        m = int(.0035 * SR); x[(p + np.arange(m)) % n] += a * np.hanning(m) * (1 + .35 * rng.standard_normal(m))
    gate = np.fft.irfft(np.fft.rfft(np.abs(x)) * np.fft.rfft(np.exp(-np.arange(n) / SR / .004)), n)
    y = ring(x - x.mean(), modes); y /= y.std(); c = band(noise(s), 1800, 5200) * gate; return y + clatter * c / c.std()
save("S_Engine", motor(60, 4, [(82, .020, 1.), (168, .012, .8), (330, .007, .5), (720, .004, .25)], .10, .16), .20, True)
save("S_Truck", motor(26, 4, [(48, .035, 1.), (96, .02, .9), (190, .012, .6), (410, .006, .4)], .16, .30), .20, True)
save("S_Wind", band(noise(8), 220, 1500) * (.55 + .45 * slow(8, 9)), .16, True)
w = band(noise(12), 40, 420) * (.5 + .5 * slow(12, 7)); t = T(12); g = slow(12, 6)
ph = 2 * np.pi * np.cumsum(330 + 210 * g) / SR; ph *= np.round(ph[-1] / (2 * np.pi)) * 2 * np.pi / ph[-1]
howl = band(noise(12), 3, 25); howl = np.sin(ph + .8 * howl / howl.std()) * g**2
save("S_Storm", w / w.std() + .30 * howl + .5 * band(noise(12), 2500, 7000) / .3 * slow(12, 12)**2 * .3, .22, True)
# Street murmur: many overlapping voices made from buzz shaped by vowel resonances
V = [(730, 1090), (270, 2290), (570, 840), (440, 1020), (530, 1840), (300, 870)]; s = 10; n = int(s * SR); mur = np.zeros(n)
for v in range(16):
    f0 = rng.uniform(95, 230); at = rng.uniform(0, 1); near = rng.uniform(.3, 1)
    while at < s:
        d = rng.uniform(.09, .24); m = int(d * SR); tt = np.arange(m) / SR; p = f0 * (1 + .12 * np.sin(at * 2.1 + v)) * (1 - .1 * tt / d)
        buzz = sum(np.sin(2 * np.pi * p * k * tt) * sum(np.exp(-((p * k - F) / 110)**2) for F in V[rng.integers(6)]) for k in range(1, 16))
        i = (int(at * SR) + np.arange(m)) % n; mur[i] += near * np.hanning(m) * buzz; at += d * rng.uniform(.8, 1.3) + (rng.random() < .16) * rng.uniform(.4, 1.6)
save("S_Crowd", band(mur, 160, 2600) / mur.std() + .12 * noise(s) * 0, .13, True)
hum = sum(np.sin(2 * np.pi * f * T(8)) * a for f, a in ((50, 1), (100, .7), (150, .35), (200, .25))); clang = np.zeros(8 * SR)
for at in (.7, 2.9, 3.35, 6.1): clang[int(at * SR)] = 1
clang = ring(clang, [(410, .5, 1), (1130, .35, .6), (1890, .25, .4), (2710, .15, .3)]); save("S_Foundry", hum + 2.2 * clang / np.abs(clang).max() + .7 * band(noise(8), 60, 500) / .15 * .3, .13, True)
x = band(noise(3), 700, 2600); save("S_Skid", x / x.std() + .5 * np.sin(2 * np.pi * 980 * T(3) + 2 * slow(3, 20) * 9), .15, True)
def hit(s, parts, n_lo, n_hi, n_decay, n_gain):
    t = T(s); y = sum(g * np.exp(-t / d) * np.sin(2 * np.pi * f * t + rng.random() * 6) for f, d, g in parts); q = band(noise(s), n_lo, n_hi); return y + n_gain * q / q.std() * np.exp(-t / n_decay)
save("S_Crash", hit(1.1, [(62, .14, 1.4), (143, .09, .9), (388, .16, .35), (911, .12, .22), (1630, .10, .15)], 200, 5000, .07, .9), .16, False)
save("S_Land", hit(.5, [(54, .10, 1.3), (110, .06, .7)], 90, 1500, .045, .6), .17, False)
def shards(s, count, spread):
    y = np.zeros(int(s * SR))
    for i in range(count):
        at = min(rng.exponential(spread), s * .7); d = rng.uniform(.03, .22); m = int(min(d * 5, s - at) * SR); tt = np.arange(m) / SR
        for f in rng.uniform(2300, 9500, 3): y[int(at * SR):int(at * SR) + m] += rng.uniform(.2, 1) * np.exp(-tt / d) * np.sin(2 * np.pi * f * tt) * np.exp(-at * 1.5)
    return y
g = shards(1.5, 42, .22); q = band(noise(1.5), 3000, 11000); save("S_Glass", g / g.std() + 1.3 * q / q.std() * np.exp(-T(1.5) / .035), .12, False)
save("S_Rattle", shards(.6, 9, .10), .07, False)
t = T(.9); e = np.exp(-((t - .38) / .16)**2); a, b = band(noise(.9), 250, 900), band(noise(.9), 900, 3200); save("S_Whoosh", e * (a / a.std() + b / b.std() * e), .16, False)
t = T(1.0); horn = sum(np.tanh(2.2 * np.sin(2 * np.pi * f * t + .02 * np.sin(38 * t))) for f in (233, 294)); save("S_Horn", band(horn, 180, 2600) * np.minimum(1, t / .03) * np.minimum(1, (1. - t) / .12), .17, False)
t = T(6); ig = np.exp(-t / .12) * band(noise(6), 40, 900) * 9
ch = sum(np.sin(2 * np.pi * f * t + .3 * np.sin(2 * np.pi * .7 * t + i)) / (1 + .35 * i) for i, f in enumerate((73.4, 110, 146.8, 220, 277.2, 440))) * (1 - np.exp(-t / .9)) * np.minimum(1, (6 - t) / 2.5); save("S_Beacon", ig + ch, .17, False)
t = T(2.6); f = 160 * np.exp(-t * .55); save("S_Lost", (np.sin(2 * np.pi * np.cumsum(f) / SR) + .5 * np.sin(2 * np.pi * np.cumsum(f * 1.19) / SR)) * np.exp(-t / 1.0), .15, False)
d = np.zeros(int(6 * SR)); d[rng.integers(0, len(d), 5200)] = rng.random(5200)**3 * 9
save("S_Rain", band(noise(6), 700, 7000) * .5 + ring(d, [(2100, .002, 1.), (3700, .0015, .8), (900, .004, .5)]) * .35, .13, True)
t = T(1.1); save("S_Boost", band(noise(1.1), 120, 2600) * (1 - np.exp(-t / .05)) * np.exp(-t / .4) * 2 + np.sin(2 * np.pi * np.cumsum(70 + 190 * t) / SR) * np.exp(-t / .5), .19, False)
t = T(4.2); roll = band(noise(4.2), 28, 240); crack = band(noise(4.2), 900, 8000)
save("S_Thunder", roll / roll.std() * np.exp(-t / 1.1) * (.55 + .45 * slow(4.2, 9)) * 1.5 + crack / crack.std() * (np.exp(-t / .05) + .5 * np.exp(-np.maximum(t - .13, 0) / .07) * (t > .13)) * 1.6, .19, False)
print("SOUNDS DONE")
