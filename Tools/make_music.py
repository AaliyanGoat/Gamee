# All the music, synthesised from scratch: the opening film, then the ride. Run with Blender's Python: make_music.py <folder>
# A beat every half second. The parts change where Source/Gamee/StormIntro.cpp cuts: 6 10 14 18 22 27 34 s.
import numpy as np, wave, os, sys
OUT = sys.argv[1]; SR = 44100; rng = np.random.default_rng(11); LONG = 37.; N = int(LONG * SR); mix = np.zeros((N, 2))
os.makedirs(OUT, exist_ok=True)
def T(s): return np.arange(int(s * SR)) / SR
def hz(n): return 440. * 2 ** ((n - 69) / 12)
def band(x, lo, hi):
    f = np.fft.rfftfreq(len(x), 1 / SR) + 1e-6; return np.fft.irfft(np.fft.rfft(x) / (1 + (lo / f)**6) / (1 + (f / hi)**6), len(x))
def put(at, y, gain, pan=0.):
    i = int(at * SR); y = y[:max(0, N - i)]; a = (pan + 1) * np.pi / 4
    mix[i:i + len(y), 0] += y * gain * np.cos(a) * 1.41; mix[i:i + len(y), 1] += y * gain * np.sin(a) * 1.41
def strings(note, s, bright, attack, release):
    """Five players a hair out of tune with each other."""
    t = T(s); f = hz(note); y = np.zeros(len(t)); top = min(bright, 16000)
    for v in range(5):
        g = f * (1 + rng.uniform(-.0035, .0035)); wob = .0025 * np.sin(2 * np.pi * rng.uniform(4.6, 5.8) * t + rng.random() * 6) * np.minimum(1, t / .5); p = 2 * np.pi * np.cumsum(g * (1 + wob)) / SR + rng.random() * 6
        for k in range(1, 26):
            if g * k > top * 2: break
            y += np.sin(k * p) / k / (1 + (g * k / top)**3)
    return y / 5 * np.minimum(1, t / attack) * np.minimum(1, (s - t) / release)
def drum(low, s, snap):
    t = T(s); y = np.sin(2 * np.pi * np.cumsum(low * (1 + 1.6 * np.exp(-t / .03))) / SR) * np.exp(-t / (s * .28)); q = band(rng.standard_normal(len(t)), 150, 2400); return y + snap * q / q.std() * np.exp(-t / .03)
def tick(): t = T(.09); q = band(rng.standard_normal(len(t)), 4500, 12000); return q / q.std() * np.exp(-t / .018)
def swell(s): t = T(s); q = band(rng.standard_normal(len(t)), 500, 6000); return q / q.std() * (t / s)**3
D, Bb, F, C, A = (50, 53, 57), (46, 50, 53), (41, 48, 53), (48, 52, 55), (45, 49, 52)
# The dark city: a low note, and a far-off heartbeat
for n, g in ((26, .30), (38, .22), (45, .10)): put(0, strings(n, 6.6, 420, 2.2, .7), g)
for b in (1, 3, 5): put(b, drum(46, 1.3, .1), .34); put(b + .25, drum(46, 1., .05), .20)
put(3., strings(69, 3.2, 1500, 1.8, .4), .055, .3); put(4.4, swell(1.6), .035)
# The ride: a running figure under slow chords, a part more with every shot
for i, (at, ch) in enumerate(((6, D), (8, D), (10, Bb), (12, F), (14, D), (16, C), (18, Bb), (20, A))):
    up = i / 7
    put(at, strings(ch[0] - 12, 2.15, 600 + 500 * up, .04, .2), .26)
    for j, n in enumerate(ch): put(at, strings(n + 12, 2.2, 1300 + 1500 * up, .22, .3), .055 + .035 * up, (-.5, .5, 0)[j])
    for q in range(8):
        n = (ch[0], ch[2], ch[0] + 12, ch[2], ch[1] + 12, ch[2], ch[0] + 12, ch[2])[q]
        put(at + q * .25, strings(n + 12, .23, 2300 + 1500 * up, .008, .12), .13 + .05 * up, -.35 if q % 2 else .35)
        if i >= 2: put(at + q * .25, tick(), .014 + .010 * (q % 2 == 0), .5)
    for b in (0, .75, 1.) if i < 4 else (0, .5, .75, 1., 1.5, 1.75): put(at + b, drum(52 if b % 1 == 0 else 68, .9, .22), .42 if b % 1 == 0 else .26, 0 if b % 1 == 0 else -.2)
    if i >= 4: put(at, strings((74, 72, 74, 73)[i - 4], 2.2, 3600, .08, .3), .10, .1)
