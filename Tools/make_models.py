# Builds every model in the game with Blender and exports FBX.
# Coordinates below are Unreal's: centimetres, X forward, Y right, Z up.
import bpy, bmesh, math, os, sys, random
from mathutils import Vector, Matrix
OUT = sys.argv[sys.argv.index("--") + 1]
random.seed(4)
V = Vector
bpy.ops.wm.read_factory_settings(use_empty=True)
parts = []

def P(p): return V((p[0] / 100, -p[1] / 100, p[2] / 100))
def mat(name): return bpy.data.materials.get(name) or bpy.data.materials.new(name)
def obj(bm, m, smooth=True, bevel=0, seg=2, angle=40):
    me = bpy.data.meshes.new("m"); bm.normal_update()  # P() mirrors Y, so cached normals are stale
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("o", me); bpy.context.collection.objects.link(o); me.materials.append(mat(m))
    if bevel:
        b = o.modifiers.new("b", "BEVEL"); b.width = bevel / 100; b.segments = seg; b.limit_method = "ANGLE"; b.angle_limit = math.radians(35); b.harden_normals = False
    o["smooth"] = angle if smooth else 0
    parts.append(o); return o
def box(c, s, m, bevel=1., rot=(0, 0, 0), taper=1., seg=2):
    """rot = (roll, pitch, yaw) degrees; taper scales the top."""
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1)
    for v in bm.verts:
        if v.co.z > 0: v.co.x *= taper; v.co.y *= taper
        v.co = V((v.co.x * s[0], v.co.y * s[1], v.co.z * s[2]))
    R = Matrix.Rotation(math.radians(rot[2]), 3, "Z") @ Matrix.Rotation(math.radians(-rot[1]), 3, "Y") @ Matrix.Rotation(math.radians(rot[0]), 3, "X")
    for v in bm.verts: v.co = P(R @ v.co + V(c))
    return obj(bm, m, bevel=bevel, seg=seg)
def frame(d):
    d = d.normalized(); u = d.cross(V((0, 0, 1)) if abs(d.z) < .95 else V((1, 0, 0))).normalized(); return u, d.cross(u)
def loft(rings, m, cap=True, closed=False, **k):
    bm = bmesh.new(); R = [[bm.verts.new(P(p)) for p in r] for r in rings]; n = len(R[0])
    for i in range(len(R) - (0 if closed else 1)):
        a, b = R[i], R[(i + 1) % len(R)]
        for j in range(n): bm.faces.new((a[j], a[(j + 1) % n], b[(j + 1) % n], b[j]))
    if cap and not closed: bm.faces.new(R[0]); bm.faces.new(R[-1])
    return obj(bm, m, **k)
def tube(pts, r, m, n=10, smoothpath=True, **k):
    pts = [V(p) for p in pts]
    if smoothpath and len(pts) > 2:
        q = []; e = [pts[0]] + pts + [pts[-1]]
        for i in range(1, len(e) - 2):
            for s in range(5):
                t = s / 5; a, b, c, d = e[i - 1:i + 3]
                q.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t**3))
        pts = q + [pts[-1]]
    rings = []; u = None
    for i, p in enumerate(pts):
        d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        if u is None: u, w = frame(d)
        else: u = (u - d * u.dot(d)).normalized(); w = d.cross(u)
        rr = r[0] + (r[1] - r[0]) * i / (len(pts) - 1) if isinstance(r, tuple) else r
        rings.append([p + (u * math.cos(a) + w * math.sin(a)) * rr for a in (2 * math.pi * j / n for j in range(n))])
    return loft(rings, m, **k)
def lathe(c, axis, prof, m, n=24, **k):
    """prof = [(distance along axis, radius)]"""
    d = V(axis).normalized(); u, w = frame(d)
    return loft([[V(c) + d * h + (u * math.cos(a) + w * math.sin(a)) * max(r, .05) for a in (2 * math.pi * j / n for j in range(n))] for h, r in prof], m, **k)
def ball(c, s, m, n=20, rot=0):
    bm = bmesh.new(); bmesh.ops.create_uvsphere(bm, u_segments=n, v_segments=max(6, n // 2), radius=.5); R = Matrix.Rotation(math.radians(-rot), 3, "Y")
    for v in bm.verts: v.co = P(R @ V((v.co.x * s[0], v.co.y * s[1], v.co.z * s[2])) + V(c))
    return obj(bm, m, angle=180)
def arc(c, r, a0, a1, w, m, thick=1.2, drop=3., n=14):
    """Curved mudguard in the XZ plane."""
    rings = []
    for i in range(n + 1):
        a = math.radians(a0 + (a1 - a0) * i / n); d = V((math.cos(a), 0, math.sin(a))); C = V(c); y = V((0, w / 2, 0))
        rings.append([C + d * (r - drop) - y, C + d * r - y * .8, C + d * (r + 1.5), C + d * r + y * .8, C + d * (r - drop) + y,
                      C + d * (r - drop) + y * .88, C + d * (r - thick) + y * .7, C + d * (r + 1.5 - thick), C + d * (r - thick) - y * .7, C + d * (r - drop) - y * .88])
    return loft(rings, m, angle=60)
def flesh(caps, m, voxel=1.1, tris=1500):
    """Blend tapered capsules into one soft shape: bodies and clothing."""
    made = []
    for a, ra, b, rb in caps:
        tube([a, b], (ra, rb), m, n=14); ball(a, (ra * 2,) * 3, m, 14); ball(b, (rb * 2,) * 3, m, 14); made += parts[-3:]; del parts[-3:]
    o = join(made); md = o.modifiers.new("r", "REMESH"); md.mode = "VOXEL"; md.voxel_size = voxel / 100
    s = o.modifiers.new("s", "SMOOTH"); s.factor = .5; s.iterations = 5
    apply(o); d = o.modifiers.new("d", "DECIMATE"); d.ratio = min(1, tris / max(1, len(o.data.polygons) * 2)); apply(o)
    o.data.materials.clear(); o.data.materials.append(mat(m)); o["smooth"] = 180; parts.append(o); return o
def apply(o):
    dg = bpy.context.evaluated_depsgraph_get(); me = bpy.data.meshes.new_from_object(o.evaluated_get(dg)); o.modifiers.clear(); o.data = me
def join(obs):
    for o in bpy.data.objects: o.select_set(o in obs)
    bpy.context.view_layer.objects.active = obs[0]
    if len(obs) > 1: bpy.ops.object.join()
    return obs[0]
def finish(name, unit=None, tile=100., far=0):
    """Join, unwrap at real-world scale and export. unit=(x,y,z) squeezes the model into a 1 m cube so the route builder can size it."""
    global parts
    closed = bad = 0
    for o in parts:
        b = bmesh.new(); b.from_mesh(o.data)
        if all(e.is_manifold for e in b.edges): closed += 1; bad += b.calc_volume(signed=True) <= 0
        b.free()
    print("FACING", name, "closed parts", closed, "of", len(parts), "inside-out", bad)
    for o in parts:
        apply(o); ang = o.get("smooth", 40)
        for p in o.data.polygons: p.use_smooth = ang > 0
        if 0 < ang < 180: o.data.set_sharp_from_angle(angle=math.radians(ang))
    o = join(parts); parts = []; me = o.data; o.name = name
    uv = (me.uv_layers[0] if me.uv_layers else me.uv_layers.new(name="UV")).data
    for p in me.polygons:
        ax = max(range(3), key=lambda i: abs(p.normal[i])); a, b = [(1, 2), (0, 2), (0, 1)][ax]
        for li in p.loop_indices: co = me.vertices[me.loops[li].vertex_index].co; uv[li].uv = (co[a] * 100 / tile, co[b] * 100 / tile)
    if unit:
        lo = [min(v.co[i] for v in me.vertices) for i in range(3)]; hi = [max(v.co[i] for v in me.vertices) for i in range(3)]
        for v in me.vertices: v.co = V([(v.co[i] - (lo[i] + hi[i]) / 2) / (hi[i] - lo[i]) for i in range(3)])
        print("SIZE", name, [round((hi[i] - lo[i]) * 100) for i in range(3)])
    for x in bpy.data.objects: x.select_set(x is o)
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + ".fbx"), use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE", use_tspace=False, bake_anim=False, path_mode="STRIP")
    me.calc_loop_triangles(); print("MODEL", name, len(me.loop_triangles), "tris", [m.name for m in me.materials])
    if far:  # a light version for people in the distance
        d = o.modifiers.new("d", "DECIMATE"); d.ratio = far / len(me.loop_triangles); apply(o); o.name = name + "Far"
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + "Far.fbx"), use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE", use_tspace=False, bake_anim=False, path_mode="STRIP")
        o.data.calc_loop_triangles(); print("MODEL", name + "Far", len(o.data.loop_triangles), "tris")
    bpy.data.objects.remove(o)

