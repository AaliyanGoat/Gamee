# The engines, built from clean tones: no hiss, no random misfires. Run with Blender's Python: make_engines.py <folder>
# Each kind has a loop at low and one at high revs; AStormAudio blends them, so neither is stretched far.
import numpy as np, wave, os, sys
OUT = sys.argv[1]; SR = 44100; S = 4.; N = int(S * SR); t = np.arange(N) / SR; rng = np.random.default_rng(21)
os.makedirs(OUT, exist_ok=True)
def drift(depth, top):
    """A slow wander that joins up at the ends."""
    w = sum(np.sin(2 * np.pi * (k * t / S + rng.random())) / k ** .5 for k in range(1, top)); return 1 + depth * w / np.abs(w).max()
def soft_noise(lo, hi):
    f = np.fft.rfftfreq(N, 1 / SR) + 1e-6; x = np.fft.irfft(np.fft.rfft(rng.standard_normal(N)) / (1 + (lo / f) ** 4) / (1 + (f / hi) ** 6), N); return x / x.std()
def engine(name, fire, orders, pipe, top, air, rms):
    """fire: firings a second. orders: strength of each half order between the firings (the lump of a twin). pipe: (Hz, width, gain) the exhaust sings at."""
    per = len(orders); base = round(fire / per * S) / S; x = np.zeros(N); k = 1
    while base * k < top * 2.2:
        f = base * k; a = orders[k % per] / (k / per + .35) ** .9
        a *= (.35 + sum(g * np.exp(-((f - c) / w) ** 2) for c, w, g in pipe)) / (1 + (f / top) ** 4)
        # Phases that spread the energy over the cycle keep it round instead of clattering.
        x += a * drift(.035, 7) * np.sin(2 * np.pi * f * t + np.pi * k * k / 9.); k += 1
    x /= x.std(); beat = .5 + .5 * np.cos(2 * np.pi * base * per * t); x += air * soft_noise(140, 800) * beat
    x = np.tanh(x * .55) / .55; x -= x.mean(); x *= rms / np.sqrt((x ** 2).mean()); x *= min(1, .9 / np.abs(x).max())
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype("<i2").tobytes())
    P = np.abs(np.fft.rfft(x)) ** 2; f = np.fft.rfftfreq(N, 1 / SR)
    print("ENGINE %-14s fires %.2f/s peak %.2f above 2 kHz %.3f%% seam %.2f" % (name, base * per, np.abs(x).max(), 100 * P[f > 2000].sum() / P.sum(), abs(x[0] - x[-1]) / np.abs(np.diff(x)).max()))
# Sidecar and scrambler: a slow, warm twin with a gentle lope
TWIN = [1., .38, .62, .30]
engine("S_TwinLow", 36, TWIN, [(95, 45, 1.), (210, 80, .7), (430, 150, .30)], 900, .05, .20)
engine("S_TwinHigh", 78, TWIN, [(120, 60, 1.), (260, 100, .8), (560, 200, .38)], 1300, .05, .20)
# Sport bike and streamliner: an even, singing four
FOUR = [1., .10, .26, .10]
engine("S_FourLow", 72, FOUR, [(150, 70, 1.), (320, 120, .7), (700, 240, .30)], 1300, .03, .20)
engine("S_FourHigh", 156, FOUR, [(190, 90, .9), (430, 170, .9), (900, 300, .36)], 1900, .03, .20)
# The car: soft and low, the bonnet shut over it
CAR = [1., .16, .34, .16]
engine("S_CarLow", 32, CAR, [(75, 40, 1.), (165, 70, .6), (330, 120, .22)], 620, .05, .20)
engine("S_CarHigh", 68, CAR, [(100, 55, 1.), (215, 90, .7), (420, 150, .26)], 850, .05, .20)
# The boost: air drawn in and a tone that rises with it, in place of the old burst of hiss
n = int(1.5 * SR); u = np.arange(n) / SR; tone = 2 * np.pi * np.cumsum(85 + 170 * (1 - np.exp(-u / .45))) / SR
q = np.fft.rfftfreq(n, 1 / SR) + 1e-6; air = np.fft.irfft(np.fft.rfft(rng.standard_normal(n)) / (1 + (160 / q) ** 4) / (1 + (q / 1100) ** 4), n); air /= air.std()
y = (np.sin(tone) + .45 * np.sin(2 * tone + .4) + .18 * np.sin(3 * tone) + .38 * air) * np.minimum(1, u / .09) ** 1.5 * np.exp(-np.maximum(u - .2, 0) / .42) * np.minimum(1, (1.5 - u) / .2)
y *= .15 / np.sqrt((y ** 2).mean()); y = np.tanh(y)
with wave.open(os.path.join(OUT, "S_Boost.wav"), "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((y * 32767).astype("<i2").tobytes())
print("BOOST peak %.2f" % np.abs(y).max())
