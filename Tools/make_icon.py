# Draws the game's icon: the beacon and its beam in the dust. Run with Blender's Python: make_icon.py <file.ico>
import numpy as np, struct, sys, zlib, os
def png(a):
    h, w = a.shape[:2]; raw = b"".join(b"\0" + r.tobytes() for r in a)
    c = lambda k, d: struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
    return b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + c(b"IDAT", zlib.compress(raw, 9)) + c(b"IEND", b"")
def draw(n):
    S = n * 4; y, x = (np.mgrid[0:S, 0:S] + .5) / S; mix = lambda a, b, k: a + (b - a) * np.clip(k, 0, 1)[..., None]
    im = mix(np.array([.36, .13, .05]), np.array([.98, .62, .22]), y * 1.15 - .02)
    lx, ly = .60, .33; ang = np.arctan2(y - ly, lx - x); d = np.hypot(x - lx, y - ly)
    im = mix(im, np.array([1., .95, .80]), np.clip(1 - np.abs(ang + .20) / (.17), 0, 1)**.6 * (x < lx) * (1 - .35 * d))
    im = mix(im, np.array([1., .90, .62]), np.exp(-(d / .13)**2) * .95)
    dark = np.array([.075, .032, .018]); wide = .085 + .10 * (y - .40)
    tower = (np.abs(x - lx) < wide) & (y > .43); rail = (np.abs(x - lx) < .135) & (y > .41) & (y < .465); cap = (y > .175) & (y < .245) & (np.abs(x - lx) < (y - .165) * 1.35)
    posts = (y > .24) & (y < .42) & ((np.abs(np.abs(x - lx) - .078) < .012)); ground = y > .86 + .03 * np.sin(x * 9)
    im[tower | rail | cap | posts | ground] = dark
    im[(np.abs(x - lx) < .045) & (y > .265) & (y < .40)] = (1., .97, .86)
    for t in (.56, .70): im[(np.abs(x - lx) < .018) & (np.abs(y - t) < .032)] = (1., .72, .30)
    q = np.maximum(np.abs(x - .5) - .29, 0), np.maximum(np.abs(y - .5) - .29, 0); a = (np.hypot(*q) < .195).astype(float)
    im = np.dstack([im * a[..., None], a]).reshape(n, 4, n, 4, 4).mean((1, 3)); im[..., :3] /= np.maximum(im[..., 3:], 1e-6)
    return (np.clip(im, 0, 1) * 255 + .5).astype(np.uint8)
sizes = (16, 24, 32, 48, 64, 128, 256); P = [png(draw(n)) for n in sizes]; at = 6 + 16 * len(P); head = struct.pack("<HHH", 0, 1, len(P))
for n, p in zip(sizes, P): head += struct.pack("<BBBBHHII", n % 256, n % 256, 0, 0, 1, 32, len(p), at); at += len(p)
os.makedirs(os.path.dirname(sys.argv[1]), exist_ok=True); open(sys.argv[1], "wb").write(head + b"".join(P))
if len(sys.argv) > 2: open(sys.argv[2], "wb").write(P[-1])
