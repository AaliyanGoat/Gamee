# Two more bikes for the garage: the scrambler and the streamliner. Run like make_models.py, whose shapes and helpers it borrows.
import re, os
HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "make_models.py"), encoding="utf-8").read().split("# The people of the crowd, and the rider's body")[0]
exec(re.sub(r"(?m)^\w+\(\); finish\(.*$", "", src))  # the helpers and shapes, without building the other models again

def crate(X, Z):
    box((X, 0, Z + .8), (44, 32, 1.8), "Wood", .4)
    for z in (4.6, 11, 17.4):
        for x in (X - 21, X + 21): box((x, 0, Z + z), (1.6, 32, 5.2), "Wood", .4)
        for y in (-15.4, 15.4): box((X, y, Z + z), (43, 1.6, 5.2), "Wood", .4)
    box((X, 0, Z + 3), (39, 28, 3.4), "Straw", 1)
    for x in (X - 13, X, X + 13):
        for y in (-7.5, 7.5): lathe((x, y, Z + 4), (0, 0, 1), [(0, 3.4), (3, 3.8), (6, 6), (11, 6.6), (16, 6.2), (20, 4), (25, 3.2), (26, 3.7)], "LampGlass", 16)
    for x in (X - 9, X + 9): tube([(x, -16.8, Z - 3), (x, -17, Z + 20), (x, 0, Z + 31), (x, 17, Z + 20), (x, 16.8, Z - 3)], 1., "Leather", 6)

# ------------------------------------------------------------------ scrambler: upright, knobbly tyres, pipes up out of the mud
Y = 0
def knobwheel():
    lathe((0, 0, 0), (0, 1, 0), [(-6.5, 22.5), (-8, 25), (-7.8, 27.5), (-5, 29.6), (0, 30.2), (5, 29.6), (7.8, 27.5), (8, 25), (6.5, 22.5)], "Rubber", 40, cap=False)
    for i in range(24):
        a = 2 * math.pi * i / 24; d = math.degrees(a)
        for y in ((-2.7, 2.7) if i % 2 else (0,)): box((30.6 * math.cos(a), y, 30.6 * math.sin(a)), (3.6, 4.2, 4.4), "Rubber", .5, (0, d, 0), seg=1)
        for s in (-1, 1): box((28.6 * math.cos(a), 6.6 * s, 28.6 * math.sin(a)), (4.4, 3.2, 4.2), "Rubber", .5, (0, d, 0), seg=1)
    lathe((0, 0, 0), (0, 1, 0), [(-4.8, 23.6), (-5.2, 22), (-3, 20.2), (3, 20.2), (5.2, 22), (4.8, 23.6)], "Dark", 40, cap=False)
    lathe((0, 0, 0), (0, 1, 0), [(-8, 3), (-7.8, 6.5), (-5, 7), (-4, 4), (4, 4), (5, 9), (6, 9.5), (7.4, 9), (8, 3)], "Steel", 20)
    for i in range(28):
        a = 2 * math.pi * i / 28; b = a + (.38 if i % 4 < 2 else -.38); s = 1 if i % 2 else -1; tube([(6 * math.cos(b), 4.6 * s, 6 * math.sin(b)), (20.8 * math.cos(a), 0, 20.8 * math.sin(a))], .5, "Steel", 5)
knobwheel(); finish("SM_ScramWheel")
def scrambler():
    body(True)
    # both pipes sweep up along the right-hand side, behind a pierced guard
    for z, k in ((0, 0), (8, 5)): tube([(22, 9 + k, -4), (24, 21 + k * .4, 3 + z), (4, 24, 13 + z), (-26, 21, 17 + z), (-54, 20, 21 + z)], 2.7, "Chrome", 12); tube([(-50, 20, 20.5 + z), (-94, 21, 28 + z)], (3.8, 4.8), "Steel", 14)
    box((-22, 25.4, 21), (40, 1.4, 15), "Dark", 1.5, (0, -8, 0))
    for x in (-34, -26, -18, -10): lathe((x, 26, 21 - (x + 22) * .14), (0, 1, 0), [(0, 2.6), (.5, 2.6)], "Chrome", 12)
    # number boards, guard under the engine, rack
    for s in (-1, 1): lathe((-52, 13.4 * s, 27 if s < 0 else 40), (0, s, 0), [(0, 10.5), (1.2, 10.5), (1.6, 9.8)], "Paint", 28)
    loft([oval(44, 9, -4, -8), oval(34, 12, -14, -18), oval(8, 13, -19, -22), oval(-26, 11, -18, -21)], "Steel", angle=60)
    for s in (-1, 1): tube([(-44, 13 * s, 33), (-70, 15 * s, 37), (-98, 15 * s, 37)], 1.1, "Dark", 8)
    crate(-74, 37)
scrambler(); finish("SM_ScramBody")
def scramfork():
    fork(True)
    tube([(-27, -24, 71), (-24, 0, 73), (-27, 24, 71)], 1.1, "Dark", 8)
    for y in (-7, -2.4, 2.4, 7): tube([(9, y, 38), (12.6, y, 49), (9, y, 60)], .5, "Dark", 5)
    for s in (-1, 1):
        for k in range(6): lathe((-7.4 - k * .55, 9.5 * s, 14 + k * 2.5), (-.2, 0, 1), [(0, 3.4), (.8, 4.4), (1.6, 3.4)], "Rubber", 14)
scramfork(); finish("SM_ScramFork")