for at in (6, 10, 14, 18, 22): put(at - .9, swell(.9), .05); put(at, drum(38, 2.2, .5), .55)
# The storm: everything shakes
t = T(5.); shake = .55 + .45 * np.sign(np.sin(2 * np.pi * 8 * t))
for n, g in ((38, .22), (45, .16), (50, .13), (51, .10), (57, .10), (62, .08)): put(22, strings(n, 5., 2600, .05, .15) * band(shake, .01, 60) * (.6 + .5 * t / 5), g, rng.uniform(-.5, .5))
for q in range(20):
    b = 22 + q * .25; put(b, drum(50 if q % 4 == 0 else 74, .8, .3), .30 + .012 * q, -.3 if q % 2 else .3)
put(24.6, swell(2.35), .10)
# The light: one breath of silence, then the sun comes out in D major
put(27, drum(34, 3.2, .5), .60)
for n, g in ((38, .24), (45, .17), (50, .14), (54, .11), (57, .11), (62, .09), (66, .06), (69, .05)): put(27.6, strings(n, 9.2, 2600, 1.5, 4.5), g, rng.uniform(-.5, .5))
for at, n in ((29.5, 74), (30.5, 78), (31., 81)): put(at, strings(n, 5.4 - (at - 29.5), 3800, .35, 2.6), .07, .15)
put(29.5, drum(38, 3., .3), .45)
# A hall around it
for c in range(2):
    s = T(2.4); h = rng.standard_normal(len(s)) * np.exp(-s / .55); h[:int(.018 * SR)] = 0; h = band(h, 180, 5200); h /= np.sqrt((h**2).sum()); L = N + len(h)
    mix[:, c] += .30 * np.fft.irfft(np.fft.rfft(mix[:, c], L) * np.fft.rfft(h, L), L)[:N]
mix -= mix.mean(0); mix *= .15 / np.sqrt((mix**2).mean()); mix = np.tanh(mix * 1.15) / 1.15
n = int(2.5 * SR); mix[-n:] *= np.linspace(1, 0, n)[:, None]; p = np.abs(mix).max(); mix *= min(1., .93 / p)
with wave.open(os.path.join(OUT, "S_Intro.wav"), "wb") as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes((mix * 32767).astype("<i2").tobytes())
print("peak %.2f, loudness by part:" % np.abs(mix).max(), " ".join("%d-%ds %.3f" % (a, b, np.sqrt((mix[a * SR:b * SR]**2).mean())) for a, b in ((0, 6), (6, 10), (10, 14), (14, 18), (18, 22), (22, 27), (27, 34), (34, 37))))
print("clipped samples", int((np.abs(mix) > .985).sum()))

# ---------------------------------------------------------------- the music while riding
# Three loops of exactly 60 s that play together in step: AStormAudio turns each up and down as the danger changes.
# Whatever runs past the end carries on at the start, so there is no seam. 96 beats a minute, 24 bars.
LONG = 60.; N = int(LONG * SR); BAR = 2.5; STEP = BAR / 8
def put(at, y, gain, pan=0.):
    i = (int(at * SR) + np.arange(len(y))) % N; a = (pan + 1) * np.pi / 4
    mix[i, 0] += y * gain * np.cos(a) * 1.41; mix[i, 1] += y * gain * np.sin(a) * 1.41
def pluck(note, s, bright):
    t = T(s); f = hz(note); return sum(np.sin(2 * np.pi * f * k * t * (1 + .0002 * k * k)) / k ** 1.3 * np.exp(-t * (1.3 + .55 * k)) for k in range(1, 9) if f * k < bright) * np.minimum(1, t / .004) * np.minimum(1, (s - t) / .05)
def keep(name, loud, wet):
    global mix
    for c in range(2):
        s = T(2.8); h = rng.standard_normal(len(s)) * np.exp(-s / .7); h[:int(.02 * SR)] = 0; h = band(h, 180, 4800); h /= np.sqrt((h**2).sum())
        mix[:, c] += wet * np.fft.irfft(np.fft.rfft(mix[:, c]) * np.fft.rfft(h, N), N)
    mix -= mix.mean(0); mix *= loud / np.sqrt((mix**2).mean()); mix = np.tanh(mix * 1.1) / 1.1
    seam, usual = np.abs(mix[0] - mix[-1]).max(), np.abs(np.diff(mix, axis=0)).max()
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes((mix * 32767).astype("<i2").tobytes())
    print("%s peak %.2f, seam %.4f against %.4f at most elsewhere, by 10 s:" % (name, np.abs(mix).max(), seam, usual), " ".join("%.3f" % np.sqrt((mix[i * 10 * SR:(i + 1) * 10 * SR]**2).mean()) for i in range(6)))
    mix = np.zeros((N, 2))
