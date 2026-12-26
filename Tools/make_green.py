# Street trees and ivy. Run like make_models.py, whose helpers it borrows. Leaves are real little shapes, seen from both sides.
import re, os
HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "make_models.py"), encoding="utf-8").read().split("# The people of the crowd, and the rider's body")[0]
exec(re.sub(r"(?m)^\w+\(\); finish\(.*$", "", src))  # the helpers and shapes, without building the other models again
rnd = random.Random(12); U = rnd.uniform

def leaves(spots, m):
    """spots = [(place, the way it faces, size)]. Each leaf is folded a little along its middle."""
    me = bpy.data.meshes.new("l"); v = []; f = []
    for c, d, s in spots:
        d = V(d).normalized(); a, b = frame(d); t = U(0, 6.28); u = a * math.cos(t) + b * math.sin(t); w = d.cross(u); c = V(c)
        P4 = [c - u * s, c + w * s * .5 + d * s * .16, c + u * s, c - w * s * .5 + d * s * .16]
        for back in (0, 1):
            n = len(v); v += [P(p - d * .4 * back) for p in P4]; f += [(n, n + 1, n + 2), (n, n + 2, n + 3)] if back else [(n, n + 2, n + 1), (n, n + 3, n + 2)]
    me.from_pydata(v, [], f); me.materials.append(mat(m)); o = bpy.data.objects.new("l", me); bpy.context.collection.objects.link(o); o["smooth"] = 0; parts.append(o)

def tree(tall, wide, count):
    lean = [(0, 0, 0), (U(-8, 8), U(-8, 8), tall * .3), (U(-16, 16), U(-16, 16), tall * .62)]
    tube(lean, (15, 9), "Wood", 9); top = V(lean[-1]); clumps = []
    for k in range(7):
        a = 6.28 * k / 7 + U(-.3, .3); r = wide * U(.35, .62); e = top + V((math.cos(a) * r, math.sin(a) * r, tall * U(.04, .26)))
        tube([top - V((0, 0, tall * U(.02, .14))), (top + e) / 2 + V((0, 0, 12)), e], (6, 2.4), "Wood", 5); clumps.append((e, wide * U(.36, .5)))
    clumps.append((top + V((0, 0, tall * .28)), wide * .5))
    dark, light = [], []
    for k in range(count):
        c, r = clumps[k % len(clumps)]; d = V((rnd.gauss(0, 1), rnd.gauss(0, 1), rnd.gauss(.15, 1))).normalized(); q = c + V((d.x, d.y, d.z * .72)) * r * U(.55, 1.12)
        (light if d.z > .1 and U(0, 1) < .6 else dark).append((q, d + V((U(-.5, .5), U(-.5, .5), .35)), U(11, 19)))
    # A dull core hides the hollow middle.
    for c, r in clumps: ball(c, (r * 1.15, r * 1.15, r * .8), "LeafDark", 8)
    leaves(dark, "Leaf"); leaves(light, "LeafLight")
    # A square of earth with an iron edge.
    box((0, 0, 1), (96, 96, 6), "LeafDark", 1, seg=1)
    for s in (-1, 1): box((51 * s, 0, 4), (7, 110, 10), "Stone", .6, seg=1); box((0, 51 * s, 4), (95, 7, 10), "Stone", .6, seg=1)

def ivy():  # grows on a wall behind it: the wall is y = 0, the leaves stand out toward -Y. About 300 wide and 560 tall.
    a, b = [], []
    for k in range(7):
        x = U(-90, 90); pts = [(x + U(-30, 30) * i, -2, 40 + i * U(85, 130)) for i in range(5)]; tube(pts, (2.6, .9), "Wood", 5)
        for i in range(105):
            t = U(0, 3.99); p = V(pts[int(t)]).lerp(V(pts[int(t) + 1]), t % 1); q = p + V((rnd.gauss(0, 24), -U(3, 15), rnd.gauss(0, 20)))
            if q.z > 6: (a if U(0, 1) < .6 else b).append((q, (U(-.6, .6), -1, U(-.1, .8)), U(8, 13)))
    leaves(a, "Leaf"); leaves(b, "LeafLight")

def planter():  # a window box full of flowers, 150 long, hung on a wall at y = 0
    box((0, -13, 0), (150, 24, 20), "Clay", 1.4, taper=1.06); g, r = [], []
    for k in range(80): (r if U(0, 1) < .34 else g).append(((U(-70, 70), -13 + U(-13, 13), 13 + U(-3, 15)), (U(-.6, .6), U(-1, .2), U(.2, 1)), U(6, 11)))
    for k in range(26): g.append(((U(-70, 70), -28 + U(-3, 3), U(-22, 8)), (U(-.4, .4), -1, .3), U(6, 10)))
    leaves(g, "Leaf"); leaves(r, "Fruit")

tree(560, 185, 1500); finish("SM_Tree0"); tree(690, 215, 1750); finish("SM_Tree1"); ivy(); finish("SM_Ivy"); planter(); finish("SM_Planter")
