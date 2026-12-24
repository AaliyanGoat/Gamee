# Tiling surface textures, drawn from scratch with numpy. Run with Blender's Python.
# *_D: RGB = colour multiplier (0.5 is neutral), A = roughness.  *_N: normal map (DirectX style).
import bpy, numpy as np, os, sys
OUT = sys.argv[sys.argv.index("--") + 1]
N = 1024
rng = np.random.default_rng(11)
fx = np.fft.fftfreq(N)[:, None] * N; fy = np.fft.fftfreq(N)[None, :] * N
FR = np.sqrt(fx**2 + fy**2); FR[0, 0] = 1

def noise(lo, hi, p=1.0, stretch=None):
    """Tiling noise between two frequencies, scaled to 0..1."""
    f = FR if stretch is None else np.sqrt((fx * stretch[0])**2 + (fy * stretch[1])**2) + 1e-6
    a = np.fft.fft2(rng.standard_normal((N, N))) * ((f >= lo) & (f <= hi)) / f**p
    r = np.real(np.fft.ifft2(a)); r = (r - r.mean()) / (r.std() + 1e-9)
    return np.clip(r * 0.2 + 0.5, 0, 1)
def step(a, b, x): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def cells(nx, ny, jitter):
    """Distance to nearest and second-nearest cell point, plus the cell id. Tiles."""
    Y, X = np.mgrid[0:N, 0:N] / N
    d1 = np.full((N, N), 9.); d2 = d1.copy(); idx = np.zeros((N, N), int)
    for j in range(ny):
        for i in range(nx):
            cx = (i + .5 + (.5 if j % 2 else 0) + jitter * (rng.random() - .5)) / nx; cy = (j + .5 + jitter * (rng.random() - .5)) / ny
            dx = (X - cx + .5) % 1 - .5; dy = (Y - cy + .5) % 1 - .5
            d = np.sqrt((dx * nx)**2 + (dy * ny)**2)
            near = d < d1
            d2 = np.where(near, d1, np.minimum(d2, d)); idx = np.where(near, j * nx + i, idx); d1 = np.where(near, d, d1)
    return d1, d2, idx
def bricks(rows, cols, gap):
    Y, X = np.mgrid[0:N, 0:N] / N
    r = np.floor(Y * rows).astype(int); x = X * cols + (r % 2) * .5; c = np.floor(x).astype(int) % cols
    u = x % 1; v = (Y * rows) % 1
    e = np.minimum(np.minimum(u, 1 - u) * rows / cols * 2.2, np.minimum(v, 1 - v))
    return step(gap * .4, gap, e), rng.random((rows, cols))[r, c]
def save(name, px, alpha=None):
    a = np.ones((N, N, 4), np.float32); a[..., :3] = np.clip(px, 0, 1)
    if alpha is not None: a[..., 3] = np.clip(alpha, 0.02, 1)
    im = bpy.data.images.new(name, N, N, alpha=True); im.colorspace_settings.name = "Non-Color"; im.alpha_mode = "CHANNEL_PACKED"
    im.pixels.foreach_set(a[::-1].ravel()); im.filepath_raw = os.path.join(OUT, name + ".png"); im.file_format = "PNG"; im.save()
