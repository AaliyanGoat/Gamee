# Turns photo-scanned surfaces from ambientCG (CC0, free for any use) into the game's tiling textures.
# Run with Blender: blender -b -P make_surfaces.py -- <folder with one unpacked 2K-JPG folder per surface> <texture out>
# *_D: RGB = colour multiplier (0.5 is neutral), A = roughness.  *_N: normal map (DirectX style).
# Paint is written as plain grey, so the game can give it any colour; brick, rust and mud keep a colour of their own, which the material leaves alone (see "Bare" in import_art.py).
import bpy, numpy as np, os, sys
SRC, OUT = sys.argv[sys.argv.index("--") + 1:][:2]
def pic(a, k, size=2048):
    p = "%s/%s/%s.jpg" % (SRC, a, k)
    if not os.path.exists(p): return None
    im = bpy.data.images.load(p); im.colorspace_settings.name = "Non-Color"; w, h = im.size
    x = np.empty(w * h * 4, np.float32); im.pixels.foreach_get(x); bpy.data.images.remove(im); x = x.reshape(h, w, 4)[..., :3]
    while x.shape[0] > size: x = (x[::2, ::2] + x[1::2, ::2] + x[::2, 1::2] + x[1::2, 1::2]) / 4
    return x
def save(name, rgb, a=None):
    h, w = rgb.shape[:2]; q = np.ones((h, w, 4), np.float32); q[..., :3] = np.clip(rgb, 0, 1)
    if a is not None: q[..., 3] = np.clip(a, .02, 1)
    im = bpy.data.images.new(name, w, h, alpha=True); im.colorspace_settings.name = "Non-Color"; im.alpha_mode = "CHANNEL_PACKED"; im.pixels.foreach_set(q.ravel()); im.filepath_raw = os.path.join(OUT, name + ".png"); im.file_format = "PNG"; im.save(); bpy.data.images.remove(im); print("SURFACE", name, w)
lin = lambda c: np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055)**2.4)
ss = lambda a, b, v: (lambda t: t * t * (3 - 2 * t))(np.clip((v - a) / (b - a), 0, 1))
def blur(a, r):
    f = np.fft.fftfreq(a.shape[0])[:, None]**2 + np.fft.fftfreq(a.shape[1])[None]**2; return np.real(np.fft.ifft2(np.fft.fft2(a) * np.exp(-2 * (np.pi * r)**2 * f)))
def scan(a, size=2048):
    c = pic(a, "Color", size); L = lin(c); ao = pic(a, "AmbientOcclusion", size); r = pic(a, "Roughness", size)[..., 0]; n = pic(a, "NormalDX", size)
    return c, L * (.35 + .65 * ao if ao is not None else 1), r, n
def even(L, keep, mean=.5):
    """Around the neutral grey, with part of its own colour, and no broad light and dark that would show as a pattern."""
    g = L.mean(-1); low = blur(g, 260); L = L * (np.median(g) / np.maximum(low, .01))[..., None]**.7; g = L.mean(-1, keepdims=True); q = g + (L - g) * keep; return q / np.median(g) * mean
for name, src in (("Plaster", "PaintedPlaster014"), ("Plaster2", "PaintedPlaster016")):
    c, L, r, n = scan(src); bare = ss(-.004, .030, blur(c[..., 0] - c[..., 2], 1.5)); g = L.mean(-1); q = g / np.median(g[bare < .1]) * .5; q = .5 + (q - .5) * 1.25
    B = L * 2.3; B = B.mean(-1, keepdims=True) + (B - B.mean(-1, keepdims=True)) * 1.25; B[..., 2] = np.minimum(B[..., 2], B[..., 0] - .10)
    save("T_%s_D" % name, q[..., None] * (1 - bare[..., None]) + np.clip(B, .02, 1) * bare[..., None], r); save("T_%s_N" % name, n)
