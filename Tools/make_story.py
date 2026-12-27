# The music of the story, all grown from one small tune, Eli's song. Run with Blender's Python: make_story.py <folder>
# S_Heart loops under the scenes and the notebook. S_Night and S_End change where Source/Gamee/StormStory.cpp cuts.
import numpy as np, wave, os, sys
OUT = sys.argv[1]; SR = 44100; rng = np.random.default_rng(31); os.makedirs(OUT, exist_ok=True)
def T(s): return np.arange(int(s * SR)) / SR
def hz(n): return 440. * 2 ** ((n - 69) / 12)
def band(x, lo, hi):
    f = np.fft.rfftfreq(len(x), 1 / SR) + 1e-6; return np.fft.irfft(np.fft.rfft(x) / (1 + (lo / f)**6) / (1 + (f / hi)**6), len(x))
def strings(note, s, bright, attack, release):
    t = T(s); f = hz(note); y = np.zeros(len(t)); top = min(bright, 12000)
    for v in range(5):
        g = f * (1 + rng.uniform(-.003, .003)); wob = .0025 * np.sin(2 * np.pi * rng.uniform(4.4, 5.6) * t + rng.random() * 6) * np.minimum(1, t / .6); p = 2 * np.pi * np.cumsum(g * (1 + wob)) / SR + rng.random() * 6
        for k in range(1, 22):
            if g * k > top * 2: break
            y += np.sin(k * p) / k ** 1.1 / (1 + (g * k / top)**3)
    return y / 5 * np.minimum(1, t / attack) * np.minimum(1, (s - t) / release)
def piano(note, s, soft=1.):
    """A felted upright: a few near-true partials that die at their own pace, and a breath of the hammer."""
    t = T(s); f = hz(note); y = np.zeros(len(t))
    for k in range(1, 11):
        fk = f * k * np.sqrt(1 + .00035 * k * k)
        if fk > 7000: break
        a = np.exp(-soft * .42 * (k - 1)) / k ** .55; d = .55 + .30 * k + f / 900
        y += a * (.75 * np.exp(-t * d) + .25 * np.exp(-t * d * .28)) * (np.sin(2 * np.pi * fk * t) + .6 * np.sin(2 * np.pi * fk * 1.0011 * t + .7))
    q = band(rng.standard_normal(len(t)), 120, 900); y += .05 * q / q.std() * np.exp(-t / .018)
    return y * np.minimum(1, t / .006) * np.minimum(1, (s - t) / .25)
def drum(low, s): t = T(s); return np.sin(2 * np.pi * np.cumsum(low * (1 + 1.2 * np.exp(-t / .04))) / SR) * np.exp(-t / (s * .3)) * np.minimum(1, t / .003)
class Piece:
    def __init__(s, name, long, loop): s.name, s.N, s.loop = name, int(long * SR), loop; s.mix = np.zeros((s.N, 2))
    def put(s, at, y, gain, pan=0.):
        a = (pan + 1) * np.pi / 4; i = int(at * SR)
        if s.loop: i = (i + np.arange(len(y))) % s.N
        else: y = y[:max(0, s.N - i)]; i = slice(i, i + len(y))
        s.mix[i, 0] += y * gain * np.cos(a) * 1.41; s.mix[i, 1] += y * gain * np.sin(a) * 1.41
    def chord(s, at, long, ch, bright, gain, attack=None, release=None):
        a, r = attack or long * .4, release or min(1.6, long * .4)
        s.put(at, strings(ch[0] - 12, long, bright * .5, a, r), gain * 2.2)
        for j, n in enumerate(ch): s.put(at, strings(n + 12, long, bright, a, r), gain, (-.55, .55, 0)[j % 3])
    def tune(s, at, notes, beat, gain, up=0, player=piano, pan=.1):
        for n, l in notes:
            if n: s.put(at, player(n + up, min(l * beat + 2.6, 6.)) if player is piano else strings(n + up, l * beat + .35, 2600, .14, .4), gain, pan)
            at += l * beat
        return at
    def keep(s, rms, wet, cuts=()):
        L = s.N if s.loop else s.N + int(3.2 * SR)
        for c in range(2):
            t = T(3.2); h = rng.standard_normal(len(t)) * np.exp(-t / .75); h[:int(.02 * SR)] = 0; h = band(h, 160, 4200); h /= np.sqrt((h**2).sum())
            s.mix[:, c] += wet * np.fft.irfft(np.fft.rfft(s.mix[:, c], L) * np.fft.rfft(h, L), L)[:s.N]
        m = s.mix - s.mix.mean(0); m *= rms / np.sqrt((m**2).mean()); m = np.tanh(m * 1.1) / 1.1
        if not s.loop: n = int(2.5 * SR); m[-n:] *= np.linspace(1, 0, n)[:, None]
        m *= min(1., .93 / np.abs(m).max())
        with wave.open(os.path.join(OUT, s.name + ".wav"), "wb") as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes((m * 32767).astype("<i2").tobytes())
        print(s.name, "%.0f s peak %.2f" % (s.N / SR, np.abs(m).max()), "seam %.4f of %.4f" % (np.abs(m[0] - m[-1]).max(), np.abs(np.diff(m, axis=0)).max()) if s.loop else "", "by part:", " ".join("%.3f" % np.sqrt((m[int(a * SR):int(b * SR)]**2).mean()) for a, b in zip(cuts, cuts[1:])))
