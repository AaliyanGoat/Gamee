# The fishing boat that comes home, and the keeper's hand lantern. Run like make_models.py, whose shapes and helpers it borrows.
# The boat floats at z = 0 and faces +X; the lantern stands on its base.
import re, os
HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "make_models.py"), encoding="utf-8").read().split("# The people of the crowd, and the rider's body")[0]
exec(re.sub(r"(?m)^\w+\(\); finish\(.*$", "", src))

def boat():
    # hull: sections from the stern to the stem, open at the top. (x, half width, height of the rail, depth of the keel)
    secs = [(-560, 130, 150, -40), (-480, 165, 138, -70), (-300, 190, 122, -90), (-60, 196, 118, -95), (180, 176, 134, -92), (360, 126, 168, -80), (480, 62, 206, -55), (548, 10, 236, -10)]
    def ring(x, w, top, keel, inset=0.):
        P = [(1., 1.), (.985, .55), (.90, .12), (.66, -.45), (.30, -.86), (.05, -1.)]
        half = [(max(w - inset, 2) * a, (top * b if b > 0 else -keel * b)) for a, b in P]
        return [(x, -y, z) for y, z in half] + [(x, y, z) for y, z in reversed(half)]
    loft([ring(*s) for s in secs], "Paint", angle=40)
    loft([[(x, y, z) for y, z in ((-w * .985, t * .52 - 3), (w * .985, t * .52 - 3), (w * .985, t * .52 + 3), (-w * .985, t * .52 + 3))] for x, w, t, _ in secs[:-1]], "Wood", angle=30)
    for s in (-1, 1):
        tube([(x, w * s, t) for x, w, t, _ in secs], (7, 5), "Wood", 10); tube([(x, (w * .99 + 2) * s, t * .62) for x, w, t, _ in secs[:-1]], (4, 4), "Wood", 8)
    # wheelhouse aft, with windows all round and a roof that hangs over
    box((-300, 0, 150), (230, 190, 170), "Wood", 5); box((-300, 0, 242), (268, 226, 10), "Dark", 4)
    box((-183, 0, 186), (4, 160, 50), "Bulb", 2)
    for y in (-53, 0, 53): box((-181, y, 186), (6, 6, 54), "Wood", 1)
    for s in (-1, 1): box((-290, 95.5 * s, 186), (150, 3, 46), "Bulb", 2); box((-290, 96.5 * s, 186), (6, 4, 50), "Wood", 1)
    lathe((-370, 0, 246), (0, 0, 1), [(0, 24), (70, 22), (74, 26), (90, 26)], "Dark", 18)
    # mast, boom, stays, and the lamp at the top
    tube([(40, 0, 60), (44, 0, 720)], 9, "Wood", 12); tube([(46, 0, 210), (-150, 0, 330)], 6, "Wood", 10)
    for a in ((520, 0, 236), (-540, 100, 150), (-540, -100, 150), (60, 188, 122), (60, -188, 122)): tube([a, (44, 0, 690)], 1.4, "Dark", 6)
    lathe((44, 0, 726), (0, 0, 1), [(0, 12), (4, 13), (6, 10)], "Brass", 16); ball((44, 0, 748), (26, 26, 34), "Bulb", 16); lathe((44, 0, 766), (0, 0, 1), [(0, 14), (10, 6), (14, 1)], "Brass", 16)
    # nets, floats and barrels on deck
    for x, y, r in ((190, 40, 34), (150, -50, 40), (250, -20, 30)): ball((x, y, 82), (r * 2.2, r * 2, r), "Straw", 14)
    for x, y in ((-90, 110), (-60, -118)): lathe((x, y, 62), (0, 0, 1), [(0, 24), (30, 29), (60, 29), (88, 24)], "Wood", 18); lathe((x, y, 62), (0, 0, 1), [(20, 29), (28, 30), (30, 29)], "Dark", 18, cap=False)
    for i in range(6): ball((280 - i * 34, (118 + i * 9) * (1 if i % 2 else -1), 140 - i * 3), (26, 26, 26), "Tail" if i % 3 == 0 else "Straw", 12)

def lantern():
    lathe((0, 0, 0), (0, 0, 1), [(0, 9), (3, 9.4), (5, 8), (8, 5.6), (10, 6.2)], "Brass", 24)
    lathe((0, 0, 10), (0, 0, 1), [(0, 5.4), (4, 7.4), (9, 7.6), (14, 5.6), (17, 4.6)], "LampGlass", 24); ball((0, 0, 17.5), (4.4, 4.4, 8), "Bulb", 14)
    lathe((0, 0, 27), (0, 0, 1), [(0, 6), (3, 6.4), (6, 3.4), (9, 3), (10, 4), (12, 1)], "Brass", 24)
    for s in (-1, 1): tube([(0, 8.6 * s, 4), (0, 9.4 * s, 16), (0, 6 * s, 29)], .7, "Brass", 8)
    tube([(0, -7, 30), (0, -7.5, 42), (0, 0, 49), (0, 7.5, 42), (0, 7, 30)], .7, "Brass", 8)

boat(); finish("SM_Boat")
lantern(); finish("SM_Lantern")