# ------------------------------------------------------------------ bike
Y = -30
def wheel():
    prof = [(-6, 23.5), (-6.6, 26), (-6.2, 29), (-4, 31.3), (0, 32), (4, 31.3), (6.2, 29), (6.6, 26), (6, 23.5)]
    lathe((0, 0, 0), (0, 1, 0), prof, "Rubber", 40, cap=False)
    for i in range(36):
        a = 2 * math.pi * i / 36; s = 1 if i % 2 else -1
        box((31.4 * math.cos(a), 2.6 * s, 31.4 * math.sin(a)), (2, 5.4, 3.4), "Rubber", .4, (0, math.degrees(a), 0), seg=1)
    lathe((0, 0, 0), (0, 1, 0), [(-4.6, 24.6), (-5, 23), (-3, 21), (3, 21), (5, 23), (4.6, 24.6)], "Chrome", 40, cap=False)
    lathe((0, 0, 0), (0, 1, 0), [(-8, 3), (-7.8, 6.5), (-5, 7), (-4, 4), (4, 4), (5, 9), (6, 9.5), (7.4, 9), (8, 3)], "Steel", 20)
    for i in range(28):
        a = 2 * math.pi * i / 28; b = a + (.38 if i % 4 < 2 else -.38); s = 1 if i % 2 else -1
        tube([(6 * math.cos(b), 4.6 * s, 6 * math.sin(b)), (21.6 * math.cos(a), 0, 21.6 * math.sin(a))], .42, "Chrome", 5)
wheel(); finish("SM_Wheel")

def body():
    # engine: flat twin with finned barrels
    box((8, Y, -2), (44, 22, 26), "Steel", 4, seg=3); box((-22, Y, 0), (22, 20, 24), "Steel", 4)
    lathe((26, Y, 0), (1, 0, 0), [(0, 13), (4, 13), (7, 9), (8, 3)], "Chrome", 24)
    for s in (-1, 1):
        reach = 20 if s < 0 else 13
        for k in range(8): lathe((10, Y + s * (11 + k * reach / 8), 0), (0, s, 0), [(0, 10.5), (1.1, 10.5)], "Steel", 18)
        lathe((10, Y + s * 11, 0), (0, s, 0), [(0, 7.5), (reach, 7.5)], "Dark", 16)
        lathe((10, Y + s * (11 + reach), 0), (0, s, 0), [(0, 10.5), (3, 10.5), (5, 7), (5.5, 2)], "Chrome", 18)
        tube([(16, Y + s * (18 + reach / 3), -7), (8, Y + s * 20, -15), (-20, Y + s * 18, -15), (-52, Y + s * 17, -12), (-92, Y + s * 18, -7)], 3, "Chrome", 12)
        tube([(-50, Y + s * 17, -12), (-94, Y + s * 18, -6.5)], (4.2, 5.2), "Chrome", 14)
        # frame
        tube([(50, Y + s * 3, 40), (36, Y + s * 9, -8), (20, Y + s * 11, -17), (-30, Y + s * 11, -17), (-66, Y + s * 11, -8)], 1.9, "Dark", 8)
        tube([(48, Y + s * 3, 44), (0, Y + s * 6, 33), (-34, Y + s * 9, 28), (-66, Y + s * 11, -6)], 1.9, "Dark", 8)
        tube([(-40, Y + s * 11, 24), (-64, Y + s * 12, -4)], 3, "Chrome", 10)
        # panniers
        box((-70, Y + s * 19, 14), (42, 14, 30), "Leather", 4, seg=3); box((-70, Y + s * 26.5, 20), (43, 2, 19), "Leather", 1)
        for x in (-80, -60): box((x, Y + s * 27.8, 14), (3, 1.4, 24), "Dark", .4); box((x, Y + s * 28.8, 9), (4.4, 1, 4), "Chrome", .3)
    # tank
    rings = []
    for x, w, h, z in [(48, 5, 5, 42), (45, 10, 9, 42), (36, 14.5, 13, 41), (22, 16, 14, 39.5), (6, 14, 12, 38), (-6, 9.5, 8.5, 36.5), (-11, 5, 5, 35.5)]:
        rings.append([(x, Y + w * math.copysign(abs(math.cos(a))**.8, math.cos(a)), z + h * math.copysign(abs(math.sin(a))**.8, math.sin(a)) * (.75 if math.sin(a) < 0 else 1)) for a in (2 * math.pi * j / 24 for j in range(24))])
    loft(rings, "Paint", angle=70)
    lathe((26, Y, 52), (0, 0, 1), [(0, 4.5), (2.4, 4.5), (3, 3.5)], "Chrome", 18)
    for s in (-1, 1): ball((24, Y + s * 14.4, 41), (24, 4, 9), "Brass", 16)
    # seat, rear guard, pack, lamp
    rings = []
    for x, w, h in [(-6, 6, 3), (-12, 11, 5), (-24, 14.5, 6), (-36, 14.5, 6.5), (-46, 11, 8), (-50, 6, 6)]:
        rings.append([(x, Y + w * math.cos(a), 34 + h * math.sin(a)) for a in (2 * math.pi * j / 18 for j in range(18))])
    loft(rings, "Leather", angle=80)
    arc((-68, Y, -6), 37, 15, 190, 18, "Paint")
    box((-70, Y, 36), (44, 34, 2), "Dark", .5)
    lathe((-68, Y - 27, 46), (0, 1, 0), [(0, 4), (.5, 9), (3, 10), (51, 10), (53.5, 9), (54, 4)], "Canvas", 20)
    for y in (-16, 0, 16): lathe((-68, Y + y, 46), (0, 1, 0), [(-1.5, 10.6), (1.5, 10.6)], "Leather", 20)
    lathe((-101, Y, 22), (-1, 0, 0), [(0, 5), (1, 6.5), (4, 6.5), (4.5, 5.5)], "Chrome", 18); ball((-105.5, Y, 22), (9, 12, 12), "Tail", 16)
    box((-104, Y, 11), (1.4, 19, 11), "Dark", .6)
    # sidecar frame and tub
    C = 34
    for x in (-32, 34): tube([(x, Y + 8, -12), (x, C - 24, -12), (x, C + 26, -13)], 2.3, "Dark", 8)
    for y in (C - 20, C + 22): tube([(-52, y, -13), (62, y, -13)], 2.3, "Dark", 8)
    tube([(28, Y + 6, 26), (24, C - 20, -10)], 1.8, "Chrome", 8)
    rings = []
    for x, w, zt, zb in [(76, 3, 11, 5), (72, 9, 17, -1), (60, 15, 24, -7), (42, 20, 29, -10), (18, 22, 31, -11), (-20, 22, 31, -11), (-50, 20, 30, -10), (-58, 17, 27, -7)]:
        r = []
        for j in range(24):
            a = 2 * math.pi * j / 24; cx, sz = math.cos(a), math.sin(a)
            r.append((x, C + w * math.copysign(abs(cx)**.55, cx), (zt + zb) / 2 + (zt - zb) / 2 * math.copysign(abs(sz)**.6, sz)))
        rings.append(r)
    loft(rings, "Paint", angle=60)
    box((-14, C, 31.5), (78, 36, 2.5), "Dark", 1)
    tube([(26, C - 19, 31), (26, C - 19, 33), (26, C + 19, 33), (26, C + 19, 31)], 1.2, "Leather", 8, smoothpath=False)
    rings = [[(30 - z * .35, C + y * (1 - z / 90), 31 + z) for y in (-17, -9, 0, 9, 17)] + [(28.8 - z * .35, C + y * (1 - z / 90), 31 + z) for y in (17, 9, 0, -9, -17)] for z in (0, 8, 16, 21)]
    loft(rings, "Glass"); lathe((74, C + 6, 24), (1, 0, 0), [(-6, 3), (-3, 5), (2, 5.5), (3, 4.6)], "Chrome", 16)
    # the cargo: lamp glass packed in an open crate
    for x in (-48, 18):
        for z in (37, 45, 53): box((x, C, z), (2, 38, 6.4), "Wood", .5)
    for y in (C - 18, C + 18):
        for z in (37, 45, 53): box((-15, y, z), (66, 2, 6.4), "Wood", .5)
    for x in (-47, 17):
        for y in (C - 17, C + 17): box((x, y, 45), (4, 4, 27), "Wood", .5)
    box((-15, C, 36), (62, 33, 5), "Straw", 1)
    for x in (-37, -15, 7):
        for y in (C - 9, C + 9):
            lathe((x, y, 39), (0, 0, 1), [(0, 3.4), (3, 3.8), (6, 7), (11, 8.6), (16, 7.6), (20, 4.2), (25, 3.4), (26, 3.9)], "LampGlass", 18); lathe((x, y, 37), (0, 0, 1), [(0, 4), (3, 4.4)], "Brass", 14)
    for x in (-34, 4): box((x, C, 58.4), (3, 41, 1), "Leather", .3)
    arc((-8, 72, -10), 37, 10, 172, 19, "Paint"); tube([(-8, C + 20, -12), (-8, 64, -10)], 2.4, "Steel", 10)
    for x in (-38, 22): tube([(x, C + 20, -10), (x * .9, 66, 20)], 1.2, "Dark", 6)