D, G, Bm, A, Em, Fm = (50, 57, 66), (43, 50, 59), (47, 54, 62), (45, 52, 61), (52, 55, 59), (54, 57, 61)
# Eli's song: it climbs, leans on the sixth, and always comes down one step short of home until the end.
SONG = [(69, 1), (74, 1), (78, 2), (76, 1), (74, 1), (71, 2), (69, 1), (74, 1), (76, 2), (78, 1), (76, 1), (76, 2)]
HOME = [(69, 1), (74, 1), (78, 2), (79, 1), (78, 1), (76, 2), (74, 1), (73, 1), (71, 1), (73, 1), (74, 4)]
def rock(p, at, ch, beat, bars, gain):
    for b in range(bars):
        for q, n in enumerate((ch[0], ch[1], ch[2], ch[1])): p.put(at + (b * 4 + q) * beat, piano(n + (12 if q else 0), 3.2, 1.3), gain * (1. if q == 0 else .62), (-.4, -.1, .3, -.1)[q])

# ---- under the scenes: 16 bars, 64 beats, 51.2 s
p = Piece("S_Heart", 51.2, True); b = .8
for i, ch in enumerate((D, Bm, G, A, D, Fm, G, A, Bm, G, D, A, Em, G, A, A)):
    rock(p, i * 4 * b, ch, b, 1, .15); p.chord(i * 4 * b, 4 * b + 1.4, ch, 700, .030)
p.tune(0, SONG, b, .30); p.tune(32 * b, [(None, 2)] + [(66, 2), (71, 2), (69, 2), (74, 3), (73, 1), (69, 4)], b, .24); p.tune(52 * b, [(67, 1), (71, 1), (74, 2), (73, 2), (69, 4)], b, .22)
p.keep(.075, .55)

# ---- the night the light went out: cuts at 6 13 19 26, ends at 33
p = Piece("S_Night", 33, False)
p.chord(0, 7, (38, 50, 57), 700, .06, 2.5); p.tune(1.2, [(69, 1), (74, 1), (77, 3)], .8, .26)
p.chord(6, 7.6, (46, 53, 62), 800, .06, 1.2); p.tune(6.4, [(69, 1), (74, 1), (77, 2), (76, 1), (74, 1), (70, 2)], .78, .28)
for q in range(24): p.put(13 + q * .25, strings((50, 57, 62, 57)[q % 4], .23, 1900, .01, .12), .15 + .003 * q, -.3 if q % 2 else .3)
for q in range(8): p.put(13 + q * .75, drum(48, 1.1), .42)
p.chord(13, 6.1, (38, 53, 57), 1500, .06, .4, .3); p.put(16, strings(74, 3.1, 2600, 1.2, .2), .09)
p.put(19, drum(34, 3.5), .5); p.chord(19.2, 7.2, (43, 50, 58), 600, .05, 1.8); p.tune(20.2, [(70, 2), (69, 2), (65, 3)], .9, .26)
p.tune(26.6, [(69, 1), (74, 1), (76, 4)], 1.05, .24); p.put(28.8, drum(32, 3.6), .55); p.put(29, strings(38, 3.8, 380, 1., 2.), .16)
p.keep(.10, .5, (0, 6, 13, 19, 26, 33))

