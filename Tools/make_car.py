# The delivery car, and the town car that joins the traffic. Run like make_models.py, whose shapes and helpers it borrows.
# Both stand on the ground at z = 0 and face +X. Wheels are separate so they can turn.
import re, os
HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "make_models.py"), encoding="utf-8").read().split("# The people of the crowd, and the rider's body")[0]
exec(re.sub(r"(?m)^\w+\(\); finish\(.*$", "", src))  # the helpers and shapes, without building the other models again
AX, WY = 106, 60  # axles fore and aft of the middle, wheels out from it

def crate(X, Y, Z):
    box((X, Y, Z + .8), (44, 32, 1.8), "Wood", .4)
    for z in (4.6, 11, 17.4):
        for x in (X - 21, X + 21): box((x, Y, Z + z), (1.6, 32, 5.2), "Wood", .4)
        for y in (-15.4, 15.4): box((X, Y + y, Z + z), (43, 1.6, 5.2), "Wood", .4)
    box((X, Y, Z + 3), (39, 28, 3.4), "Straw", 1)
    for x in (X - 13, X, X + 13):
        for y in (Y - 7.5, Y + 7.5): lathe((x, y, Z + 4), (0, 0, 1), [(0, 3.4), (3, 3.8), (6, 6), (11, 6.6), (16, 6.2), (20, 4), (25, 3.2), (26, 3.7)], "LampGlass", 14)

def carwheel():  # outer face toward +Y
    lathe((0, 0, 0), (0, 1, 0), [(-6.5, 21.5), (-8.4, 24), (-8.2, 28), (-5.4, 31.2), (0, 32), (5.4, 31.2), (8.2, 28), (8.4, 24), (6.5, 21.5)], "Rubber", 40, cap=False)
    for y in (-3.4, 0, 3.4): lathe((0, 0, 0), (0, 1, 0), [(y - 1.1, 31.4), (y - .8, 32.4), (y + .8, 32.4), (y + 1.1, 31.4)], "Rubber", 40, cap=False)
    lathe((0, 0, 0), (0, 1, 0), [(-5.4, 23), (-5.8, 21), (-3, 19.4), (3.4, 19.4), (6, 21), (6.2, 22.6), (5.4, 23)], "Paint", 40, cap=False)
    for i in range(12): a = 2 * math.pi * i / 12; tube([(6.4 * math.cos(a), 3.4, 6.4 * math.sin(a)), (20 * math.cos(a), 1.6, 20 * math.sin(a))], (2., 1.5), "Paint", 8)
    lathe((0, 0, 0), (0, 1, 0), [(-7, 9), (1, 9), (3.4, 8.4)], "Dark", 24); lathe((0, 0, 0), (0, 1, 0), [(3, 8), (6.4, 7.6), (8.6, 5.4), (9.4, 1)], "Chrome", 24, angle=60)