# ------------------------------------------------------------------ streamliner: a land-speed machine under one long polished shell
def discwheel():
    lathe((0, 0, 0), (0, 1, 0), [(-5.4, 24), (-7, 26), (-6.6, 28.6), (-4.4, 31), (0, 32.1), (4.4, 31), (6.6, 28.6), (7, 26), (5.4, 24)], "Rubber", 48, cap=False, angle=60)
    for s in (-1, 1): lathe((0, 0, 0), (0, s, 0), [(5.2, 25), (6, 23.6), (6.6, 18), (8, 8), (8.2, 4), (8.6, 3.6), (8.6, .1)], "Chrome", 48, angle=50, cap=False); lathe((0, 6.2 * s, 0), (0, s, 0), [(0, 21), (.5, 20.6)], "Paint", 48)
discwheel(); finish("SM_StreamWheel")
def streamliner():
    # one shell from the nose to behind the knees, open where the front wheel comes out underneath
    loft([oval(125, 3, 18, 9), oval(121, 10, 28, 0), oval(113, 16, 39, -8), oval(100, 20, 50, -14), oval(84, 22.5, 59, -18), oval(66, 23, 64, -21), oval(50, 22, 63, -23), oval(34, 20.5, 50, -24), oval(16, 19, 36, -24), oval(-4, 16, 24, -23), oval(-18, 12, 10, -20)], "Paint", angle=80)
    loft([[(x, y * w, z + h * (1 - y**2)) for y in (-1, -.75, -.5, -.25, 0, .25, .5, .75, 1)] + [(x, y * w * .93, z - 1 + h * (1 - y**2)) for y in (1, .75, .5, .25, 0, -.25, -.5, -.75, -1)] for x, w, z, h in ((92, 9, 53, 3), (82, 13, 57, 9), (70, 15.5, 60, 15), (57, 15.5, 62, 18))], "Glass", angle=70)
    ball((118, 0, 23), (13, 13, 13), "Head", 20); lathe((117.5, 0, 23), (1, 0, .12), [(0, 8.4), (3.5, 8.2), (4, 6.8), (1, 6.6)], "Chrome", 28)
    for s in (-1, 1):
        # brass flashes, slots to let the heat out, spar, swingarm and footrest
        tube([(112, 15.6 * s, 26), (88, 21.6 * s, 28), (60, 23 * s, 25), (30, 20.6 * s, 14), (2, 16.8 * s, 4)], 1., "Brass", 8)
        for k in range(4): box((30 - k * 9, (20.4 - k * .9) * s, -4 - k * 1.2), (5.4, 1.6, 12), "Dark", .6, (0, 22, 0))
        tube([(40, 10 * s, 36), (16, 13 * s, 30), (-10, 13 * s, 18), (-22, 11 * s, 0)], 3.6, "Steel", 12)
        tube([(-18, 11 * s, -4), (-44, 13 * s, -5), (-68, 11.5 * s, -10)], (4.4, 3.2), "Steel", 12); lathe((-68, 10 * s, -10), (0, s, 0), [(0, 4.4), (4.5, 4.4), (5, 3.2)], "Chrome", 14)
        tube([(-22, 12 * s, -6), (-24, 23 * s, -7)], 1.3, "Steel", 8)
        # a megaphone down each side
        tube([(8, 12 * s, -20), (-20, 17 * s, -18), (-44, 19 * s, -14)], 2.6, "Chrome", 12); lathe((-42, 18.9 * s, -14.3), (-1, 0, .16), [(0, 2.8), (10, 3.6), (52, 7.2), (53, 6.6), (50, 5.8)], "Chrome", 24)
        # spats over the back wheel
        loft([[(x, (12.5 + .8 * math.sin((x + 106) / 76 * math.pi)) * s, zt), (x, (12.5 + 1.4 * math.sin((x + 106) / 76 * math.pi)) * s, (zt + zb) / 2), (x, 12 * s, zb), (x, 11 * s, zb), (x, 11 * s, zt)] for x, zt, zb in ((-30, 34, 12), (-46, 40, 6), (-68, 44, 4), (-90, 47, 10), (-106, 49, 26))], "Paint", angle=50)
    box((10, 0, 0), (44, 27, 30), "Dark", 4, seg=3); box((-10, 0, 0), (22, 24, 26), "Steel", 4)
    loft([oval(52, 7, 54, 40), oval(46, 13, 60, 37), oval(34, 18.5, 64.5, 33), oval(18, 19.5, 63, 31), oval(4, 16, 57, 31), oval(-8, 11.5, 48, 32), oval(-15, 8, 43, 33)], "Paint", angle=70)
    lathe((30, 0, 63.6), (-.06, 0, 1), [(0, 5.4), (1.6, 5.4), (2.2, 4.4)], "Brass", 20)
    loft([oval(0, 9, 45, 38), oval(-8, 13, 43.5, 36), oval(-22, 15.5, 43, 35), oval(-36, 15, 45, 36), oval(-46, 12, 49, 39)], "Leather", angle=80)
    loft([oval(-34, 14, 43, 31), oval(-50, 14.5, 52, 34), oval(-70, 14, 57, 38), oval(-92, 11, 58, 42), oval(-114, 6.5, 57, 47), oval(-130, 1.5, 55, 52)], "Paint", angle=70)
    # the fin
    loft([[(-98 - h * .55 - c * q, w * (1 if q < .99 else .2) * k, 56 + h) for q, k in ((0, .2), (.25, 1), (.7, .8), (1, 0), (.7, -.8), (.25, -1))] for h, c, w in ((-3, 36, 2.2), (8, 28, 1.7), (17, 18, 1.2), (21, 12, .7))], "Paint", angle=60)
    box((-128, 0, 58), (4, 3, 6), "Tail", 1); box((-116, 0, 44), (1.2, 17, 9), "Dark", .5, (0, 14, 0))
    crate(-72, 57)
streamliner(); finish("SM_StreamBody")