# ---- the ending: cuts at 8 17 25 35 48 55 62, ends at 75
p = Piece("S_End", 75, False)
p.chord(0, 4.4, Bm, 900, .055, 1.6); p.chord(4, 4.6, G, 1100, .06, 1.2); p.tune(4.4, [(71, 1), (74, 1), (78, 2)], .9, .22)
rock(p, 8, D, .55, 1, .17); rock(p, 10.2, G, .55, 1, .17); rock(p, 12.4, Em, .55, 1, .16); rock(p, 14.6, A, .55, 1, .15); p.chord(8, 9.2, D, 600, .022, 2.5); p.tune(8, SONG[:9], .73, .30)
p.tune(18., [(69, 1), (74, 1), (78, 3), (76, 2)], .95, .24)  # alone, for Tomas
p.put(25, strings(81, 10.3, 2400, 5., .8), .050, .3); p.put(26, strings(50, 9.2, 500, 4., .6), .16)
for i, n in enumerate((69, 74, 76, 78, 81, 83)): p.put(28.4 + i * 1.05, piano(n, 4.), .15 + .02 * i, -.4 + .16 * i)  # one light after another
p.chord(31, 4.3, A, 1500, .055, 3., .4); p.put(35, drum(40, 3.), .42)
for i, (ch, l) in enumerate(((D, 3.3), (Bm, 3.25), (G, 3.25), (A, 3.3))): p.chord(35 + i * 3.25, l + .5, ch, 2000, .070, .5, .8); rock(p, 35 + i * 3.25, ch, .8125, 1, .16)
p.tune(35, SONG, .8125, .125, 0, strings); p.tune(35, SONG, .8125, .16, -12)
for i, ch in enumerate((G, D)): p.chord(48 + i * 3.5, 4., ch, 1500, .055, .8, .8); rock(p, 48 + i * 3.5, ch, .875, 1, .17)
p.tune(48.4, [(71, 1), (74, 1), (79, 2), (78, 2), (74, 1)], .875, .24)
for i, ch in enumerate((Bm, G, D, A)):
    at = 55 + i * 1.75; p.chord(at, 2., ch, 2400, .060, .1, .3)
    for q in range(8): p.put(at + q * .21875, strings((ch[0], ch[1], ch[2], ch[1])[q % 4] + 12, .21, 2600, .008, .1), .12, -.35 if q % 2 else .35)
    for q in (0, 3, 4, 6): p.put(at + q * .21875, drum(52 if q % 4 == 0 else 66, .9), .34 if q % 4 == 0 else .20)
p.tune(55, [(78, 2), (74, 2), (79, 2), (78, 1), (76, 1)], .875, .10, 0, strings)
p.put(62, drum(38, 3.4), .5); p.tune(62, HOME[:-1], .60, .13, 0, strings); p.tune(62, HOME[:-1], .60, .20, -12)
for at, ch, l in ((62, G, 2.7), (64.4, A, 2.7), (66.8, Bm, 1.5), (68., A, 1.5)): p.chord(at, l, ch, 2400, .072, .3, .5)
p.chord(69.2, 5.8, D, 2600, .085, .25, 4.); p.put(69.2, strings(86, 5.8, 3000, .8, 4.), .05, .2); p.put(69.2, strings(74, 5.8, 3000, .2, 4.), .11); p.put(69.2, piano(50, 5.8), .3); p.put(69.2, drum(38, 3.), .42)
p.keep(.115, .45, (0, 8, 17, 25, 35, 48, 55, 62, 75))