body(); finish("SM_BikeBody")

def fork():  # pivot is the steering head at (72, Y, 0)
    for s in (-1, 1):
        tube([(8, 9.5 * s, -12), (-8, 9.5 * s, 34)], 3, "Steel", 14); tube([(-7, 9.5 * s, 30), (-18, 9.5 * s, 60)], 2.1, "Chrome", 12)
        tube([(8, 9.5 * s, -10), (26, 9 * s, 14)], .8, "Dark", 6)
        tube([(-18, 4 * s, 62), (-19, 16 * s, 68), (-28, 29 * s, 67), (-37, 38 * s, 64)], 1.4, "Chrome", 10)
        tube([(-31, 32 * s, 66), (-41, 42 * s, 62.5)], 2.2, "Rubber", 12); tube([(-25, 27 * s, 67), (-27, 41 * s, 65)], .7, "Chrome", 6)
        tube([(-25, 25 * s, 68), (-22, 31 * s, 82)], .7, "Chrome", 6); lathe((-22, 32 * s, 86), (-1, 0, 0), [(-2, 3), (0, 6), (1, 6.2)], "Chrome", 16)
        lathe((8, 9 * s, -10), (0, s, 0), [(0, 3.5), (4, 3)], "Chrome", 12)
    box((-9, 0, 35), (9, 26, 4), "Dark", 1.2, (0, 20, 0)); box((-17, 0, 58), (9, 26, 4), "Dark", 1.2, (0, 20, 0))
    lathe((-9, 0, 49), (1, 0, 0), [(-2, 3), (2, 9), (8, 11), (14, 11.6), (16, 11.6)], "Paint", 28); lathe((6, 0, 49), (1, 0, 0), [(0, 12.2), (2.2, 12.2)], "Chrome", 28); ball((8, 0, 49), (6, 22, 22), "Head", 22)
    for y in (-6, 6): lathe((-17, y, 62), (-.5, 0, 1), [(0, 5), (4, 5.2), (4.6, 4.6)], "Chrome", 16)
    arc((8, 0, -10), 37, 28, 165, 17, "Paint")
fork(); finish("SM_BikeFork")

# ------------------------------------------------------------------ faces
# Heads are separate so they can turn. Their origin is the base of the neck, 146 cm up.
NECK = 146.
FACE_Z = [142, 146, 148.6, 150.2, 151, 151.7, 152.5, 153.3, 154, 154.5, 154.9, 155.25, 155.6, 156, 156.5, 157.1, 157.7, 158.2, 158.8, 159.6, 160.5, 161.4, 162.2, 162.9, 163.6, 164.3, 165, 165.8, 167, 169, 171.2, 173.2, 174.6, 175.3]
FACE_Y = [0, .55, 1.1, 1.7, 2.4, 3.1, 3.8, 4.6, 5.5, 6.4]
# height: front, back, half width
SKULL = [(142, 5, -5.8, 5.7), (146, 4.4, -5.8, 5.2), (148.6, 4.7, -5.8, 5.1), (150.2, 6.3, -6, 5.2), (151, 7.9, -6.2, 5.3), (152.5, 8.6, -6.6, 5.7), (155.5, 8.7, -7.6, 6.4), (159, 8.7, -8.9, 7), (163, 8.5, -9.6, 7.35), (167, 8.8, -9.8, 7.5), (171.2, 7.4, -8.8, 6.7), (173.2, 5.7, -7.2, 5.4), (174.6, 3.4, -4.8, 3.5), (175.3, .8, -1.6, 1)]
def skull(z, k):
    for a, b in zip(SKULL, SKULL[1:]):
        if a[0] <= z <= b[0]: u = (z - a[0]) / (b[0] - a[0]); return a[k] + (b[k] - a[k]) * u
def hump(y, z, y0, z0, sy, sz): return math.exp(-((abs(y) - y0) / sy)**2 - ((z - z0) / sz)**2)
def step(a, b, v): v = max(0, min(1, (v - a) / (b - a))); return v * v * (3 - 2 * v)
def facepoint(z, y, side, fem, nose):
    """A point on the head: side = 1 front half, -1 back half."""
    jaw = 1 - (.10 if fem else 0) * (1 - step(155, 162, z)) * step(148, 151, z)
    w = skull(z, 3) * jaw; y = max(-w, min(w, y)); r = (1 - (abs(y) / w)**2.25)**(1 / 2.25)
    if side < 0: return V((-1 + (skull(z, 2) + 1) * r, y, z))
    x = -1 + (skull(z, 1) + 1) * r
    n = step(165.2, 159.4, z) * 2.7 * step(157.4, 158.9, z) * nose + .35 * hump(0, z, 0, 164, 1, 1.6)
    x += n * math.exp(-(y / (.75 + .55 * step(163, 159, z)))**2)
    x += hump(y, z, 1.45, 158.9, .55, .75) * .9 * nose
    x -= hump(y, z, 3.1, 163.2, 1.75, 1.25) * 1.5
    x += hump(y, z, 2.9, 165.5, 2.1, .8) * (.25 if fem else .85) + hump(y, z, 4.7, 160.2, 1.5, 1.7) * (.7 if fem else .5)
    full = 1.35 if fem else 1
    x += (hump(y, z, .5, 156.25, 1.7, .5) * .65 + hump(y, z, 0, 154.75, 1.7, .55) * .75) * full - hump(y, z, 0, 155.5, 2.5, .28) * .55 - hump(y, z, 0, 153.6, 1.8, .5) * .3
    x += hump(y, z, 0, 152.1, 1.9, 1) * (.4 if fem else .9)
    return V((x, y, z))
def facegrid(fem, nose, zs, ys):
    G = []
    for z in zs:
        w = skull(z, 3); f = min(1, w / 7.4); row = [(y * f, 1) for y in ys] + [(w * .97, 1), (w * 2, 1), (w * .9, -1), (w * .62, -1), (w * .3, -1)]
        G.append([facepoint(z, y, s, fem, nose) for y, s in row] + [facepoint(z, 0, -1, fem, nose)] + [facepoint(z, -y, s, fem, nose) for y, s in reversed(row[1:])])
    return G
def cover(fem, m, amount, zs=None, ys=(0, 1.1, 2.2, 3.3, 4.6, 5.8)):
    """Hair, beards and head cloths: the head's own surface pushed outwards where amount(p) > 0 and sunk below it elsewhere, so edges are smooth."""
    G = facegrid(fem, 0, zs or FACE_Z[1::2] + [175.3], ys); out = []
    for row in G:
        c = V((-1, 0, min(row[0].z, 167)))
        for i, p in enumerate(row):
            d = (p - c); d = d.normalized() if d.length > .1 else V((0, 0, 1)); a = max(-.9, amount(p)); out.append(a); row[i] = p + d * a
    o = loft(G, m, angle=180); n = len(G[0]); bm = bmesh.new(); bm.from_mesh(o.data); bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if all(out[v.index] <= -.6 for v in f.verts)], context="FACES"); bm.to_mesh(o.data); bm.free(); return o