def under(M):
    """Everything below the waist: frame, wings, running boards, bonnet, radiator, lamps and bumpers."""
    box((0, 0, 27), (300, 104, 22), "Dark", 3)
    for x in (-AX, AX): tube([(x, -WY + 8, 32), (x, WY - 8, 32)], 4, "Steel", 10)
    # bonnet, with a sharp crease along the top and vents down the sides
    loft([oval(150, 27, 98, 42, .55), oval(140, 29, 101, 41, .55), oval(110, 34, 104, 40, .55), oval(78, 42, 107, 39, .5), oval(56, 53, 110, 38, .42), oval(46, 61, 111, 37, .34)], M, angle=60)
    tube([(151, 0, 98.6), (110, 0, 104.6), (50, 0, 111)], .9, "Chrome", 8)
    for s in (-1, 1):
        for k in range(8): box((128 - k * 7.4, (31.6 + k * 1.15) * s, 74), (3.6, 2.4, 24), M, .8, (0, 12, 4 * s), seg=1)
    # radiator in a bright shell, tall and a little pointed
    loft([oval(149, 28.5, 101, 39, .5), oval(156, 28.5, 102, 38, .5), oval(158.5, 26.5, 100, 40, .5)], "Chrome", angle=50); loft([oval(157, 23.5, 94, 44, .5), oval(159.4, 23.5, 94, 44, .5)], "Dark", angle=50)
    for k in range(11): y = -20 + k * 4; h = 23 - .012 * y * y; box((160, y, 69), (1.6, 1.1, 2 * h), "Chrome", .3, seg=1)
    lathe((155, 0, 101), (0, 0, 1), [(0, 3.6), (3, 3.6), (4, 2.6)], "Chrome", 16); loft([[(150 - h * .9, y * w, 104 + h + z) for y, z in ((-1, 0), (0, 1.6), (1, 0), (0, -1.6))] for h, w in ((0, 1.4), (5, 4.5), (9, 1))], "Chrome", angle=60)
    for s in (-1, 1):
        # wings: over the wheel, then a long sweep down to the running board
        def wing(X, pts, w):
            rings = []
            for i, (x, z) in enumerate(pts):
                a, b = pts[max(i - 1, 0)], pts[min(i + 1, len(pts) - 1)]; t = V((b[0] - a[0], 0, b[1] - a[1])).normalized(); n = V((-t.z, 0, t.x)); n = n if n.z > 0 or (abs(n.z) < .05 and (x - X) * n.x > 0) else -n; c = V((x, 0, z)); rr = []
                for y, d in ((-w, -1), (-w * .8, 2.2), (-w * .3, 4.6), (w * .3, 4.6), (w * .8, 2.2), (w, -3.5), (w - 1.6, -3.7), (w * .76, .6), (w * .3, 2.8), (-w * .3, 2.8), (-w * .78, .6), (-w + 1.4, -1)): rr.append(c + n * d + V((0, (WY + 1) * s + y * s, 0)))
                rings.append(rr)
            loft(rings, M, angle=70)
        over = lambda X, a0, a1, r=38.5: [(X + r * math.cos(math.radians(a)), 32 + r * math.sin(math.radians(a))) for a in range(a0, a1 + 1, 12)]
        wing(AX, over(AX, -6, 130) + [(74, 57), (64, 46), (54, 36), (44, 31)], 13.5); wing(-AX, [(-50, 31), (-58, 36), (-66, 48), (-73, 57)] + over(-AX, 48, 180), 13.5)
        box((-3, (WY + 1) * s, 29.5), (104, 25, 3.4), "Dark", 1.2); tube([(-54, (WY + 14) * s, 30), (48, (WY + 14) * s, 30)], 1, "Chrome", 8)
        for k in range(5): tube([(-50, (WY - 7 + k * 4.4) * s, 31.4), (44, (WY - 7 + k * 4.4) * s, 31.4)], .6, "Rubber", 6)
        # big round lamps on a bar
        lathe((126, 41 * s, 84), (1, 0, 0), [(-6, 2), (-3, 8), (4, 13), (13, 15), (18, 15.2)], "Chrome", 28, angle=60); lathe((144, 41 * s, 84), (1, 0, 0), [(0, 15.8), (2.2, 15.8), (2.8, 14)], "Chrome", 28); ball((144.4, 41 * s, 84), (8, 27.5, 27.5), "Head", 22)
        tube([(133, 41 * s, 70), (133, 40 * s, 58)], 1.6, "Chrome", 8)
        lathe((-160, 48 * s, 60), (-1, 0, 0), [(0, 5), (5, 5.4), (6, 4.6)], "Chrome", 16); ball((-166, 48 * s, 60), (4, 8.6, 8.6), "Tail", 14)
        for x in (164, -172): tube([(x - 14 * (1 if x > 0 else -1), 30 * s, 36), (x, 30 * s, 40)], 2, "Steel", 8)
    tube([(133, -40, 75), (138, 0, 73), (133, 40, 75)], 1.5, "Chrome", 8)
    for x in (165, -173): k = 1 if x > 0 else -1; loft([[(x - k * (abs(y) / 70)**2 * 9 + k * a, y, 42 + b) for a, b in ((0, -5), (2.4, -3.4), (3, 0), (2.4, 3.4), (0, 5), (-1, 0))] for y in range(-68, 69, 8)], "Chrome", angle=60)
    box((-176, 0, 54), (1.4, 34, 11), "Wood", .5)