Gm = (43, 50, 58); mix = np.zeros((N, 2)); WAY = (D, D, Bb, F, D, C, Bb, A, D, F, Gm, A) # two bars each
# Calm: long chords, and a few notes on something like a lamp-glass harp
for i, ch in enumerate(WAY):
    at = i * 2 * BAR
    put(at, strings(ch[0] - 12, 5.6, 380, .9, .9), .20)
    for j, n in enumerate(ch): put(at, strings(n + 12, 6., 950, 1.6, 1.4), .075, (-.6, .6, 0)[j])
    for q, k, o in ((0, 0, 24), (3, 2, 12), (5, 1, 24), (8, 2, 24), (11, 0, 24), (14, 1, 12)):
        if (i * 5 + q) % 7 != 0: put(at + q * STEP, pluck(ch[k] + o, 3.4, 7000), .17, (-.45, .45)[q % 2])
keep("S_RideCalm", .085, .55)
# Riding: the running figure and the drums from the opening film
for i, ch in enumerate(WAY):
    for b in range(2):
        at = (i * 2 + b) * BAR; big = .85 + .15 * (i >= 6)
        for q in range(8):
            n = (ch[0], ch[2], ch[0] + 12, ch[2], ch[1] + 12, ch[2], ch[0] + 12, ch[1] + 12)[q]
            put(at + q * STEP, strings(n + 12, STEP * .92, 2500, .008, .12), .15 * big * (1.25 if q % 4 == 0 else 1), -.35 if q % 2 else .35)
            put(at + q * STEP, tick(), .016 if q % 2 == 0 else .009, .5)
        for q, low, g in ((0, 50, .44), (3, 66, .24), (4, 50, .34), (6, 66, .22)) + (((7, 74, .22),) if b else ()): put(at + q * STEP, drum(low, .9, .22), g, 0 if low == 50 else -.2)
        put(at, strings(ch[0] - 12, BAR * .97, 800, .03, .2), .24)
    if i >= 6: put(i * 2 * BAR, strings((74, 72, 70, 69, 70, 73)[i - 6], 4.9, 3000, .5, .7), .07, .1)
keep("S_RideDrive", .11, .28)
# The storm: shaking strings with a sour note in them, and drums that do not let up
for i, ch in enumerate(WAY):
    at = i * 2 * BAR; t = T(5.2); shake = .6 + .4 * np.sin(2 * np.pi * t / (STEP / 2))
    for n, g in ((ch[0] + 12, .13), (ch[2] + 12, .11), (ch[0] + 24, .09), (ch[0] + 25, .055)): put(at, strings(n, 5.2, 2600, .08, .25) * shake, g, rng.uniform(-.6, .6))
    put(at, strings(ch[0] - 12, 2.4, 1500, .06, .5), .30); put(at + 6 * STEP, strings(ch[0] - 11, .9, 1500, .05, .3), .22)
    for q in range(16): put(at + q * STEP, drum((44, 74, 60, 74)[q % 4], .8, .3), (.52, .18, .30, .22)[q % 4], (0, .35, -.3, -.4)[q % 4])
    if i % 3 == 2: put(at + 5. - 2., swell(2.), .07); put(at + 5., drum(36, 2.4, .5), .55)
keep("S_RideStorm", .12, .28)

# The storm siren: three slow cranked wails from across the roofs
N = int(11 * SR); mix = np.zeros((N, 2)); t = T(11.); up = np.zeros(len(t))
for a in (0., 3.4, 6.8): u = np.clip((t - a) / 1.5, 0, 1) - np.clip((t - a - 2.) / 1.6, 0, 1); up = np.maximum(up, u * u * (3 - 2 * u))
p = 2 * np.pi * np.cumsum(170 + 330 * up) / SR; y = sum(np.sin(k * p + k) / k for k in (1, 2, 3, 4, 5, 7)) * up ** 1.5; y = band(y, 220, 2200)
for c, late in enumerate((0, .013)):
    s = T(2.2); h = rng.standard_normal(len(s)) * np.exp(-s / .6); h = band(h, 200, 2500); h /= np.sqrt((h**2).sum())
    mix[:, c] = np.roll(y, int(late * SR)) + .7 * np.fft.irfft(np.fft.rfft(y, N + len(h)) * np.fft.rfft(h, N + len(h)), N + len(h))[:N]