# ------------------------------------------------------------------ rider, pivot (-22, Y, 42)
def rider():
    flesh([((0, 0, 4), 15, (3, 0, 22), 15.5), ((3, 0, 22), 15.5, (9, 0, 42), 16.5), ((9, -13, 47), 8.5, (9, 13, 47), 8.5), ((8, -8, 34), 13, (8, 8, 34), 13), ((10, 0, 50), 8, (12, 0, 58), 6.5)] +
          [c for s in (-1, 1) for c in (((9, 17 * s, 48), 7.6, (24, 27 * s, 34), 6.2), ((24, 27 * s, 34), 6.2, (47, 34 * s, 25), 4.6))], "Jacket", 1.2, 2600)
    for s in (-1, 1):
        flesh([((49, 35 * s, 24.5), 4.4, (54, 37 * s, 23.5), 4.6), ((44, 33 * s, 26), 5.4, (48, 34 * s, 25), 5)], "Leather", .8, 500)
        flesh([((0, 9 * s, 0), 10.5, (34, 19 * s, -4), 8), ((34, 19 * s, -4), 8, (22, 21 * s, -34), 5.8)], "Trousers", 1.1, 1000)
        flesh([((25, 21 * s, -26), 6.8, (20, 21 * s, -48), 5.8), ((20, 21 * s, -52), 5.2, (38, 22 * s, -54), 4.4)], "Leather", .9, 700)
        box((28, 21.5 * s, -58), (28, 10, 2.4), "Dark", .8); lathe((23.5, 21 * s, -30), (.2, 0, 1), [(0, 7.2), (2.4, 7.2)], "Dark", 14)
        lathe((34, 19 * s, -4), (1, 0, .2), [(4, 7.5), (8.5, 5.5), (9.5, 2)], "Leather", 14)
    flesh([((8, 0, 49), 10.5, (12, 0, 57), 9.2), ((2, -8, 52), 6, (1, 8, 53), 6)], "Scarf", .9, 700)
    flesh([((-2, 7, 53), 4, (-14, 12, 50), 3), ((-14, 12, 50), 3, (-28, 11, 53), 3.4), ((-28, 11, 53), 3.4, (-42, 15, 49), 2.2)], "Scarf", .8, 400)
    loft([[p + V((17, 0, -91)) for p in r] for r in facegrid(False, 1.05, FACE_Z, FACE_Y)], "Skin", angle=180)
    for s in (-1, 1):  # gloved fingers wrapped round the grips
        a, b = V((62.5, 32.5 * s, 23.9)), V((54, 41 * s, 20.9)); g = (b - a).normalized(); u = V((0, 0, 1)); u = (u - g * u.dot(g)).normalized(); w = g.cross(u); w = w if w.x > 0 else -w
        for k in range(4):
            c = a + (b - a) * (.2 + .24 * k); tube([c + (u * math.sin(q) + w * math.cos(q)) * 3.1 for q in (math.radians(d) for d in (150, 105, 60, 15, -35, -80))], (1.35, 1.05), "Leather", 7)
        c = a + (b - a) * .1; tube([c + (u * math.sin(q) + w * math.cos(q)) * 3.2 - g * h for q, h in ((math.radians(170), 0), (math.radians(215), .8), (math.radians(265), 1.4))], (1.5, 1.1), "Leather", 7)
    lathe((14.5, 0, 74), (-.12, 0, 1), [(-7, 12.8), (-3, 13.4), (2, 13.2), (7, 11), (10.5, 6.5), (11.8, 1)], "Helmet", 28, angle=70)
    lathe((14.5, 0, 74), (-.12, 0, 1), [(-7.6, 13.4), (-6, 13.6)], "Leather", 28); box((29, 0, 75.5), (9, 19, 1.6), "Leather", .7, (0, -14, 0))
    for s in (-1, 1): lathe((26, 5 * s, 72), (1, .25 * s, 0), [(-2, 4.6), (1.4, 4.6), (2, 3.6)], "Brass", 16); ball((27.6, 5.2 * s, 72), (2.4, 7, 7), "Glass", 12); box((15, 12.6 * s, 66), (6, 2, 12), "Leather", 1)
    box((-3, -2, 30), (2, 5, 46), "Leather", .6, (24, -20, 0)); box((1, 0, 14), (33, 33, 4.5), "Leather", 1.4)
    box((-18, -14, 14), (12, 16, 15), "Canvas", 3, seg=3)
rider(); finish("SM_Rider")
def coat():  # trails back from the waist; origin at the hem of the jacket
    rings = []
    for i in range(9):
        t = i / 8; w = 17 + 9 * t; x = -46 * t; z = -4 * t
        top = [(x, w * (j / 6 - 1), z + 1.8 * math.sin(j * 1.35 + t * 5) * (.3 + t) - 7 * abs(j / 6 - 1)**3) for j in range(13)]
        rings.append(top + [(a, b, c - 1.1) for a, b, c in reversed(top)])
    loft(rings, "Jacket", angle=80)
coat(); finish("SM_RiderCoat")

# ------------------------------------------------------------------ crowd: jointed people, each part's origin is its joint
# Joint heights: hip 88, knee 47, ankle 9, shoulder 140 (19 to each side), elbow 111. Main, Trousers and Skin are coloured per person in game.
def head(kind):
    fem = kind in ("RobeA", "JacketB", "PorterB"); nose = {"JacketA": 1.05, "RobeA": .72, "PorterA": 1.2, "JacketB": .8, "RobeB": 1.15, "PorterB": .75}[kind]
    hair = {"JacketA": "HairBrown", "PorterA": "HairGrey", "JacketB": "HairBrown"}.get(kind, "HairDark")
    o = loft(facegrid(fem, nose, FACE_Z, FACE_Y), "Skin", angle=180)
    o.data.materials.append(mat("Lips"))
    for p in o.data.polygons:
        c = p.center * 100; z, y = c.z, abs(c.y)
        if c.x > 5 and y < 2.35 - abs(z - 155.5) * .75 and 154.2 < z < 156.75: p.material_index = 1
    for s in (-1, 1):
        ex = facepoint(163.2, 3.1, 1, fem, nose).x
        ball((ex - .75, 3.1 * s, 163.2), (2.7, 2.9, 2.7), "EyeWhite", 10); ball((ex + .3, 3.05 * s, 163.25), (.8, 1.35, 1.4), "Iris", 8)
        ball((ex - .72, 3.15 * s, 164.25), (3, 3.6, 1.7), "Skin", 10); ball((ex - .72, 3.15 * s, 162.05), (2.8, 3.4, 1.2), "Skin", 8)
        if fem: tube([(ex + .55, 1.9 * s, 163.55), (ex + .82, 3.1 * s, 163.85), (ex + .15, 4.6 * s, 163.6)], .14, "HairDark", 4)
        brow = [facepoint(q, y, 1, fem, nose) + V((.12, 0, 0)) for y, q in ((1.3, 165.3), (2.6, 166), (3.9, 166.1), (5.1, 165.3))]
        tube([(p.x, p.y * s, p.z) for p in brow], (.26, .16) if fem else (.48, .26), hair, 5)
        if kind != "RobeA": ball((-.6, 7.4 * s, 161.6), (3.3, 1.5, 5.6), "Skin", 10, 12); tube([(.7, 7.7 * s, 160.6), (1, 8.1 * s, 162.8), (-.3, 8.6 * s, 164.5), (-2.1, 8.6 * s, 163.6), (-2, 8.3 * s, 161.3), (-.7, 7.8 * s, 159.3)], .42, "Skin", 5)
    line = lambda p: 170.2 if p.x > 4 else 170.2 - (4 - p.x) * 1.9  # hairline falls away behind the temples
    locks = lambda p, low, front=1.6: min(p.z - line(p) if p.x > front - .6 else 9, p.z - low, max(front - p.x, p.z - 169.5)) * .7
    def beard(p):
        mouth = max(abs(p.y) - 2.4, abs(p.z - 155.4) - 1.4)
        return min(.8 + 1. * step(154, 150.5, p.z), .75 * min(p.x + 1.6, p.z - 149.2, 160.4 - max(0, 4.8 - abs(p.y)) * .95 - p.z, mouth))
    BZ, BY = [148.6, 150.2, 151, 152.2, 153.2, 154, 154.8, 155.6, 156.4, 157.2, 158, 159, 160, 161, 162], (0, .9, 1.8, 2.6, 3.4, 4.4, 5.6)
    if kind == "JacketA": cover(fem, hair, lambda p: min(.7, locks(p, 154 if p.x < -3 else 158.5)))
    if kind == "JacketB":  # hair tied back
        cover(fem, hair, lambda p: min(1., locks(p, 152.5))); ball((-11.5, 0, 160), (6.5, 6.5, 6), hair, 12); tube([(-12, 0, 158), (-13.5, 1, 152), (-12.5, .5, 145)], (2.2, .8), hair, 7)
    if kind in ("JacketA", "JacketB"):  # flat cap
        lathe((-.6, 0, 169.2), (-.12, 0, 1), [(-1.6, 9.3), (-1.4, 10), (1.2, 10.1), (3, 11.2), (5, 10.6), (6.6, 7.6), (7.3, 2.5)], "Hat", 20)
        loft([[(6.5 + d * math.cos(q) * 1. , 8.2 * math.sin(q), 168.6 - .9 * math.cos(q) * (d / 7) + h) for q in (math.pi * k / 10 - math.pi / 2 for k in range(11))] for d, h in ((3, 0), (7.6, -.4), (7.8, 0), (3, .7))], "Hat", angle=50)
    if kind == "PorterA": cover(fem, hair, lambda p: min(.7, locks(p, 153.5)))
    if kind in ("PorterA", "RobeB"): cover(fem, hair, beard, BZ, BY)
    if kind in ("PorterA", "RobeB"):
        for s in (-1, 1):
            m = [facepoint(z, y, 1, fem, 0) + V((.45, 0, 0)) for y, z in ((.3, 157.5), (1.5, 157.2), (2.7, 156.2), (3.4, 154.7))]; tube([(p.x, p.y * s, p.z) for p in m], (.75, .4), hair, 6)
    if kind == "PorterB":  # shoulder-length hair
        cover(fem, hair, lambda p: min(1.1 + 1.2 * step(160, 148, p.z), locks(p, 141, 1.8) * 1.4))
    if kind in ("PorterA", "PorterB"):
        lathe((-.5, 0, 169.6), (-.08, 0, 1), [(-1.2, 18.6), (-.7, 19.4), (0, 19), (.9, 11), (1.2, 9.9), (6, 9.2), (8.4, 7.8), (9.2, 4)], "Hat", 24, angle=50); lathe((-.5, 0, 169.6), (-.08, 0, 1), [(1, 10.3), (3, 10.1), (3.1, 9.4)], "Leather", 24)
    if kind == "RobeA":  # head cloth framing the face
        def cloth(p):
            edge = max(((p.y / 5.7)**2 + ((p.z - 160) / 9)**2 - 1) * 4, 150.8 - p.z) if p.x > 0 else 9
            return min(1.5 + 2.6 * step(156, 147, p.z), edge)
        cover(fem, "Scarf", cloth, None, (0, 1.5, 3, 4.2, 5.2, 6.2)); tube([facepoint(z, y, 1, fem, 0) + V((.6, 0, 0)) for y, z in ((-5.6, 158), (-5.5, 163), (-4.3, 167), (0, 169.2), (4.3, 167), (5.5, 163), (5.6, 158))], .8, "Scarf", 6)
    if kind == "RobeB":  # wound turban
        cover(fem, "Scarf", lambda p: min(1.9, p.z - 169), None, (0, 2.2, 4.4, 6))
        for z, r, a, c in ((168.8, 9.3, 7, 2.3), (170.9, 9.6, -8, 2.4), (173, 8.8, 9, 2.4), (175, 6.6, -9, 2.4), (176.4, 3.4, 6, 2.2)):
            loft([[V((-.8 + (r + c * .75 * math.cos(g)) * math.cos(q), (r + c * .75 * math.cos(g)) * .88 * math.sin(q), z + math.sin(q) * r * math.tan(math.radians(a)) + math.cos(q) + c * .72 * math.sin(g))) for g in (2 * math.pi * k / 8 for k in range(8))] for q in (2 * math.pi * n / 18 for n in range(18))], "Scarf", closed=True, angle=180)
    for o in parts:  # to the neck joint
        for v in o.data.vertices: v.co.z -= NECK / 100