def door(M, s):
    """A curved side from the bonnet to the back of the cab, below the window."""
    loft([[(x, (61 - (max(0, z - 80) / 30)**2 * 1.5 + 2.2 * math.sin((x + 58) / 106 * math.pi)) * s - d * s, z) for z, d in ((35, 0), (50, -1.2), (70, -1.6), (90, -1), (104, 0), (109, 1), (110, 3.4), (106, 5), (70, 4), (35, 4))] for x in range(48, -61, -9)], M, angle=60)
    for x in (43, -34): tube([(x, 63.6 * s, 40), (x, 65 * s, 70), (x, 63.4 * s, 106)], .45, "Dark", 5)
    tube([(48, 64.2 * s, 96), (-6, 66.4 * s, 96), (-58, 64.2 * s, 96)], .9, "Chrome", 8); tube([(-24, 66.6 * s, 90), (-24, 69.6 * s, 90), (-13, 69.6 * s, 89)], .9, "Chrome", 8)

def roof(M, back):
    """A shallow dome from the windscreen to x = back."""
    xs = [44 + (back - 44) * i / 12 for i in range(13)]; rings = []
    for i, x in enumerate(xs):
        e = min(1, .55 + 2.2 * min(i / 12, (12 - i) / 12)); y = lambda q: q * 60
        rings.append([(x, y(q), 160 + 8 * e * (1 - q * q)) for q in (-1, -.92, -.7, -.35, 0, .35, .7, .92, 1)] + [(x, y(q) * .97, 157 + 5 * (1 - q * q)) for q in (.96, .6, 0, -.6, -.96)])
    loft(rings, M, angle=60)
    for s in (-1, 1): tube([(47, 58.6 * s, 108), (42, 58 * s, 134), (36, 57.4 * s, 160)], (2.8, 2.4), M, 10); tube([(45, 60 * s, 160), (0, 61.6 * s, 160.5), (back, 60 * s, 160)], 1.2, M, 8)
    tube([(37, -57, 159), (39, 0, 161), (37, 57, 159)], 2.2, M, 10); tube([(47, -57, 111), (49, 0, 112), (47, 57, 111)], 1.4, "Chrome", 8)
    loft([[(38 + a, y, 163 - abs(a) * .12 + b) for a, b in ((0, 0), (14, -5), (14.4, -6.4), (0, -1.6))] for y in range(-54, 55, 12)], "Dark", angle=60)  # sun visor