mix *= np.minimum(1, (11 - t) / 1.)[:, None]; mix *= .8 / np.abs(mix).max(); mono = mix.mean(1)
with wave.open(os.path.join(OUT, "S_Siren.wav"), "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((mono * 32767).astype("<i2").tobytes())
print("S_Siren peak %.2f" % np.abs(mono).max())

# ---------------------------------------------------------------- the ending
# The figure from the opening come home to D major. It changes where Source/Gamee/StormStory.cpp cuts: 7 14 20 26 s.
rng = np.random.default_rng(12); LONG = 37.; N = int(LONG * SR); mix = np.zeros((N, 2)); Dj, G, Bm, Aj, Em = (50, 54, 57), (43, 50, 59), (47, 54, 62), (45, 52, 61), (52, 55, 59)
def put(at, y, gain, pan=0.):
    i = int(at * SR); y = y[:max(0, N - i)]; a = (pan + 1) * np.pi / 4
    mix[i:i + len(y), 0] += y * gain * np.cos(a) * 1.41; mix[i:i + len(y), 1] += y * gain * np.sin(a) * 1.41
for at, s, ch in ((0, 3.7, Bm), (3.5, 3.7, G), (7, 3.7, Dj), (10.5, 3.7, Aj), (14, 3.2, G), (17, 3.2, Dj), (20, 1.7, Bm), (21.5, 1.7, G), (23, 1.7, Dj), (24.5, 1.7, Aj), (26, 2.7, G), (28.5, 1.7, Aj), (30, 6.8, Dj)):
    big = 0 if at < 7 else .4 if at < 14 else .3 if at < 20 else 1.; long = min(1.2, s / 3)
    put(at, strings(ch[0] - 12, s, 420 + 500 * big, long * .5, long if s < 6 else 4.5), .20 + .05 * big)
    for j, n in enumerate(ch): put(at, strings(n + 12, s, 900 + 1500 * big, long * .6, long if s < 6 else 4.5), .06 + .03 * big, (-.6, .6, 0)[j])
    if at < 20:
        for q, k, o in ((0, 0, 24), (2, 2, 12), (3, 1, 24), (5, 2, 24)): put(at + q * .5, pluck(ch[k] + o, 3., 7000), .15, (-.45, .45)[q % 2])
    elif at < 30:
        for q in range(int(round((s - .2) / .25))): put(at + q * .25, strings((ch[0], ch[2], ch[0] + 12, ch[2])[q % 4] + 12, .23, 2800, .008, .12), .13, -.35 if q % 2 else .35); put(at + q * .25, tick(), .016, .5)
        for b in np.arange(0, s - .3, .5): put(at + b, drum(52 if b % 1 == 0 else 68, .9, .22), .36 if b % 1 == 0 else .22)
for at, n, s in ((7.5, 69, 2.5), (9.5, 74, 1.5), (10.5, 73, 3.), (14.5, 71, 2.), (16., 69, 1.5), (17., 66, 3.), (20, 74, 1.6), (21.5, 74, 1.6), (23, 78, 1.6), (24.5, 76, 1.6), (26, 79, 2.6), (28.5, 76, 1.6), (30, 81, 6.), (30.5, 86, 5.5)): put(at, strings(n, s, 3200, .15, min(s * .5, 2.6)), .085, .12)
for at in (20, 26, 30): put(at - .9, swell(.9), .04); put(at, drum(38, 2.6, .4), .50)
for c in range(2):
    s = T(2.4); h = rng.standard_normal(len(s)) * np.exp(-s / .6); h[:int(.018 * SR)] = 0; h = band(h, 180, 5200); h /= np.sqrt((h**2).sum()); L = N + len(h)
    mix[:, c] += .38 * np.fft.irfft(np.fft.rfft(mix[:, c], L) * np.fft.rfft(h, L), L)[:N]
mix -= mix.mean(0); mix *= .13 / np.sqrt((mix**2).mean()); mix = np.tanh(mix * 1.15) / 1.15
n = int(2.5 * SR); mix[-n:] *= np.linspace(1, 0, n)[:, None]; mix *= min(1., .93 / np.abs(mix).max())
with wave.open(os.path.join(OUT, "S_End.wav"), "wb") as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes((mix * 32767).astype("<i2").tobytes())
print("S_End peak %.2f, loudness by part:" % np.abs(mix).max(), " ".join("%d-%ds %.3f" % (a, b, np.sqrt((mix[a * SR:b * SR]**2).mean())) for a, b in ((0, 7), (7, 14), (14, 20), (20, 26), (26, 30), (30, 37))), "clipped", int((np.abs(mix) > .985).sum()))