HEADS = ("JacketA", "RobeA", "PorterA", "JacketB", "RobeB", "PorterB")  # the order decides who gets which: every third fits the same clothes
def hand(s):
    """Relaxed hand hanging from the wrist: palm toward the body, thumb forward. s = 1 right, -1 left."""
    rings = []
    for z, x0, a, b in ((3.5, 0, 2.7, 2), (0, 0, 2.8, 1.9), (-2, .3, 3.5, 1.7), (-5, .2, 4.1, 1.6), (-8.2, 0, 4.2, 1.45), (-9.8, 0, 3.9, 1.1), (-10.3, 0, 3, .5)):
        rings.append([V((x0 + a * math.cos(q) * (1 - .12 * abs(math.sin(q))), s * (b * math.sin(q) + (.35 * math.cos(q)**2 if z < -2 else 0)), z)) for q in (2 * math.pi * k / 12 for k in range(12))])
    loft(rings, "Skin", angle=180)
    def digit(p, segs, r, spread, start=0.):
        p = V(p); a = math.radians(start); pts = [(p.copy(), r)]
        for n, (l, bend) in enumerate(segs):
            for h in (0, 1): a += math.radians(bend / 2); p = p + V((spread * math.cos(a), -s * math.sin(a), -math.cos(a))) * l / 2; pts.append((p.copy(), r * (1.03 if h == 1 and n < 2 else .92) * (1 - .1 * n)))
        d = (pts[-1][0] - pts[-2][0]).normalized(); pts += [(p + d * r * .45, r * .55), (p + d * r * .6, r * .12)]; R = []
        for n, (q, rr) in enumerate(pts):
            d = (pts[min(n + 1, len(pts) - 1)][0] - pts[max(n - 1, 0)][0]).normalized(); u = V((1, 0, 0)); u = (u - d * u.dot(d)).normalized(); w = d.cross(u)
            R.append([q + (u * math.cos(g) + w * math.sin(g)) * rr for g in (math.pi * k / 3 for k in range(6))])
        loft(R, "Skin", angle=180)
    for x, l, c, sp in ((3, 7.4, 9, .07), (1.05, 8.3, 13, .02), (-.95, 7.7, 17, -.03), (-2.85, 6.1, 21, -.09)): digit((x, 0, -8.9), ((l * .45, c), (l * .31, c * 1.9), (l * .24, c * 1.3)), .92 if x > -2 else .8, sp)
    digit((2.2, -.5 * s, -2.2), ((4.4, 24), (3.2, -8), (2.5, 4)), 1.3, .42, 8)
def torso(kind):
    base = [((0, 0, 4), 14, (0, 0, 24), 12.5), ((0, 0, 24), 12.5, (1, 0, 42), 14), ((0, -13, 50), 7.2, (0, 13, 50), 7.2), ((1, -7, 38), 11, (1, 7, 38), 11), ((0, -7, 2), 11, (0, 7, 2), 11)]
    if kind != "Robe":  # hem of the jacket over the hips
        loft([[(a * math.cos(q), b * math.sin(q), z) for q in (math.pi * k / 9 for k in range(18))] for z, a, b in ((-15, 16.4, 18.6), (-15.5, 17.8, 20), (-8, 16.8, 19.2), (-1, 15, 17.9), (2.5, 13.8, 16.6), (3.5, 9, 11))], "Main", angle=80)
    if kind == "Jacket":
        flesh(base + [((0, 0, 2), 15.5, (0, 0, -8), 16.5)], "Main", 1.7, 520)
        flesh([((0, 0, 52), 8.6, (2, 0, 57), 7.8)], "Scarf", 1.4, 110); loft([[(15.2 * math.cos(q) , 18.2 * math.sin(q), 5 + d) for q in (math.pi * j / 8 for j in range(16))] for d in (-2.4, 2.4)], "Leather")
    if kind == "Robe":  # long coat and head cloth
        flesh(base, "Main", 1.7, 420)
        lathe((0, 0, 0), (0, 0, 1), [(-50, 31), (-49, 32.5), (-24, 26), (0, 20), (12, 15)], "Main", 16, angle=80)
        flesh([((-1.5, 0, 59), 8.8, (-4, 0, 53), 10.5), ((0, -8, 53), 8, (0, 8, 53), 8)], "Scarf", 1.5, 220)
        loft([[(14.6 * math.cos(q) , 17.4 * math.sin(q), 14 + d) for q in (math.pi * j / 8 for j in range(16))] for d in (-2.4, 2.4)], "Leather")
    if kind == "Porter":  # wide hat and a load on the back
        flesh(base, "Main", 1.7, 460)
        flesh([((-21, -4, 22), 13, (-22, 3, 44), 12), ((-20, 5, 30), 11, (-20, -5, 50), 9)], "Canvas", 2, 200)
        for s in (-1, 1): tube([(-12, 9 * s, 54), (3, 10 * s, 57), (13.5, 9 * s, 42), (8, 10 * s, 22), (-12, 10 * s, 14)], 1.5, "Leather", 5)
        loft([[(15.2 * math.cos(q) , 18.2 * math.sin(q), 4 + d) for q in (math.pi * j / 8 for j in range(16))] for d in (-2.4, 2.4)], "Leather")
for k in ("Jacket", "Robe", "Porter"): torso(k); finish("SM_Person" + k)
for k in HEADS: head(k); finish("SM_Head" + k, far=620)
hand(-1); finish("SM_HandL", far=90); hand(1); finish("SM_HandR", far=90)
flesh([((0, 0, 0), 6.6, (0, 0, -16), 5.4), ((0, 0, -16), 5.4, (0, 0, -29), 4.6)], "Main", 1.2, 130); finish("SM_ArmUpper")
flesh([((0, 0, 0), 4.7, (0, 0, -21), 3.7)], "Main", 1.1, 110); lathe((0, 0, -20), (0, 0, -1), [(-1.5, 4), (0, 4.6), (2.6, 4.5), (2.8, 3.6)], "Main", 12); finish("SM_ArmLower")
flesh([((0, 0, 2), 9.2, (0, 0, -20), 7.8), ((0, 0, -20), 7.8, (0, 0, -41), 6.2)], "Trousers", 1.4, 170); finish("SM_LegUpper")
flesh([((0, 0, 0), 6.3, (-1.5, 0, -14), 6.1), ((-1.5, 0, -14), 6.1, (0, 0, -36), 4.7)], "Trousers", 1.3, 150); finish("SM_LegLower")
flesh([((0, 0, 2), 5.2, (-1, 0, -4), 5), ((-3, 0, -5), 4, (13, 0, -6), 3.6)], "Leather", 1.1, 130); box((4.5, 0, -8), (23, 7.4, 1.8), "Dark", .6, seg=1); finish("SM_Foot")