def surface(name, col, rough, h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength; dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    n = np.dstack([-dx, -dy, np.ones((N, N))]); n /= np.linalg.norm(n, axis=2, keepdims=True)
    save("T_%s_D" % name, col, rough); save("T_%s_N" % name, n * .5 + .5)
def rgb(v, tint=(1, 1, 1)): return np.dstack([v * t for t in tint])
def mix(a, b, m): return a * (1 - m[..., None]) + b * m[..., None]

fine, mid, big = noise(60, 400, .3), noise(8, 60, .8), noise(1, 7, 1.2)
streak = noise(3, 200, .7, (1, .06)) if False else noise(2, 120, .8, (6, .7))
# Old plaster with brick showing through where it has fallen off
b, bid = bricks(26, 10, .12)
hole = step(.70, .735, big * .62 + mid * .38 + .06)
rim = step(.655, .70, big * .62 + mid * .38 + .06) * (1 - hole)
pl = .50 + (mid - .5) * .30 + (fine - .5) * .10 - step(.55, .9, streak) * .20
c = mix(rgb(pl, (1, .98, .95)), rgb(.30 + .16 * bid * b + (fine - .5) * .1, (1.15, .78, .62)) * (0.55 + .45 * b)[..., None], hole)
c = mix(c, rgb(np.full((N, N), .66)), rim * .5)
crack = step(.016, .0, np.abs(noise(2, 14, 1.) - .5)) * step(.5, .62, mid)
surface("Plaster", c * (1 - .45 * crack)[..., None], .86 + (fine - .5) * .1, (1 - hole) * 3.2 + hole * b * 1.6 + fine * .5 + mid * .6 - crack * 1.2, 1.3)
# Concrete: cast panels, tie holes, water stains
Y, X = np.mgrid[0:N, 0:N] / N
seam = step(.0, .006, np.minimum(np.abs((X * 2) % 1 - .5), np.abs((Y * 2) % 1 - .5)) / 2)
tie = step(.012, .009, np.sqrt((((X * 4) % 1 - .5) / 4)**2 + (((Y * 4) % 1 - .5) / 4)**2))
v = (.52 + (mid - .5) * .26 + (big - .5) * .22 + (fine - .5) * .10 - step(.52, .9, streak) * .22) * (1 - .45 * (1 - seam)) * (1 - .4 * tie)
pit = step(.70, .78, fine)
surface("Concrete", rgb(v, (1, .98, .95)), .78 + (mid - .5) * .25, seam * 2.2 - tie * 2 + mid * .5 + fine * .4 - pit * .7, 1.2)
# Street: worn setts with packed dirt over them
d1, d2, cid = cells(16, 16, .38)
sett = step(.03, .24, d2 - d1); tone = rng.random(256)[cid]
dirt = step(.47, .62, big * .6 + mid * .4)
c = mix(rgb((.36 + .26 * tone + (fine - .5) * .16) * (.45 + .55 * sett), (1, .97, .93)), rgb(.52 + (mid - .5) * .25 + (fine - .5) * .14, (1.08, .98, .86)), dirt * .85)
surface("Street", c, .82 - .16 * sett * (1 - dirt) + (fine - .5) * .1, sett * 2.6 * (1 - dirt * .85) + fine * .5 + mid * .8, 1.3)
# Wet floor: smooth concrete with puddles (low roughness, flat normal)
pud = step(.50, .60, big * .75 + mid * .25)
v = .52 + (mid - .5) * .22 + (fine - .5) * .12
surface("WetFloor", rgb(v * (1 - .45 * pud)), .50 * (1 - pud) + .05 * pud + (mid - .5) * .16 * (1 - pud), (fine * .7 + mid * .6 + seam * 1.5) * (1 - pud * .96), 1.1)
# Rusty painted metal
rust = step(.50, .60, mid * .55 + big * .45 + (fine - .5) * .25)
c = mix(rgb(.50 + (mid - .5) * .12 + (fine - .5) * .05), rgb(.42 + (fine - .5) * .45 + (mid - .5) * .3, (1.35, .74, .42)), rust)
surface("Metal", c, .42 + rust * .42 + (fine - .5) * .1, (1 - rust) * .8 + rust * fine * 1.2, 1.2)
# Planks
pid = np.floor(X * 6).astype(int); g = np.minimum((X * 6) % 1, 1 - (X * 6) % 1); gap = step(.012, .05, g)
grain = noise(4, 300, .5, (.10, 1.)) if False else noise(6, 300, .5, (5, .6))
v = (.42 + .24 * rng.random(6)[pid] + (grain - .5) * .55) * (.3 + .7 * gap)
surface("Wood", rgb(v, (1.05, .98, .88)), .80 + (grain - .5) * .2, gap * 2.5 + grain * 1.4, 1.2)
# Woven cloth / leather grain
w = .5 + .25 * np.sin(X * 2 * np.pi * 128) * np.sin(Y * 2 * np.pi * 128)
surface("Cloth", rgb(.5 + (mid - .5) * .3 + (w - .5) * .16 + (big - .5) * .15), .92 + (fine - .5) * .08, w * .9 + mid * 1.6, .9)
# Looked-after paint and chrome: faint scuffs only
scuff = step(.66, .74, noise(20, 200, .6))
surface("Clean", rgb(.50 + (big - .5) * .10 - scuff * .05), .46 + (mid - .5) * .10 + scuff * .14, big * .2, .2)
# Facade for far-away blocks: 4 x 4 windows per tile
u = (X * 4) % 1; w_ = (Y * 4) % 1; cid = (np.floor(X * 4) + 4 * np.floor(Y * 4)).astype(int)
win = ((np.abs(u - .5) < .17) & (np.abs(w_ - .5) < .24)).astype(float)
shut = ((np.abs(u - .5) >= .17) & (np.abs(u - .5) < .30) & (np.abs(w_ - .5) < .24)).astype(float) * (rng.random(16)[cid] > .35)
ledge = (np.abs(w_ - .02) < .03).astype(float)
v = .52 + (mid - .5) * .28 + (big - .5) * .2 - step(.55, .9, streak) * .2
c = mix(mix(rgb(v), rgb(v * .5, (.7, 1.05, .95)), shut), rgb(np.full((N, N), .07)), win)
surface("Facade", c * (1 + .25 * ledge)[..., None], .85 - .6 * win, (1 - win) * 3 + ledge * 2 + shut, 1.2)
# Cloud cover: billows over broad banks, red = thickness
save("T_Clouds_D", rgb(np.clip((noise(1, 8, 1.1) - .5) * .75 + (noise(6, 200, 1.35, (1, .55)) - .5) * .7 + .5, 0, 1)), np.ones((N, N)))
print("TEXTURES DONE", sorted(os.listdir(OUT)))