c, L, r, n = scan("Bricks097"); save("T_Brick_D", even(L, .8, .46), r); save("T_Brick_N", n)
c, L, r, n = scan("PavingStones070"); green = ss(.02, .10, c[..., 1] - np.maximum(c[..., 0], c[..., 2])); g = L.mean(-1, keepdims=True); L = L * (1 - green[..., None]) + g * np.array([.80, .66, .46]) * green[..., None]; save("T_Street_D", even(L, .75), r); save("T_Street_N", n)
c, L, r, n = scan("PavingStones128"); L = L.mean(-1, keepdims=True)**.62 * (L / np.maximum(L.mean(-1, keepdims=True), 1e-3)); save("T_Paving_D", even(L, .6), r); save("T_Paving_N", n)
Y, X = (np.mgrid[0:2048, 0:2048] + .5) / 2048
c, L, r, n = scan("Concrete012"); seam = ss(.0, .0035, np.minimum(np.abs((X * 2) % 1 - .5), np.abs((Y * 2) % 1 - .5)) / 2); tie = ss(.009, .007, np.sqrt((((X * 4) % 1 - .5) / 4)**2 + (((Y * 4) % 1 - .5) / 4)**2)); q = even(L, .35); q = .5 + (q - .5) * 1.15
save("T_Concrete_D", q * (1 - .42 * (1 - seam) - .45 * tie)[..., None], r); h = seam * 1.6 - tie * 1.6; dx, dy = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * .5, (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * .5; m = n * 2 - 1; m[..., 0] -= dx; m[..., 1] += dy; m /= np.linalg.norm(m, axis=-1, keepdims=True); save("T_Concrete_N", m * .5 + .5)
c, L, r, n = scan("Asphalt031"); g = np.random.default_rng(4).standard_normal((512, 512)); big = np.kron(blur(g, 60) / blur(g, 60).std() * .75 + blur(g, 14) / blur(g, 14).std() * .3, np.ones((4, 4))); pud = ss(1.15, 1.5, blur(big, 3)); dust = ss(-.2, 1.4, -big)
q = even(L, .3); q = .5 + (q - .5) * .8; q = q * (1 - .42 * pud)[..., None] * (1 - dust[..., None] * .35) + np.array([.54, .47, .38]) * .35 * dust[..., None]; save("T_WetFloor_D", q, r * .8 * (1 - pud) + .05 * pud); m = n * 2 - 1; m[..., :2] *= (1 - pud * .97)[..., None]; save("T_WetFloor_N", m * .5 + .5)
c, L, r, n = scan("PaintedMetal010"); rust = ss(.08, .22, blur(c[..., 0] - c[..., 2], 1.)); g = L.mean(-1); q = g / np.median(g[rust < .1]) * .5; q = .5 + (q - .5) * 1.5; fl = blur(np.random.default_rng(2).standard_normal((2048, 2048)), 90); q = q * (1 + .10 * fl / fl.std()); B = L * 1.9 + .03; B[..., 2] = np.minimum(B[..., 2], B[..., 0] - .12)
save("T_Metal_D", q[..., None] * (1 - rust[..., None]) + np.clip(B, .015, 1) * rust[..., None], .42 * (1 - rust) + .82 * rust + (r - r.mean()) * .4); save("T_Metal_N", n)
c, L, r, n = scan("Planks037B"); turn = lambda a: np.rot90(a, 1).copy(); m = turn(n) * 2 - 1; m = np.stack([m[..., 1], -m[..., 0], m[..., 2]], -1); save("T_Wood_D", turn(even(L**.8, .45)), turn(r)); save("T_Wood_N", m * .5 + .5)
c, L, r, n = scan("Fabric036", 1024); q = even(L, .1); save("T_Cloth_D", .5 + (q - .5) * .8, np.clip(r, .7, 1)); save("T_Cloth_N", n)
# Water: ripples of many sizes, none of them repeating inside the picture
N = 1024; rng = np.random.default_rng(8); f = np.hypot(np.fft.fftfreq(N)[:, None] * N, np.fft.fftfreq(N)[None] * N * .75); f[0, 0] = 1; h = np.real(np.fft.ifft2(np.fft.fft2(rng.standard_normal((N, N))) * ((f > 3) & (f < 190)) / f**1.75)); h /= h.std()
dx, dy = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 5., (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 5.; q = 1 / np.sqrt(1 + dx * dx + dy * dy); save("T_Water_N", np.dstack([-dx * q * .5 + .5, dy * q * .5 + .5, q * .5 + .5]))
print("SURFACES DONE")