# ------------------------------------------------------------------ the beacon: an arched gate with a crown of lamps. Faces -X, 48 m wide.
def slab(z0, z1, a, b, m, bevel=8, y=0, x=0):
    """Block with its own size at the bottom (a) and top (b): (depth, width)."""
    r = lambda s, z: [(x - s[0] / 2, y - s[1] / 2, z), (x + s[0] / 2, y - s[1] / 2, z), (x + s[0] / 2, y + s[1] / 2, z), (x - s[0] / 2, y + s[1] / 2, z)]
    return loft([r(a, z0), r(b, z1)], m, smooth=False, bevel=bevel, seg=1)
def spire(x, y, z, h, r):
    slab(z, z + h * .3, (r * 2.4, r * 2.4), (r * 2.1, r * 2.1), "Trim", 5, y, x); slab(z + h * .3, z + h * .35, (r * 2.8, r * 2.8), (r * 2.8, r * 2.8), "Stone", 4, y, x)
    lathe((x, y, z + h * .35), (0, 0, 1), [(0, r), (h * .1, r * .9), (h * .5, r * .16), (h * .65, r * .1)], "Metal", 8, smooth=False); ball((x, y, z + h), (r * .5,) * 3, "Brass", 8)
def crown_x(y): return -330 - 150 * (1 - (y / 2250)**2)  # the lamp wall bows out toward the rider
def beacon():
    for s in (-1, 1):
        y = 1640 * s
        slab(-500, 130, (1180, 1080), (1130, 1030), "Stone", 20, y); slab(130, 220, (1050, 950), (1000, 900), "Trim", 12, y)
        slab(220, 1500, (880, 780), (700, 640), "Stone", 14, y)
        for z, w, d in ((520, 745, 845), (980, 705, 790), (1440, 690, 750)): slab(z, z + 46, (d + 34, w + 34), (d + 34, w + 34), "Trim", 7, y)
        for q in (-1, 1): slab(220, 1500, (120, 120), (100, 100), "Trim", 8, y + q * 330, -400 + 45)
        # doorway, lit window slits, ladder and pipes
        box((-452, y, 330), (30, 190, 260), "Dark", 4); box((-466, y, 330), (14, 150, 230), "Metal", 3); box((-470, y, 475), (50, 230, 26), "Trim", 4); ball((-478, y + 130, 440), (26, 26, 34), "Bulb", 10)
        for z in (720, 850, 1160, 1290): box((-408 + (z - 700) * .09, y, z), (22, 60, 84), "Bulb", 3); box((-414 + (z - 700) * .09, y, z), (26, 6, 88), "Dark", 1); box((-414 + (z - 700) * .09, y, z - 52), (44, 96, 14), "Trim", 3)
        for q in (-24, 24): tube([(-480, y - 235 * s + q, 60), (-425, y - 220 * s + q, 1620)], 4, "Metal", 6)
        for k in range(38): a = k / 38; tube([(-480 + 55 * a, y - (235 - 15 * a) * s - 24, 60 + 1560 * a), (-480 + 55 * a, y - (235 - 15 * a) * s + 24, 60 + 1560 * a)], 2.4, "Metal", 5)
        tube([(-300, y + 420 * s, -100), (-290, y + 385 * s, 700), (-270, y + 350 * s, 1500), (-300, y + 300 * s, 1700)], 22, "Metal", 10); tube([(-220, y + 424 * s, -100), (-215, y + 388 * s, 700), (-200, y + 352 * s, 1500)], 14, "Brass", 10)
        # flying buttress
        loft([[(x, y + s * q, z) for x in (-130, 130) for q, z in ((((380, 1250), (380, 950)) if x < 0 else ((380, 950), (380, 1250))))], [(x, y + s * q, z) for x in (-150, 150) for q, z in ((((900, 420), (900, -500)) if x < 0 else ((900, -500), (900, 420))))]], "Stone", smooth=False, bevel=10, seg=1)
        spire(0, y + 830 * s, 400, 420, 60)
    # arch between the legs
    n = 22; ring = []
    for i in range(n + 1):
        a = math.pi * i / n; ring.append((-math.cos(a) * 1300, 1010 + math.sin(a) * 560))
    bm = bmesh.new(); L = []
    for x in (-330, 330): L.append(([bm.verts.new(P((x, y, z))) for y, z in ring], [bm.verts.new(P((x, y, 1720))) for y, z in ring]))
    for i in range(n):
        for k in (0, 1): lo, hi = L[k]; bm.faces.new((lo[i], lo[i + 1], hi[i + 1], hi[i]))
        for w in (0, 1): bm.faces.new((L[0][w][i], L[0][w][i + 1], L[1][w][i + 1], L[1][w][i]))
    for e in (0, n): bm.faces.new((L[0][0][e], L[0][1][e], L[1][1][e], L[1][0][e]))
    obj(bm, "Stone", smooth=False)
    tube([(-345, y, z) for y, z in ring], 34, "Trim", 8, smoothpath=False)
    for i in range(2, n - 1, 2): y, z = ring[i]; a = math.pi * i / n; box((-350, y + -math.cos(a) * 60, z + math.sin(a) * 60), (60, 60, 120), "Trim", 5, (math.degrees(math.pi / 2 - a), 0, 0), seg=1)
    # crown: bowed lamp wall between two ledges, with a frame around every lamp
    ys = [-2250 + 4500 * i / 24 for i in range(25)]
    def ledge(z0, z1, out, m, w=1.):
        R = []
        for q in ys: q *= w; x = crown_x(q / w) - out; R.append([(x, q, z0), (x - 14, q, (z0 + z1) / 2), (x, q, z1), (420 + out * .3, q, z1), (420 + out * .3, q, z0)])
        loft(R, m, angle=30)
    ledge(1700, 1790, 60, "Trim", 1.03); ledge(1790, 1850, 10, "Stone", 1.01); ledge(1850, 2760, -40, "Dark"); ledge(2760, 2820, 10, "Stone", 1.01); ledge(2820, 2930, 80, "Trim", 1.04)
    for i in range(25): q = -2250 + 4500 * i / 24; box((crown_x(q) + 14, q, 2305), (66, 16, 920), "Metal", 2, seg=1)
    for z in (1850, 2032, 2214, 2396, 2578, 2760): tube([(crown_x(q) - 14, q, z) for q in ys], 9, "Metal", 6, smoothpath=False)
    for s in (-1, 1):
        slab(1640, 2960, (820, 230), (820, 230), "Stone", 12, 2330 * s, 40)
        for z in (1900, 2250, 2600): slab(z, z + 40, (860, 270), (860, 270), "Trim", 6, 2330 * s, 40)
        for k, h in ((-1, 620), (1, 520)): spire(40 + 280 * k, 2330 * s, 2960, h, 85)
        for q in (700, 1250, 1800): loft([[(x, q * s + w, z) for x, z in ((-330, 1300), (-300, 1300), (-300, 1700), (-520, 1700))] for w in (-26, 26)], "Trim", smooth=False, bevel=4, seg=1)
    # maintenance gallery with railing under the lamps
    tube([(crown_x(q) - 150, q, 1790) for q in ys], 6, "Metal", 6, smoothpath=False); tube([(crown_x(q) - 150, q, 1890) for q in ys], 5, "Metal", 6, smoothpath=False)
    R = [[(crown_x(q) - 160, q, 1776), (crown_x(q) + 20, q, 1776), (crown_x(q) + 20, q, 1790), (crown_x(q) - 160, q, 1790)] for q in ys]; loft(R, "Metal", angle=30)
    for q in range(-2200, 2201, 110): tube([(crown_x(q) - 150, q, 1785), (crown_x(q) - 150, q, 1892)], 3, "Metal", 5)
    # stepped roof with pinnacles
    for z, h, w, d in ((2930, 210, 3700, 760), (3140, 200, 2800, 660), (3340, 190, 1900, 570), (3530, 190, 1100, 500)):
        slab(z, z + h, (d, w), (d - 40, w - 60), "Stone", 12); slab(z + h - 34, z + h, (d + 20, w), (d + 20, w), "Trim", 6)
        for s in (-1, 1): spire(-d / 2 + 90, (w / 2 - 110) * s, z + h, 470, 62); spire(d / 2 - 90, (w / 2 - 110) * s, z + h, 380, 56)
        for k in range(int(w / 260)): q = -w / 2 + 230 + k * 260; box((-d / 2 - 2, q, z + h * .45), (26, 90, h * .42), "Dark", 3, seg=1) if q < w / 2 - 180 else None
    # lantern on top
    lathe((0, 0, 3720), (0, 0, 1), [(0, 250), (50, 250), (60, 215)], "Trim", 16, smooth=False)
    for k in range(8): a = math.pi * k / 4 + math.pi / 8; box((195 * math.cos(a), 195 * math.sin(a), 3930), (30, 30, 320), "Metal", 4, (0, 0, math.degrees(a)), seg=1)
    lathe((0, 0, 4080), (0, 0, 1), [(0, 235), (30, 250), (50, 230), (130, 170), (200, 80), (225, 30), (420, 6)], "Brass", 20)
    # stay cables down to the dam
    for s in (-1, 1):
        for k, z in enumerate((2900, 3250, 3600)): tube([(0, (1900 - k * 480) * s, z), (0, ((1900 - k * 480) + (3700 + k * 700)) / 2 * s, (z - 900) / 2 - 170), (0, (3700 + k * 700) * s, -900)], 7, "Dark", 5)