DY = -12  # where the driver sits: far enough in for both elbows
def deliverycar():
    under("Paint")
    for s in (-1, 1): door("Paint", s)
    roof("Paint", -60)
    # back of the cab, with an opening to look out of
    box((-59, 0, 72), (4, 122, 74), "Paint", 1.5); box((-59, 0, 157), (4, 118, 9), "Paint", 1.5)
    for s in (-1, 1): box((-58, 49 * s, 132), (6, 21, 50), "Paint", 2)
    box((-6, -12, 15), (76, 60, 18), "Dark", 3)  # floor pan, which hides the boots
    # inside
    box((-32, 0, 56), (44, 112, 14), "Leather", 4, seg=3); box((-53, 0, 82), (9, 112, 42), "Leather", 4, (0, -6, 0), seg=3); box((41, 0, 99), (7, 112, 18), "Wood", 1.5)
    for y in (DY - 9, DY + 3, DY + 15): lathe((37.6, y, 100), (-1, 0, 0), [(0, 5), (1.6, 5), (2, 4.2)], "Brass", 18)
    c, ax = V((35, DY, 86)), V((-.62, 0, .78)).normalized(); u = V((0, 1, 0)); w = ax.cross(u)
    ring = [c + (u * math.cos(a) + w * math.sin(a)) * 30 for a in (2 * math.pi * i / 32 for i in range(33))]; tube(ring, 1.5, "Dark", 8, smoothpath=False)
    for a in (90, 210, 330): tube([c, c + (u * math.cos(math.radians(a)) + w * math.sin(math.radians(a))) * 29.4], .9, "Chrome", 6)
    lathe(c, ax, [(-3, 4), (1.4, 4.4), (2.4, 3)], "Brass", 18); tube([c, c - ax * 34], 1.8, "Dark", 10)
    # the wooden bed, full of the delivery
    box((-111, 0, 60), (102, 122, 5), "Wood", 1)
    for s in (-1, 1):
        for k in range(3): box((-111, 60 * s, 70 + k * 11), (102, 3, 8.6), "Wood", .7, seg=1)
        for x in (-64, -95, -127, -158): box((x, 62.4 * s, 80), (5, 2.6, 40), "Dark", .6, seg=1)
        box((-111, 61 * s, 101.4), (104, 6, 2.4), "Dark", .8)
    for k in range(3): box((-161.6, 0, 70 + k * 11), (3, 120, 8.6), "Wood", .7, seg=1)
    for y in (-40, 0, 40): box((-164, y, 80), (2.6, 5, 40), "Dark", .6, seg=1)
    box((-162, 0, 101.4), (6, 124, 2.4), "Dark", .8)
    for x in (-86, -134):
        for y in (-37, 0, 37): crate(x, y, 63)
    for y in (-37, 0, 37): tube([(-62, y, 99), (-86, y, 97), (-134, y, 97), (-160, y, 99)], .8, "Leather", 6)
    # luggage on the roof: a rack, a roll of canvas and a trunk
    for s in (-1, 1): tube([(24, 46 * s, 168), (22, 47 * s, 175), (-46, 47 * s, 175), (-48, 46 * s, 168)], 1.1, "Brass", 8); tube([(-12, 47 * s, 175), (-12, 47 * s, 166)], .9, "Brass", 6)
    for x in (20, -12, -44): tube([(x, -47, 174), (x, 47, 174)], .9, "Brass", 8)
    lathe((-34, -42, 184), (0, 1, 0), [(0, 6), (1, 9), (42, 9.6), (83, 9), (84, 6)], "Canvas", 20, angle=60); box((2, 12, 184), (34, 56, 18), "Leather", 2.4, seg=3)
    for y in (-8, 32): box((2, y, 184), (35, 4, 19), "Brass", 1)
    for y in (-28, 28): tube([(-46, y, 175), (-40, y, 193), (-28, y, 193), (-22, y, 175)], .8, "Leather", 6)
    # spare wheel in the left wing, horn, mirror
    lathe((58, -68, 62), (0, -1, 0), [(-6, 18), (-7, 24), (-4, 28), (4, 28), (7, 24), (6, 18)], "Rubber", 32); lathe((58, -68, 62), (0, -1, 0), [(2, 19), (6, 17), (8, 6), (8.6, .5)], "Paint", 28, angle=60)
    lathe((122, 0, 116), (1, 0, .05), [(-22, 1.2), (-6, 1.8), (2, 4), (6, 8), (7, 8.4), (6.4, 7)], "Brass", 20)
    tube([(100, 0, 105), (104, 0, 115)], 1.2, "Brass", 8)
    for s in (-1, 1): tube([(46, 60 * s, 118), (50, 72 * s, 126)], .8, "Chrome", 6); lathe((50, 74 * s, 128), (-1, 0, 0), [(-2, 3), (0, 7), (1, 7.2)], "Chrome", 18)

def towncar():
    under("Main")
    for s in (-1, 1): door("Main", s)
    roof("Main", -96)
    loft([oval(-58, 62, 110, 37, .34), oval(-90, 62, 110, 37, .36), oval(-122, 58, 106, 38, .4), oval(-146, 51, 92, 40, .5), oval(-160, 42, 70, 42, .6)], "Main", angle=60)
    for s in (-1, 1):
        loft([[(x, (57.4 - k) * s, z) for z, k in ((109, 0), (134, .6), (160, 1.6), (160, 3), (109, 2))] for x in (44, -4, -52, -88)], "Pane", angle=60)
        for x in (-6, -54): tube([(x, 58.6 * s, 108), (x, 57.4 * s, 160)], 2.2, "Main", 8)
        tube([(-98, 57 * s, 108), (-94, 57 * s, 160)], (5, 4), "Main", 10)
    loft([[(46 - (z - 110) * .2, y, z) for z in (110, 160)] + [(44 - (z - 110) * .2, y, z) for z in (160, 110)] for y in (-55, 0, 55)], "Pane", angle=60)
    loft([[(-122 + (z - 104) * .46, y, z) for z in (104, 160)] + [(-119 + (z - 104) * .46, y, z) for z in (160, 104)] for y in (-56, 0, 56)], "Main", angle=60); box((-111, 0, 136), (3, 62, 22), "Pane", 1.5, (0, 24.6, 0))
    box((-150, 0, 98), (30, 78, 32), "Leather", 4, (0, -4, 0), seg=3)  # a trunk strapped on behind
    for y in (-22, 22): box((-150, y, 98), (31, 5, 33), "Brass", 1, (0, -4, 0))

carwheel(); finish("SM_CarWheel")
deliverycar(); finish("SM_CarBody")
towncar(); finish("SM_TownCar")