beacon(); finish("SM_Beacon", tile=520.)
def lampunit():  # origin at the back; shines toward -X
    lathe((0, 0, 0), (-1, 0, 0), [(0, 20), (4, 34), (14, 56), (30, 70), (46, 76), (58, 78), (60, 72), (50, 66)], "Metal", 20)
    lathe((0, 0, 0), (-1, 0, 0), [(38, 66), (44, 64), (52, 44), (50, 42), (57, 24), (55, 22), (60, 1)], "Core", 20, angle=20)
    for a in (0, 90): box((-61, 0, 0), (3, 132, 3) if a else (3, 3, 132), "Metal", .6, seg=1)
lampunit(); finish("SM_BeaconLamp")
lathe((0, 0, 0), (0, 0, 1), [(-140, 60), (-120, 120), (-70, 150), (-50, 142), (0, 165), (50, 142), (70, 150), (120, 120), (140, 60)], "Core", 24, angle=20); finish("SM_BeaconLens")
lathe((0, 0, 0), (1, 0, 0), [(0, 120), (10000, 1300)], "Beam", 24, cap=False, angle=180); finish("SM_Beam", tile=10000.)
def damtower():  # guard tower standing beside the dam
    slab(-600, 760, (640, 640), (560, 560), "Stone", 12); slab(760, 820, (700, 700), (700, 700), "Trim", 8)
    for x in (-270, 0, 270):
        for y in (-270, 270): box((x, y, 960), (46, 46, 290), "Trim", 5, seg=1)
    for y in (0,): 
        for x in (-270, 270): box((x, y, 960), (46, 46, 290), "Trim", 5, seg=1)
    box((0, 0, 960), (380, 380, 280), "Stone", 5); slab(1100, 1150, (720, 720), (720, 720), "Trim", 8); slab(1150, 1310, (640, 640), (240, 240), "Metal", 8)
    for s in (-1, 1):
        for x in (-95, 95): box((x, 193 * s, 960), (90, 12, 120), "Bulb", 2); box((x, 197 * s, 960), (6, 12, 124), "Dark", 1); box((193 * s, x, 960), (12, 90, 120), "Bulb", 2)
        for z in (260, 520): box((0, (302 - z * .04) * s, z), (74, 16, 120), "Dark", 3); box((0, (306 - z * .04) * s, z - 70), (120, 30, 16), "Trim", 3); box(((302 - z * .04) * s, 0, z), (16, 74, 120), "Dark", 3)
        for q in (-340, 340): tube([(-340, q * s, 905), (340, q * s, 905)], 5, "Metal", 6) if s > 0 else None; tube([(q * s, -340, 905), (q * s, 340, 905)], 5, "Metal", 6) if s > 0 else None
    tube([(0, 0, 1300), (0, 0, 1760)], (10, 4), "Metal", 6)
damtower(); finish("SM_DamTower", tile=420.)

# ------------------------------------------------------------------ street kit. "Main" takes the group's colour in game. Fronts face -Y.
def window(shop):
    w, h = 110, 190 if shop else 150
    for x in (-w / 2, w / 2): box((x, 0, 0), (9, 14, h), "Trim", 1)
    for z in (-h / 2, h / 2): box((0, 0, z), (w + 9, 16, 9), "Trim", 1)
    box((0, 5, 0), (w - 6, 1.5, h - 6), "Pane", 0)
    if shop:
        for k in range(9): box((0, 0, h / 2 - 10 - k * 7), (w - 8, 4, 6.4), "Shutter", 1.4, (18, 0, 0), seg=1)
        for x in (-18, 18): box((x, 1, -30), (4, 4, h * .62), "Frame", .5)
        box((0, 1, -h / 2 + 22), (w - 8, 4, 36), "Frame", .8)
    else:
        for x in (0,): box((x, 1, 0), (5, 5, h - 6), "Frame", .5)
        for z in (-20, 28): box((0, 1, z), (w - 8, 4, 4), "Frame", .5)
        for s in (-1, 1):
            c = s * (w / 2 + 27); box((c, -4, 0), (50, 3, h), "Shutter", .8)
            for k in range(11): box((c, -6.5, -h / 2 + 14 + k * 12.2), (40, 3, 8), "Shutter", .6, (-28, 0, 0), seg=1)
window(False); finish("SM_Window", True); window(True); finish("SM_Shop", True)
def balcony():
    box((0, 0, 0), (200, 110, 12), "Trim", 2)
    for x in (-70, 70): box((x, 30, -16), (10, 46, 24), "Trim", 2, taper=1.)
    for y, xs in ((-52, range(-96, 97, 16)),):
        for x in xs: tube([(x, y, 6), (x, y, 84)], 1.2, "Metal", 6)
    for s in (-1, 1):
        for y in range(-36, 53, 16): tube([(96 * s, y, 6), (96 * s, y, 84)], 1.2, "Metal", 6)
        box((97 * s, 0, 86), (5, 108, 4), "Metal", .8)
    box((0, -52, 86), (200, 5, 4), "Metal", .8); box((0, -52, 14), (200, 3, 3), "Metal", .5)
    for x in (-60, 20): lathe((x, -34, 6), (0, 0, 1), [(0, 8), (16, 11), (17, 9)], "Clay", 12); [ball((x + random.uniform(-7, 7), -34 + random.uniform(-7, 7), 30 + random.uniform(-4, 10)), (15, 15, 15), "Leaf", 8) for _ in range(6)]
balcony(); finish("SM_Balcony", True)
def aircon():
    box((0, 0, 0), (70, 40, 50), "Main", 3); lathe((-10, -20, 0), (0, -1, 0), [(0, 19), (1.5, 19), (1.6, 17)], "Dark", 20)
    for k in range(5): lathe((-10, -22, 0), (0, -1, 0), [(0, 4 + k * 3.6), (.8, 4 + k * 3.6), (.8, 3.2 + k * 3.6), (0, 3.2 + k * 3.6)], "Metal", 18, cap=False)
    for k in range(6): box((24, -20.5, -16 + k * 6.4), (15, 2, 3), "Dark", .4)
    for x in (-26, 26): box((x, 4, -28), (5, 46, 5), "Metal", .6)
aircon(); finish("SM_AirCon", True)
lathe((0, 0, 0), (0, 0, 1), [(-50, 30), (-50, 34.5), (-47, 35), (-46, 33.6), (-20, 33.4), (-18, 35), (-14, 35), (-12, 33.4), (12, 33.4), (14, 35), (18, 35), (20, 33.4), (46, 33.6), (47, 35), (50, 34.5), (50, 32), (47, 31.6), (47, .1)], "Main", 28)
lathe((16, 8, 47), (0, 0, 1), [(0, 4), (2, 4)], "Metal", 12); finish("SM_Barrel", True)
def crate():
    box((0, 0, 0), (92, 92, 92), "Dark", 0)
    for ax in range(3):
        for s in (-1, 1):
            for k in range(5):
                q = -39.5 + k * 19.75; c = [(48 * s, q, 0), (q, 48 * s, 0), (q, 0, 48 * s)][ax]; d = [(3, 18.6, 96), (18.6, 3, 96), (18.6, 96, 3)][ax]; box(c, d, "Main", .7, seg=1)
    for s in (-1, 1):
        for z in (-42, 42): box((0, 50.5 * s, z), (101, 3, 14), "Main", .8, seg=1); box((50.5 * s, 0, z), (3, 101, 14), "Main", .8, seg=1)
        box((0, 50.6 * s, 0), (10, 2.6, 106), "Main", .8, (0, 45, 0), seg=1); box((50.6 * s, 0, 0), (2.6, 10, 106), "Main", .8, (45, 0, 0), seg=1)
crate(); finish("SM_Crate", True)
def cloth(sag, scallop):
    n, m = 14, 8; top = []; bm = bmesh.new()
    def z(u, v): return -sag * (1 - (2 * u - 1)**2) * (.6 + .4 * math.sin(v * math.pi)) + 1.6 * math.sin(u * 19 + v * 4) * sag / 12
    g = [[[bm.verts.new(P(((u / n - .5) * 100, (v / m - .5) * 100, z(u / n, v / m) - t * 1.5))) for v in range(m + 1)] for u in range(n + 1)] for t in range(2)]
    for t in range(2):
        for u in range(n):
            for v in range(m): bm.faces.new((g[t][u][v], g[t][u + 1][v], g[t][u + 1][v + 1], g[t][u][v + 1]))
    if scallop:
        for u in range(n):
            a, b = g[1][u][0], g[1][u + 1][0]; c = bm.verts.new(a.co + V((0, 0, -.16 if u % 2 else -.10))); d = bm.verts.new(b.co + V((0, 0, -.10 if u % 2 else -.16))); bm.faces.new((a, b, d, c)); bm.faces.new((c, d, b, a)) if False else None
    obj(bm, "Main", angle=80)
cloth(9, True); finish("SM_Awning", True); cloth(14, False); finish("SM_Canopy", True)
def stall():
    box((0, 0, 0), (260, 90, 6), "Wood", 1)
    for x in (-122, 122):
        for y in (-38, 38): box((x, y, -42), (8, 8, 80), "Wood", 1)
    box((0, 0, -62), (240, 78, 4), "Wood", 1); box((0, -44, -16), (258, 2, 26), "Main", .5)
    for k, x in enumerate((-95, -48, 0, 48, 95)):
        for y in (-22, 20):
            for q in range(2): box((x, y + (q * 2 - 1) * 18, 8), (44, 2, 10), "Wood", .4, seg=1); box((x + (q * 2 - 1) * 21, y, 8), (2, 36, 10), "Wood", .4, seg=1)
            for i in range(9): ball((x - 13 + (i % 3) * 13, y - 11 + (i // 3) * 11, 9 + random.random() * 4), (12, 11, 11), ["Fruit", "Leaf", "Brass"][(k + (y > 0)) % 3], 8)
    for x in (-70, 10, 80): box((x, 4, -44), (52, 50, 32), "Canvas", 7, seg=3)
stall(); finish("SM_Stall", True)
def tank():
    lathe((0, 0, 0), (0, 0, 1), [(-60, 84), (60, 80)], "Wood", 24)
    for z in (-50, -18, 14, 46): lathe((0, 0, z), (0, 0, 1), [(-2.5, 86), (2.5, 85.5)], "Metal", 24)
    lathe((0, 0, 60), (0, 0, 1), [(0, 90), (4, 90), (38, 8), (42, 8), (44, 2)], "Metal", 24)
    for i in range(4): a = math.pi / 4 + i * math.pi / 2; box((62 * math.cos(a), 62 * math.sin(a), -90), (9, 9, 62), "Metal", 1)
    for s in (-1, 1): box((0, 44 * s, -92), (110, 5, 5), "Metal", .6, (0, 28 * s, 0)); box((44 * s, 0, -92), (5, 110, 5), "Metal", .6, (28 * s, 0, 0))
tank(); finish("SM_WaterTank", True)
def sign():
    box((0, 0, 0), (12, 210, 74), "Main", 1.5)
    for z in (-38, 38): box((0, 0, z), (16, 216, 5), "Metal", 1)
    for y in (-106, 106): box((0, y, 0), (16, 5, 80), "Metal", 1)
    for y in (-70, 70): tube([(0, y, 40), (0, y, 56)], 1.2, "Metal", 6)
    box((0, 0, 57), (6, 214, 4), "Metal", .8)
sign(); finish("SM_Sign", True)
def truck():  # 620 long, faces +X
    for y in (-42, 42): box((-20, y, 62), (600, 12, 18), "Dark", 2)
    # cab with rounded roof and long bonnet
    box((160, 0, 150), (120, 186, 150), "Main", 14, taper=.93, seg=4); box((255, 0, 118), (110, 120, 84), "Main", 16, taper=.82, seg=4)
    box((312, 0, 112), (8, 104, 72), "Chrome", 5, seg=3)
    for k in range(8): box((317, -42 + k * 12, 112), (4, 4, 62), "Dark", 1, seg=1)
    box((330, 0, 66), (12, 200, 18), "Metal", 4)
    for s in (-1, 1):
        lathe((296, 74 * s, 122), (1, 0, 0), [(-14, 6), (-4, 15), (10, 17), (12, 15)], "Chrome", 18); ball((308, 74 * s, 122), (8, 28, 28), "Lamp", 14)
        arc((250, 86 * s, 46), 56, 8, 176, 40, "Main", 3, 6)
        box((160, 88.5 * s, 178), (70, 3, 48), "Pane", 1); box((160, 91 * s, 120), (74, 2, 60), "Main", 2); box((132, 93 * s, 142), (14, 2, 3), "Chrome", .6)
        box((150, 100 * s, 56), (110, 26, 5), "Metal", 1.5); tube([(222, 92 * s, 150), (236, 112 * s, 176)], 1.4, "Metal", 6); box((237, 114 * s, 190), (3, 16, 28), "Dark", 1.5)
        arc((-110, 80 * s, 46), 56, 20, 160, 36, "Dark", 2, 4); arc((-210, 80 * s, 46), 56, 20, 160, 36, "Dark", 2, 4)
        # slatted sides
        for k in range(4): box((-115, 104 * s, 98 + k * 19), (380, 4, 16), "Wood", 1, seg=1)
        for x in (-295, -205, -115, -25, 65): box((x, 107.5 * s, 122), (8, 4, 88), "Metal", .8, seg=1)
    for s in (-1, 1): box((222, 44 * s, 183), (4, 74, 44), "Pane", 1, (0, -8, 0))
    box((-115, 0, 82), (384, 208, 8), "Wood", 1.5)
    for k in range(4): box((-306, 0, 98 + k * 19), (4, 208, 16), "Wood", 1, seg=1); box((76, 0, 98 + k * 19), (4, 208, 16), "Wood", 1, seg=1)
    # tarpaulin over hoops
    rings = []
    for i in range(17):
        t = i / 16; x = -306 + 382 * t; dip = 4.5 * abs(math.sin(t * math.pi * 4))
        rings.append([(x, 104 * math.copysign(abs(math.cos(a))**.7, math.cos(a)) * (1 - dip / 160), 168 + (100 - dip) * math.sin(a)**.8 if math.sin(a) > 1e-4 else 160) for a in (math.pi * j / 16 for j in range(17))])
    loft(rings, "Canvas", angle=70)
    for s in (-1, 1): box((-313, 84 * s, 84), (4, 12, 12), "Tail", 2)
truck(); finish("SM_Truck")  # real size, origin on the ground; wheels are separate so they can turn
def truckwheel():  # outer face toward +Y
    lathe((0, 0, 0), (0, 1, 0), [(-12, 28), (-13, 42), (-8, 46), (8, 46), (13, 42), (12, 30), (6, 27)], "Rubber", 28); lathe((0, 0, 0), (0, 1, 0), [(-4, 27), (5, 27), (7, 20), (3, 14), (9, 10), (11, 3)], "Metal", 20)
    for i in range(18): a = 2 * math.pi * i / 18; box((45.6 * math.cos(a), 0, 45.6 * math.sin(a)), (3, 20, 6), "Rubber", .5, (0, math.degrees(a), 0), seg=1)
    for i in range(6): a = 2 * math.pi * i / 6; lathe((17 * math.cos(a), 5, 17 * math.sin(a)), (0, 1, 0), [(0, 3.4), (3.4, 3.4)], "Dark", 8)
truckwheel(); finish("SM_TruckWheel")
def lamp():  # arm reaches toward +Y
    lathe((0, 0, 0), (0, 0, 1), [(0, 17), (12, 17), (16, 11), (60, 9), (64, 11), (68, 7.5), (500, 5), (540, 5)], "Main", 16)
    tube([(0, 0, 520), (0, 10, 590), (0, 60, 622), (0, 130, 612)], 4, "Main", 10); tube([(0, 2, 470), (0, 40, 560), (0, 80, 612)], 2, "Main", 8)
    lathe((0, 140, 612), (0, 0, -1), [(-8, 5), (0, 9), (6, 24), (14, 34), (16, 34)], "Main", 20); ball((0, 140, 596), (40, 40, 20), "Bulb", 16)
lamp(); finish("SM_LampPost", True)
print("MODELS DONE")
