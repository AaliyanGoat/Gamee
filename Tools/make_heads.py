# Builds realistic heads and hands from the MakeHuman base body and its CC0 skins, hair and eyes, then dresses them with our own hats, cloths and beards.
# Run with Blender: blender -b -P make_heads.py -- <makehuman folder> <fbx out> <texture out> [preview folder]
# The makehuman folder holds base/ (base.obj and targets from the MPFB2 repository, src/mpfb/data/targets; expression/, cheek/ and eyes/ are kept in folders of the same name, see moves()) and pack/ (makehuman_system_assets_cc0.zip unpacked).
import bpy, bmesh, sys, os, math, gzip, glob, numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
MH, OUT, TEX, *PRE = sys.argv[sys.argv.index("--") + 1:]
HERE = os.path.dirname(os.path.abspath(__file__))
sys.argv[sys.argv.index("--") + 1:] = [OUT]
exec(open(os.path.join(HERE, "make_models.py")).read().split("# ------------------------------------------------------------------ bike")[0])
NECK = 146.
ONLY = os.environ.get("PEOPLE", "").split()  # to try a few

# ---------------------------------------------------------------- MakeHuman files
def read_obj(path):
    v, vt, f, g = [], [], [], ""
    for l in open(path, encoding="utf-8", errors="ignore"):
        p = l.split()
        if not p: continue
        if p[0] == "v": v.append([float(x) for x in p[1:4]])
        elif p[0] == "vt": vt.append([float(x) for x in p[1:3]])
        elif p[0] == "g": g = p[1] if len(p) > 1 else ""
        elif p[0] == "f": c = [q.split("/") for q in p[1:]]; f.append((g, [int(q[0]) - 1 for q in c], [int(q[1]) - 1 for q in c]))
    return np.array(v), np.array(vt), f
BV, BT, BF = read_obj(MH + "/base/base.obj")
def target(name):
    d = np.zeros_like(BV)
    for p in (MH + "/base/" + name + ".target.gz", MH + "/base/" + name + ".gz"):
        if os.path.exists(p):
            for l in gzip.open(p, "rt"):
                q = l.split()
                if len(q) == 4 and q[0][0] != "#": d[int(q[0])] = [float(x) for x in q[1:]]
            return d
    raise SystemExit("missing target " + name)
def shape(mix):
    b = BV.copy()
    for n, w in mix.items(): b += w * (uneven(int(n[1:])) if n[0] == "~" else target(n))
    return b
def uneven(seed):
    """No face is the same on both sides: slow bends of a millimetre or two, a different set for each person."""
    g = np.random.default_rng(seed); d = np.zeros_like(BV); up = np.clip((BV[:, 1] - 5.9) / .5, 0, 1)[:, None]
    for _ in range(7): k = g.standard_normal(3); k *= g.uniform(1.6, 4.2) / np.linalg.norm(k); d += g.standard_normal(3) * np.sin(BV @ k + g.uniform(0, 6.28))[:, None] * .007
    return d * up
def fit(path, B):
    """MakeHuman's own clothes format: every vertex hangs from three points of the body."""
    d = os.path.dirname(path); ref = []; sc = [1, 1, 1]; on = False; objf = None
    for l in open(path, encoding="utf-8", errors="ignore"):
        q = l.split()
        if not q: on = on and not ref; continue
        if q[0] == "obj_file": objf = q[1]
        elif q[0] in ("x_scale", "y_scale", "z_scale"): k = "xyz".index(q[0][0]); sc[k] = abs(B[int(q[1])][k] - B[int(q[2])][k]) / float(q[3])
        elif q[0] == "verts": on = True
        elif on:
            try: n = [float(x) for x in q]
            except ValueError: on = not ref; continue  # material lines may come first
            if len(n) == 1: ref.append(B[int(n[0])])
            elif len(n) >= 9: ref.append(sum(B[int(n[i])] * n[3 + i] for i in range(3)) + np.array(n[6:9]) * sc)
    v, vt, f = read_obj(os.path.join(d, objf)); ref = np.array(ref[:len(v)]); assert len(ref) == len(v), (path, len(ref), len(v)); return ref, vt, f

# ---------------------------------------------------------------- pictures
def picture(path, size=None):
    im = bpy.data.images.load(path); im.colorspace_settings.name = "Non-Color"
    if size: im.scale(*size)
    w, h = im.size; a = np.empty(w * h * 4, np.float32); im.pixels.foreach_get(a); bpy.data.images.remove(im); return a.reshape(h, w, 4)  # row 0 is the bottom, like UVs
def keep(name, a):
    im = bpy.data.images.new(name, a.shape[1], a.shape[0], alpha=True); im.colorspace_settings.name = "Non-Color"; im.alpha_mode = "CHANNEL_PACKED"
    im.pixels.foreach_set(np.clip(a, 0, 1).astype(np.float32).ravel()); im.filepath_raw = os.path.join(TEX, name + ".png"); im.file_format = "PNG"; im.save(); bpy.data.images.remove(im); print("TEX", name, a.shape)
lin = lambda c: np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055)**2.4)
def blur(a, r):
    f = np.fft.fftfreq(a.shape[0])[:, None]**2 + np.fft.fftfreq(a.shape[1])[None, :]**2
    return np.real(np.fft.ifft2(np.fft.fft2(a) * np.exp(-2 * (math.pi * r)**2 * f)))
def positions(tris, uvs, pts, n):
    """Where on the head every texel lies."""
    M = np.full((n, n, 3), np.nan, np.float32)
    for t, u in zip(tris, uvs):
        a, b, c = u * n; lo = np.maximum(np.floor(np.minimum(np.minimum(a, b), c)).astype(int) - 1, 0); hi = np.minimum(np.ceil(np.maximum(np.maximum(a, b), c)).astype(int) + 2, n)
        if (hi <= lo).any(): continue
        X, Y = np.meshgrid(np.arange(lo[0], hi[0]) + .5, np.arange(lo[1], hi[1]) + .5); d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(d) < 1e-9: continue
        w1 = ((X - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (Y - a[1])) / d; w2 = ((b[0] - a[0]) * (Y - a[1]) - (X - a[0]) * (b[1] - a[1])) / d; e = -.15
        s = (w1 >= e) & (w2 >= e) & (w1 + w2 <= 1 - e); W = np.stack([1 - w1 - w2, w1, w2], -1) @ pts[t]
        M[lo[1]:hi[1], lo[0]:hi[0]][s] = W[s]
    return M
def fill(a, good):
    """Spreads the edge of every patch outward, so nothing dark creeps in when the picture is shrunk."""
    if good.all() or min(good.shape) < 2: return np.where(good[..., None], a, a[good].mean(0) if good.any() else 0)
    h, w = good.shape; g = good.reshape(h // 2, 2, w // 2, 2); n = g.sum((1, 3)); s = np.where(good[..., None], a, 0).reshape(h // 2, 2, w // 2, 2, -1).sum((1, 3)) / np.maximum(n, 1)[..., None]
    return np.where(good[..., None], a, np.kron(fill(s, n > 0), np.ones((2, 2, 1))))
# ---- MakeHuman lays the whole body out on one picture and leaves the face two hundred texels. Here the face gets most of it.
def islands():
    up = list(range(len(BT)))
    def root(i):
        while up[i] != i: up[i] = up[up[i]]; i = up[i]
        return i
    for g, _, u in BF:
        if g == "body":
            for a in u[1:]: up[root(a)] = root(u[0])
    k = np.array([root(i) for i in range(len(BT))]); find = lambda x, y: k[np.argmin(((BT - (x, y))**2).sum(1))]
    return k == find(.8732, .4832), k == find(.84, .07)
FACE_UV, MOUTH_UV = islands()
def layout(used):
    """The new place of every point of the picture: the face at three times its size, back of the head and chest smaller."""
    N = np.zeros_like(BT); u, v = BT[:, 0], BT[:, 1]
    a = np.stack([np.interp(u, [.640, .757, .962, .995], [.004, .064, .679, .700]), np.interp(v, [.148, .363, .603, .819], [.004, .070, .790, .856])], 1)
    N[FACE_UV] = a[FACE_UV]
    b = np.stack([.01 + (u - .757) * 1., .868 + (v - .011) * 1.], 1); N[MOUTH_UV] = b[MOUTH_UV]
    rest = ~FACE_UV & ~MOUTH_UV; q = np.array([i for i in used if rest[i]])
    if len(q): lo, hi = BT[q].min(0), BT[q].max(0); N[rest] = (np.array([.712, .006]) + (BT - lo) / (hi - lo) * [.282, .988])[rest]
    return N
PPC = 57.8  # texels to a centimetre of face
def ss(a, b, v): t = np.clip((v - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)

def mesh(verts, faces, uvs, m, move=None):
    """verts in Unreal cm; faces keep their own UVs."""
    used = sorted({i for f in faces for i in f}); at = {i: k for k, i in enumerate(used)}
    me = bpy.data.meshes.new("m"); me.from_pydata([P(verts[i]) for i in used], [], [[at[i] for i in f] for f in faces])
    uv = me.uv_layers.new(name="UV").data; k = 0
    for u in uvs:
        for q in u: uv[k].uv = q; k += 1
    if move is not None:  # how far each point goes in a blink, an open mouth, a smile and a sad look: eight numbers, two to a UV layer
        for c in range(4):
            lay = me.uv_layers.new(name="F%d" % c).data
            for l in me.loops: q = move[used[l.vertex_index]]; lay[l.index].uv = (q[2 * c], q[2 * c + 1])
    me.materials.append(mat(m)); o = bpy.data.objects.new("o", me); bpy.context.collection.objects.link(o); o["smooth"] = 180; o["photo"] = 1; parts.append(o); return o

def ship(name, far=0, drop=()):
    """Like finish(), but photo parts keep the UVs they came with."""
    global parts
    people = name.startswith("SM_Person") or name.endswith("Body")
    for o in parts:
        apply(o); ang = o.get("smooth", 40); me = o.data
        for p in me.polygons: p.use_smooth = ang > 0
        if 0 < ang < 180: me.set_sharp_from_angle(angle=math.radians(ang))
        if not o.get("photo"):
            old = [d.uv[0] for d in me.uv_layers["R"].data] if "R" in me.uv_layers else None
            while me.uv_layers: me.uv_layers.remove(me.uv_layers[0])
            uv = me.uv_layers.new(name="UV").data
            if old:
                lay = me.uv_layers.new(name="R").data; uv = me.uv_layers["UV"].data
                for d, q in zip(lay, old): d.uv = (q, 0)
            for p in me.polygons:
                a, b = [(1, 2), (0, 2), (0, 1)][max(range(3), key=lambda i: abs(p.normal[i]))]
                for li in p.loop_indices: co = me.vertices[me.loops[li].vertex_index].co; uv[li].uv = (co[a], co[b])
    def export(o, n):
        if people: bake_bones(o)
        for x in bpy.data.objects: x.select_set(x is o)
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, n + ".fbx"), use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE", use_tspace=False, bake_anim=False, path_mode="STRIP")
        o.data.calc_loop_triangles(); print("MODEL", n, len(o.data.loop_triangles), "tris", [m.name for m in o.data.materials])
    light = []
    if far:
        for o in parts:
            if not any(d in o.data.materials[0].name or o.get("tag") == d for d in drop): c = o.copy(); c.data = o.data.copy(); bpy.context.collection.objects.link(c); light.append(c)
    o = join(parts); parts = []; o.name = name; o.data.name = name; export(o, name); keepers.append(o)
    if far:
        tiny = []  # for people a street away: few triangles and few materials
        for o in (light if people else []):
            m = o.data.materials[0].name
            if any(k in m for k in ("Eye", "Brow", "Leather")): continue
            c = o.copy(); c.data = o.data.copy(); bpy.context.collection.objects.link(c); tiny.append(c)
            if m in ("Skin_Hand", "Skin_Arm"):  # hands borrow the cheek
                c.data.materials[0] = next(x.data.materials[0] for x in light if x.data.materials[0].name.startswith("Skin_") and x.data.materials[0].name not in ("Skin_Hand", "Skin_Arm"))
                for d in c.data.uv_layers["UV"].data: d.uv = (.40, .62)
        o = join(light); d = o.modifiers.new("d", "DECIMATE"); o.data.calc_loop_triangles(); d.ratio = min(1, far / len(o.data.loop_triangles)); apply(o); o.name = name + "Far"; export(o, name + "Far"); bpy.data.objects.remove(o)
        if not people: return
        o = join(tiny); d = o.modifiers.new("d", "DECIMATE"); o.data.calc_loop_triangles(); d.ratio = min(1, 800 / len(o.data.loop_triangles)); apply(o); o.name = name + "Tiny"; export(o, name + "Tiny"); bpy.data.objects.remove(o)
keepers = []

# ---------------------------------------------------------------- hands
ARM = [None]
def hands():
    """The left hand turned to hang from the wrist: palm toward the body, thumb forward, fingers a little curled. The right one is its mirror."""
    J = {}
    for g, f, _ in BF:
        if g.startswith("joint-l-"): J.setdefault(g, set()).update(f)
    B = shape(mid("caucasian", "male", .2)); J = {k: B[sorted(v)].mean(0) for k, v in J.items()}
    W, tip, i1, i4, th = J["joint-l-hand"], J["joint-l-finger-3-4"], J["joint-l-finger-2-1"], J["joint-l-finger-5-1"], J["joint-l-finger-1-4"]
    d = tip - W; s = 17.8 / np.linalg.norm(d); d /= np.linalg.norm(d); fwd = i1 - i4; fwd -= d * fwd.dot(d); fwd /= np.linalg.norm(fwd); n = np.cross(d, fwd); n *= np.sign((th - (i1 + i4) / 2).dot(n))
    R = B - W; along, ahead, palm = R @ d * s, R @ fwd * s, R @ n * s; knuckle = (i1 - W) @ d * s
    F = [(f, u) for f, u in BODY if all(along[i] > -4.5 and abs(ahead[i]) < 13 and abs(palm[i]) < 9 for i in f)]
    r = 11.; q = np.clip(along - knuckle, 0, None); a = q / r; low = along - q  # bend everything past the knuckles round an arc toward the palm
    z = low + np.sin(a) * (r - palm); y = np.where(q > 0, r - np.cos(a) * (r - palm), palm)
    uv = BT[np.array(sorted({i for _, u in F for i in u}))]; lo, hi = uv.min(0) - .003, uv.max(0) + .003; side = (hi - lo).max(); CU = (BT - lo) / side
    full = picture(glob.glob(MH + "/pack/skins/middleage_caucasian_male/*_diffuse*.png")[0]); H = full.shape[0]; g = (np.arange(512) + .5) / 512
    ph = lin(full[np.clip(((lo[1] + g * side) * H).astype(int), 0, H - 1)][:, np.clip(((lo[0] + g * side) * H).astype(int), 0, H - 1), :3]); m = np.median(ph[ph.sum(-1) > .15], 0); ARM[0] = m; keep("T_Skin_Hand_D", np.dstack([ph / m * .5, np.full((512, 512), .55)]))
    l = ph.mean(-1); bump = np.clip(blur(l, .7) - blur(l, 4), -.05, .05) * 3; dx, dy = np.gradient(bump, axis=1), np.gradient(bump, axis=0); nz = 1 / np.sqrt(1 + dx * dx + dy * dy); keep("T_Skin_Hand_N", np.dstack([-dx * nz * .5 + .5, dy * nz * .5 + .5, nz * .5 + .5, np.ones((512, 512))]))
    for name, sd in (("SM_HandL", -1), ("SM_HandR", 1)):
        o = mesh(np.stack([ahead, -sd * y, -z], 1), [f for f, _ in F], [[CU[i] for i in u] for _, u in F], "Skin_Hand"); bm = bmesh.new(); bm.from_mesh(o.data)
        c = bm.verts and sum((v.co for v in bm.verts), V()) / len(bm.verts); out = sum((f.calc_center_median() - c).dot(f.normal) * f.calc_area() for f in bm.faces)
        if out < 0: bmesh.ops.reverse_faces(bm, faces=bm.faces)
        bm.to_mesh(o.data); bm.free(); dm = o.modifiers.new("d", "DECIMATE"); dm.ratio = .5; ship(name, far=110)

# ---------------------------------------------------------------- heads
#          shape                                                                                     skin                       hair      hair tint       hat
def mid(r, g, a): return {q % (n, g, y): w for y, w in (("young", 1 - a), ("old", a)) for q, n in (("%s-%s-%s", r), ("%s-%s-%s-averagemuscle-averageweight", "universal"))}
def blend(*sets):
    d = {}
    for w, s in sets:
        for k, v in s.items(): d[k] = d.get(k, 0) + w * v
    return d
PEOPLE = {
    "JacketA": (blend((.75, mid("caucasian", "male", .35)), (.25, mid("african", "male", .3)), (1, {"nose/nose-hump-incr": .5, "head/head-square": .35, "chin/chin-width-incr": .3})), "middleage_caucasian_male", "short02", (.62, .50, .42)),
    "RobeA": (blend((.55, mid("african", "female", 0)), (.45, mid("caucasian", "female", 0)), (1, {"head/head-oval": .4, "mouth/mouth-upperlip-volume-incr": .25})), "young_african_female", None, None),
    "PorterA": (blend((.6, mid("asian", "male", .8)), (.4, mid("caucasian", "male", .8)), (1, {"head/head-age-incr": .35, "nose/nose-scale-vert-incr": .2})), "old_caucasian_male", "short02", (1.25, 1.2, 1.12)),
    "JacketB": (blend((.8, mid("caucasian", "female", .15)), (.2, mid("asian", "female", .1)), (1, {"head/head-triangular": .3})), "young_caucasian_female", "ponytail01", (.62, .42, .30)),
    "RobeB": (blend((.6, mid("african", "male", .5)), (.4, mid("caucasian", "male", .5)), (1, {"nose/nose-hump-incr": .6, "nose/nose-scale-vert-incr": .25})), "middleage_african_male", None, None),
    "PorterB": (blend((.7, mid("asian", "female", .35)), (.3, mid("african", "female", .3)), (1, {"head/head-fat-incr": .35, "mouth/mouth-angles-up": .3})), "middleage_asian_female", "ponytail01", (.22, .19, .19)),
    "Rider": (blend((.8, mid("caucasian", "male", .15)), (.2, mid("asian", "male", .1)), (1, {"head/head-square": .2})), "young_caucasian_male2", None, None),
}
# The four with a part in the story have a head each that nobody else wears.
both = lambda n, w: {n % q: w for q in "lr"}
PEOPLE.update({
    "Nell": (blend((.8, mid("caucasian", "female", .50)), (.2, mid("asian", "female", .45)), (1, {"head/head-oval": .35, "mouth/mouth-upperlip-volume-incr": .1, "mouth/mouth-angles-up": .2}), (1, both("eyes/%s-eye-scale-incr", .25)), (1, both("cheek/%s-cheek-bones-incr", .7)), (1, both("eyes/%s-eye-bag-incr", .45)), (1, both("eyes/%s-eye-eyefold-down", .35))), "middleage_caucasian_female", "ponytail01", (.60, .54, .50)),
    "Tomas": (blend((.95, mid("caucasian", "male", .86)), (.05, mid("asian", "male", .8)), (1, {"nose/nose-scale-vert-incr": .35, "nose/nose-hump-incr": .45, "head/head-age-incr": .3}), (1, both("eyes/%s-eye-bag-incr", .6)), (1, both("cheek/%s-cheek-bones-incr", .4))), "old_caucasian_male", "short02", (1.25, 1.2, 1.12)),
    "Kestrel": (blend((.5, mid("caucasian", "female", .06)), (.3, mid("african", "female", .05)), (.2, mid("asian", "female", .05)), (1, {"head/head-triangular": .45, "nose/nose-scale-horiz-decr": .3, "mouth/mouth-upperlip-volume-incr": .3, "mouth/mouth-angles-up": .25}), (1, both("eyes/%s-eye-scale-incr", .35)), (1, both("cheek/%s-cheek-bones-incr", .8)), (1, both("cheek/%s-cheek-volume-decr", .35))), "young_caucasian_female2", "braid01", (1.5, .80, .58)),
    "Eli": (blend((.88, mid("caucasian", "male", .12)), (.12, mid("asian", "male", .1)), (1, {"head/head-oval": .3, "chin/chin-prominent-incr": .3, "mouth/mouth-angles-up": .2}), (1, both("eyes/%s-eye-scale-incr", .25)), (1, both("cheek/%s-cheek-bones-incr", .5)), (1, both("cheek/%s-cheek-volume-decr", .55))), "young_caucasian_male", "short02", (.72, .55, .44)),
})
HERO = ("Nell", "Tomas", "Kestrel", "Eli")
for k_, (mix_, *_) in PEOPLE.items(): mix_["~%d" % sum(map(ord, k_))] = 1.
WOMEN = ("RobeA", "JacketB", "PorterB", "Nell", "Kestrel")
OLD = {"PorterA": .8, "Tomas": 1., "Nell": .45, "RobeB": .35, "PorterB": .25}
CAP, BRIM = ("JacketA", "JacketB", "Eli"), ("PorterA", "PorterB", "Tomas")
EYES = {"JacketA": "Brown", "RobeA": "Brown", "PorterA": "Grey", "JacketB": "Hazel", "RobeB": "Brown", "PorterB": "Brown", "Rider": "Hazel", "Nell": "Grey", "Eli": "Grey", "Tomas": "Blue", "Kestrel": "Green"}
BROWS = {"JacketA": ("012", (.24, .17, .13)), "RobeA": ("010", (.10, .075, .06)), "PorterA": ("001", (.58, .56, .53)), "JacketB": ("012", (.27, .18, .13)), "RobeB": ("001", (.11, .10, .09)), "PorterB": ("010", (.10, .085, .08)), "Nell": ("010", (.30, .25, .21)), "Tomas": ("001", (.70, .68, .64)), "Kestrel": ("012", (.24, .13, .09)), "Eli": ("001", (.25, .17, .12))}
RACE = {"RobeA": "african", "RobeB": "african", "PorterB": "asian"}
BODY = [(f, u) for g, f, u in BF if g == "body"]
def moves(kind):
    u = lambda *n: sum(target("expression/units/%s/%s" % (RACE.get(kind, "caucasian"), q)) for q in n)
    return [u("eye-left-closure", "eye-right-closure"), u("mouth-open"), u("mouth-corner-puller"), u("eyebrows-left-inner-up", "eyebrows-right-inner-up") + .8 * u("mouth-depression")]
def make(kind):
    mix, skin, hair, tint = PEOPLE[kind]; B = shape(mix); T4 = moves(kind)
    ids = np.array(sorted({i for f, _ in BODY for i in f})); b = B[ids]
    EYE = MH + "/pack/eyes/high-poly/high-poly.mhclo"; eye = fit(EYE, B); E = eye[0].mean(0)
    front = b[(abs(b[:, 0]) < .06) & (b[:, 1] > E[1] - 1.32) & (b[:, 1] < E[1] - .6)]
    chin = front[np.argmax(front @ np.array([0, -.6, .8]))]; top = b[:, 1].max(); s = 23.4 / (top - chin[1])
    level = b[abs(b[:, 1] - E[1]) < .25]; level = level[abs(level[:, 0]) < 1]; mz = (level[:, 2].max() + level[:, 2].min()) / 2
    U = lambda v: np.stack([(v[:, 2] - mz) * s - .6, -v[:, 0] * s, (v[:, 1] - chin[1]) * s + 151. - NECK], 1)  # to our axes, origin at the base of the neck
    def eight(at):
        """The four movements of some points, at(body) giving where they are: (forward, up) in a blink and with the mouth open, (sideways, up) in a smile, (up, forward of the smile) when sad."""
        p = at(B); b, j, m, w = (at(B + t) - p for t in T4); return np.stack([b[:, 0], b[:, 2], j[:, 0], j[:, 2], m[:, 1], m[:, 2], w[:, 2], m[:, 0]], 1)
    body = None if kind == "Rider" else Body(mix)
    V3 = U(B) if body is None else body.skin()[0] - np.array([0, 0, NECK]); ez = float(U(eye[0])[:, 2].mean()); cz = 151. - NECK
    hidden = {i for n in (WEAR[kind][:1] if body else ()) for i in body.wear(n)[4]}; deep = 9.5 if body is None else 19.
    r = np.hypot(V3[:, 0] + 2.5, V3[:, 1]); keep_v = (V3[:, 2] > cz + 1) | (r < 16); z0 = np.where(V3[:, 0] > 0, cz - 1.2, cz + 1.5)
    limit = 11 - 4.4 * np.clip((z0 - V3[:, 2]) / 3, 0, 1); k = np.where((V3[:, 2] < z0) & (r > limit) & (body is None), limit / np.maximum(r, .1), 1)  # shoulders drawn in to a column that sits inside the collar
    V3[:, 0] = (V3[:, 0] + 2.5) * k - 2.5; V3[:, 1] *= k
    ok = lambda i: V3[i][2] > cz - deep and (keep_v[i] or body is not None) and not (body is not None and V3[i][2] < cz - 3 and abs(V3[i][1]) > 13)
    F = [(f, u) for f, u in BODY if all(ok(i) for i in f) and not (hidden and all(i in hidden for i in f))]
    # leave out the inside of the mouth: faces whose outward ray soon meets the head again
    tree = BVHTree.FromPolygons([Vector(v) for v in V3], [f for f, _ in F])
    G = []
    for f, u in F:
        c = V3[f].mean(0); n = np.cross(V3[f[2]] - V3[f[0]], V3[f[-1]] - V3[f[1]]); n = -n / (np.linalg.norm(n) + 1e-9)  # axes are mirrored
        inside = c[0] < V3[:, 0].max() and cz + 2 < c[2] < cz + 6.5 and abs(c[1]) < 3.2 and sum(tree.ray_cast(Vector(c + d * .05), Vector(d))[0] is not None for d in (np.array([1., 0, 0]), np.array([.9, .35, .2]), np.array([.9, -.35, .2]))) == 3
        if not inside or body is not None: G.append((f, u))
    F = G; CU = layout(sorted({i for _, u in F for i in u}))
    mesh(V3, [f for f, _ in F], [[CU[i] for i in u] for _, u in F], "Skin_" + kind, None if body is None else eight(U))
    crown = (168.4 if kind in CAP else 173 if kind in BRIM else {"RobeB": 172, "Rider": 171}.get(kind, 999)) - NECK; o = parts[-1]; bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if (max if kind in CAP else min)(v.co.z for v in f.verts) * 100 > crown], context="FACES"); bm.to_mesh(o.data); bm.free()  # hidden by the hat
    if kind not in HERO: d = o.modifiers.new("d", "DECIMATE"); d.ratio = .62
    else:  # twice as fine for close shots, still passing through every point it had
        rest = [v.co.copy() for v in o.data.vertices]; d = o.modifiers.new("s", "SUBSURF"); d.levels = d.render_levels = 1; d.uv_smooth = "NONE"
        for _ in range(4):
            e = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
            for v, a in zip(o.data.vertices, rest): v.co += a - e.vertices[v.index].co
            o.data.update(); bpy.context.view_layer.update()
    # ---- the photograph, divided by its own average so the game can give each person their own skin tone
    n = 2048; full = picture(glob.glob("%s/pack/skins/%s/*_diffuse*.png" % (MH, skin))[0]); H = full.shape[0]
    tri = [(f[0], f[k], f[k + 1]) for f, _ in F for k in range(1, len(f) - 1)]; tuv = [np.array([CU[u[0]], CU[u[k]], CU[u[k + 1]]]) for _, u in F for k in range(1, len(u) - 1)]
    M = positions([list(t) for t in tri], tuv, V3, n); has = ~np.isnan(M[..., 0]); X, Y, Z = (np.nan_to_num(M[..., k], nan=-99) for k in range(3)); YS = Y; Y = abs(Y)
    # where each texel of the new picture comes from in the old one
    old_uv = np.array([[*q, 0] for q in BT]); W = positions([[u[0], u[k], u[k + 1]] for _, u in F for k in range(1, len(u) - 1)], tuv, old_uv, n)[..., :2]
    W = np.nan_to_num(W) * H - .5; px, py = np.clip(W[..., 0], 0, H - 1.001), np.clip(W[..., 1], 0, H - 1.001); x0, y0 = px.astype(int), py.astype(int); fx, fy = (px - x0)[..., None], (py - y0)[..., None]; q = full[..., :3]
    ph = (q[y0, x0] * (1 - fx) + q[y0, x0 + 1] * fx) * (1 - fy) + (q[y0 + 1, x0] * (1 - fx) + q[y0 + 1, x0 + 1] * fx) * fy; ph = fill(ph, has)
    # ---- how much sky each point of the head sees, and how near the hair is: this is what gives a face its depth
    pn = np.zeros_like(V3)
    for a, b, c in tri: q = -np.cross(V3[b] - V3[a], V3[c] - V3[a]); pn[a] += q; pn[b] += q; pn[c] += q
    pn /= np.linalg.norm(pn, axis=1, keepdims=True) + 1e-9; solids = [tree, BVHTree.FromPolygons([Vector(v) for v in U(eye[0])], [x[1] for x in eye[2]])]
    golden = [(lambda z, a: Vector((math.sqrt(1 - z * z) * math.cos(a), math.sqrt(1 - z * z) * math.sin(a), z)))(1 - 2 * (k + .5) / 72, k * 2.39996) for k in range(72)]
    see = np.ones((len(V3), 3), np.float32); near = None
    if hair:
        from mathutils.kdtree import KDTree
        hv = U(fit(MH + "/pack/hair/%s/%s.mhclo" % (hair, hair), B)[0]); near = KDTree(len(hv)); [near.insert(Vector(v), k) for k, v in enumerate(hv)]; near.balance()
    for i in {i for t in tri for i in t}:
        n0 = Vector(pn[i]); p0 = Vector(V3[i]) + n0 * .07; a = t = 0.
        for d0 in golden:
            w0 = d0.dot(n0)
            if w0 <= .05: continue
            t += w0; h0 = min((s0.ray_cast(p0, d0, 5.)[3] or 9. for s0 in solids)); a += w0 * min(1., h0 / 5.) if h0 < 9 else w0
        see[i, 0] = a / max(t, 1e-6)
        if near: see[i, 1] = near.find(Vector(V3[i]))[2]
    A3 = np.nan_to_num(positions([list(t) for t in tri], tuv, see, n), nan=1.); open_, hairy = A3[..., 0], A3[..., 1]
    L = lin(ph); lum = L.mean(-1); face = has & (X > 3) & (Z > cz + 3); mean = np.median(L[face], 0); r = L / mean * .5; g1 = r.mean(-1, keepdims=True); r = r + (g1 - r) * (.22 + .4 * OLD.get(kind, 0))
    rng = np.random.default_rng(len(kind) * 7 + ord(kind[-1]))
    h = ez - cz; mouth, nose = cz + .36 * h, cz + .57 * h  # rough face landmarks
    old = OLD.get(kind, 0); fem = kind in WOMEN; ey = float(abs(U(eye[0])[:, 1]).mean())
    def noise(a, b=0):
        """Speckle between two sizes given in centimetres."""
        k = 2 if a * PPC > 3 else 1; q = blur(rng.standard_normal((n // k, n // k)), a * PPC / k); q = q - blur(q, b * PPC / k) if b else q; q = np.kron(q, np.ones((k, k))) if k > 1 else q; q = blur(q, 1.) if k > 1 else q; return q / q.std()
    spot = lambda y, z, a, b: np.where(X > 1, np.exp(-((Y - y) / a)**2 - ((Z - z) / b)**2), 0)
    # the photograph is soft at this size: bring back its own edges, then what it was too small to show
    r = r * np.clip(1 + 1.1 * (lum - blur(lum, 5)) / (blur(lum, 5) + .02) + .5 * (blur(lum, 4) - blur(lum, 16)) / (blur(lum, 16) + .02), .6, 1.4)[..., None]
    red, tan, spk = noise(.16, .5), noise(.45, 1.6), noise(.018, .06)
    r = r * (1 + red[..., None] * np.array([.008, -.020, -.018]) + tan[..., None] * np.array([.008, .002, -.010]) + .030 * spk[..., None] + .022 * noise(.05, .14)[..., None])
    # blood under the skin: cheeks, nose, chin, ears; a little blue and brown under the eyes; blotches; freckles or the spots of age
    warm = .85 * spot(4.3, nose + .5, 2., 1.7) + .8 * spot(0, nose + .6, 1.3, 1.) + .35 * spot(0, cz + .8, 1.6, 1.) + .6 * ((Y > 6.6) & (X < 2) & (Z > nose - 1)) + .16 * noise(.9)
    under = spot(ey, ez - 1.35, 1.7, .62) * (.5 + .5 * old) + .4 * spot(ey, ez + .3, 1.9, 1.)
    r = r * (1 + warm[..., None] * np.array([.10, -.085, -.10])) * (1 - under[..., None] * np.array([.17, .20, .13]))
    veins = np.exp(-(noise(.10, .5) / .10)**2) * np.clip(.9 * spot(3.6, nose + .3, 1.6, 1.1) + .8 * spot(1., nose + .3, .7, .7), 0, 1) * (.10 + .30 * old); r = r * (1 - veins[..., None] * np.array([.10, .40, .34]))
    fr = noise(.055, .16); fr = np.clip(fr - (1.5 if kind in ("Eli", "Kestrel") else 2.2 - .5 * old), 0, 1) * np.clip(spot(3.5, nose + 1.3, 4., 2.2) + (.6 * old), 0, 1); r = r * (1 - fr[..., None] * np.array([.20, .32, .40]))
    mole = np.zeros((n, n))
    for _ in range(5): a, b = rng.uniform(-6, 6), rng.uniform(cz, ez + 5); mole = np.maximum(mole, np.where(X > 1, np.exp(-(((YS - a)**2 + (Z - b)**2) / .085**2)), 0) * rng.uniform(.3, .8))
    r = r * (1 - mole[..., None] * np.array([.50, .62, .66]))
    # lips: fuller in colour, with fine upright creases
    lips = np.sqrt((Y / 2.7)**2 + ((Z - mouth - .1) / .85)**2); lip = ss(1.12, .82, lips + .03 * noise(.12)) * (X > 3); crease = np.sin(YS * 34 + 2.6 * noise(.25)) * .5 + .5
    r = r * (1 - lip[..., None] * np.array([.02, .12, .10]) * (1.2 if fem else .7)) * (1 - .10 * (lip * crease**3)[..., None])
    beard = None
    if kind in ("PorterA", "RobeB", "JacketA", "Rider", "Tomas", "Eli"):
        edge = np.minimum.reduce([X + 1.2 + np.clip(Z - mouth, 0, 9) * .1, nose + .1 + np.clip(Y - 4.4, 0, 9) * 1.1 - np.clip(3.6 - Y, 0, 9) * .55 - Z, Z - (cz - 2.6)])
        edge = np.minimum(edge, (np.sqrt((Y / 3.0)**2 + ((Z - mouth - .1) / 1.15)**2) - 1) * 2.2); edge = edge + .16 * noise(.22); beard = np.where(has, edge, -9)
        full_ = kind in ("PorterA", "RobeB", "Tomas"); L0 = 12 if full_ else 4  # single hairs, each a short stroke down the face
        dots = (rng.random((n, n)) < (.020 if full_ else .012)).astype(np.float32) * rng.uniform(.5, 1, (n, n)); hairs = sum(np.roll(np.roll(dots, k, 1), (k * 3) // 10, 0) * (1 - .5 * k / L0) for k in range(L0)); hairs = np.clip(blur(hairs, .75) * 1.5, 0, 1)
        shade = ss(0, 1.6, beard) * np.clip((.42 if full_ else .16) + (.55 if full_ else .62) * hairs, 0, .95); grain = (hairs - hairs.mean()) / hairs.std()
        hue = np.array([.50, .62, .78]) if kind in ("PorterA", "Tomas") else np.array([.09, .09, .10]) if kind == "Eli" else np.array([.075, .08, .095]); r = r * (1 - shade[..., None]) + hue * (1 + .12 * np.clip(grain, -1.8, 1.8))[..., None] * shade[..., None]
    if near:  # scalp in the colour of the hair, so none shines through
        c0 = np.array(tint) * (.20 if kind not in ("PorterA", "Tomas") else 1.1); k0 = ss(.75, .2, hairy + .10 * noise(.12)) * ss(ez + 1.5, ez + 3.5, Z + np.clip(-X, 0, 6) * 1.5) * .85 * ss(3.2, 1.2, X); r = r * (1 - k0[..., None]) + c0 * .5 * k0[..., None]
    shut = np.clip(open_, 0, 1); r = r * (.38 + .62 * shut**1.1)[..., None] * (1 + (1 - shut)[..., None] * np.array([.12, -.03, -.05])); r = r * (.10 + .90 * ss(.02, .13, shut))[..., None]  # light that does get into a crease has been through skin
    fine = lum - blur(lum, 30); fine = fine / (abs(fine[face]).mean() * 4 + 1e-6)
    oily = np.clip(spot(0, nose + 1.5, 1.6, 3.) + .7 * spot(0, ez + 4, 4.5, 2.2) + .5 * spot(0, cz + .8, 1.6, 1.), 0, 1)
    pores = noise(.022, .07); rough = np.clip(.56 - .11 * oily - .15 * lip + .04 * fine + .05 * pores + .03 * noise(.3, 1.) + .04 * old, .30, .78)
    if beard is not None: rough = rough + ss(0, 1.5, beard) * .12
    keep("T_Skin_%s_D" % kind, np.dstack([fill(r, has), rough]))
    # ---- relief, in centimetres: what the photograph shows, pores, and the lines that come with age
    relief = np.clip(blur(lum, 2.5) - blur(lum, 22.), -.06, .06) / max(lum[face].mean(), .05) * (.055 + .05 * old) - .0032 * np.clip(pores, 0, 2.5) * (.5 + .8 * oily + .5 * old) * (1 - lip) + .0020 * noise(.05, .16) * (1 + old)
    relief = relief - lip * .010 * crease**2
    wob = .10 * noise(.7); lines = np.zeros((n, n))
    for q in (3.1, 4.05, 5.0): lines -= np.exp(-((Z - ez - q - 2 * wob - .02 * Y * Y) / .09)**2) * (Y < 5) * (X > 2) * (.6 + .4 * np.sin(YS * 1.3 + q * 5))  # brow
    for q in (-.35, -.05, .2, .5): t = Y - ey - 1.9; lines -= np.exp(-((Z - ez + .3 - q - q * 1.2 * t - wob) / .055)**2) * ss(0, .5, t) * ss(2.3, 1., t) * (X > 0)  # corners of the eyes
    for q in (0., .32): lines -= .8 * np.exp(-((Z - (ez - 1.25 - q + .10 * (Y - ey)**2) - .6 * wob) / .06)**2) * ss(1.9, 1.2, abs(Y - ey)) * (X > 1)  # under them
    relief = relief + lines * (.004 + .024 * old)
    if beard is not None: relief = relief + ss(0, 1.5, beard) * grain * (.004 if full_ else .0015)
    relief = np.where(has, relief, 0); dx, dy = np.gradient(relief, axis=1) * PPC, np.gradient(relief, axis=0) * PPC; dx, dy = np.clip(dx, -1.2, 1.2), np.clip(dy, -1.2, 1.2); nz = 1 / np.sqrt(1 + dx * dx + dy * dy)
    keep("T_Skin_%s_N" % kind, np.dstack([-dx * nz * .5 + .5, dy * nz * .5 + .5, nz * .5 + .5, np.ones((n, n))]))
    # ---- eyes, brows, lashes, hair
    def add(path, slot, lift=0., keepif=None, stir=True):
        v, vt, f = fit(path, B); v = U(v); v[:, 0] += lift; f = [x for x in f if keepif is None or keepif(v[x[1]])]
        return mesh(v, [x[1] for x in f], [[vt[i] for i in x[2]] for x in f], slot, eight(lambda q: U(fit(path, q)[0])) if body is not None and stir else None)
    ea = picture(MH + "/pack/eyes/materials/grey_eye.png")[..., 3]; ev, et, ef = eye; seen = lambda u: ea[int(min(max(u[1], 0), .999) * ea.shape[0]), int(min(max(u[0], 0), .999) * ea.shape[1])] > .9
    ef = [x for x in ef if all(seen(et[i]) for i in x[2]) and seen(et[x[2]].mean(0))]; mesh(U(ev), [x[1] for x in ef], [[et[i] for i in x[2]] for x in ef], "Photo_Eye" + EYES[kind])
    if kind in HERO: add(MH + "/pack/teeth/teeth_base/teeth_base.mhclo", "Photo_Teeth")
    if kind != "Rider":
        q, t = BROWS[kind]; add(MH + "/pack/eyebrows/eyebrow%s/eyebrow%s.mhclo" % (q, q), "Photo_Brow" + kind, .05)
        a = picture(MH + "/pack/eyebrows/eyebrow%s/eyebrow%s.png" % (q, q), (512, 512)); m = a[..., :3].mean(-1, keepdims=True); a[..., :3] = np.array(t) * (.75 + .5 * np.clip(m / max(float(m[a[..., 3] > .5].mean()), .01), 0, 2) * .5); a[..., 3] *= .80; keep("T_Brow%s_P" % kind, a)
    add(MH + "/pack/eyelashes/%s.mhclo" % ("eyelashes01/eyelashes01" if fem else "eyelashes02/eyelashes02"), "Photo_Lash")
    hat = 167.9 if kind in CAP else 169.4 if kind in BRIM else None
    if hair:
        cut = lambda p: (p[:, 2] + NECK - hat - .12 * (p[:, 0])).min() < 1.5
        o = add(MH + "/pack/hair/%s/%s.mhclo" % (hair, hair), "Photo_Hair" + kind, 0., cut if hat else None, stir=False)
        if kind == "PorterB":  # this head is wider than the hair was made for
            for v in o.data.vertices:
                if v.co.x > -.10: c0 = Vector((-.015, 0, (ez + 3) / 100)); v.co = c0 + (v.co - c0) * 1.03
        for v in (o.data.vertices if hat else ()):  # tuck the top under the hat
            x, y = v.co.x * 100 + .8, v.co.y * 100; k = math.sqrt((x / 9.5)**2 + (y / 8.15)**2); h2 = v.co.z * 100 + NECK - hat - .12 * x
            if h2 > -2.4 and k > .97: k = .97 + (k - .97) * max(0, min(1, (-h2 - .6) / 1.8)); q = math.sqrt((x / 9.5)**2 + (y / 8.15)**2); v.co.x = (x * k / q - .8) / 100; v.co.y = y * k / q / 100
        if len(o.data.polygons) > 3000 and kind not in HERO: d = o.modifiers.new("d", "DECIMATE"); d.ratio = .5
        a = picture(glob.glob("%s/pack/hair/%s/*_diffuse.png" % (MH, hair))[0], (1024, 1024)); a[..., :3] *= tint
        if kind == "Nell":  # grey coming in, strand by strand
            g0 = np.fft.fft2(rng.standard_normal((1024, 1024))); fy, fx = np.fft.fftfreq(1024)[:, None], np.fft.fftfreq(1024)[None]; g0 = np.real(np.fft.ifft2(g0 * np.exp(-2 * math.pi**2 * ((60 * fy)**2 + (2.2 * fx)**2)))); g0 = .75 * ss(-.2, 1.8, g0 / g0.std())[..., None]; m = a[..., :3].mean(-1, keepdims=True); a[..., :3] = a[..., :3] * (1 - g0) + (m * 1.25 + .10) * g0
        if kind in ("PorterA", "Tomas"): m = a[..., :3].mean(-1, keepdims=True); a[..., :3] = m * [1.30, 1.28, 1.24] + .16
        if kind in ("Kestrel", "Eli"): m = a[..., :3].mean(-1, keepdims=True); a[..., :3] = .3 * a[..., :3] + .7 * m * np.array([1.25, .92, .78] if kind == "Kestrel" else [1.15, .95, .84])
        if kind == "Kestrel":  # painted shine and shade taken out: the game's own light does that
            m = a[..., :3].mean(-1); low = blur(m, 28); a[..., :3] = np.array([.150, .078, .052]) * np.clip(m / np.maximum(low, .02), .78, 1.45)[..., None]
        keep("T_Hair%s_P" % kind, a)
    # ---- single locks of hair over the shaped cap of it, and whiskers over the painted beard
    grow = np.random.default_rng(sum(map(ord, kind)) + 1); V3n = np.array(V3)
    def cards(P0, N0, flow, solid, length, width, lift, move=None, seg=4, off=.05, tufts=(0, 1, 2, 3), wild=.16):
        """Ribbons that start at P0, follow flow(point, normal) over the surface and stand further off toward the tip."""
        vs, fs, us, mv = [], [], [], []
        for p0, n0 in zip(P0, N0):
            p, n1 = Vector(p0), Vector(n0); L0 = length * grow.uniform(.65, 1.25); wide = width * grow.uniform(.7, 1.3) / 2; up = lift * grow.uniform(.4, 1.6); c = tufts[int(grow.integers(0, len(tufts)))]; free, lost = 1., 9.; base = len(vs); stray = Vector(grow.standard_normal(3) * wild); flip = grow.random() < .5; row = []
            for s in range(seg + 1):
                d = Vector(flow(p, n1)) + stray; d -= n1 * d.dot(n1)
                if d.length < 1e-4: break
                d.normalize(); side = n1.cross(d).normalized(); a = s / seg; w = wide * (1 - .35 * a); q = p + n1 * (off + up * a * a); e = n1 * (.10 * wide)
                row.append((q - side * w - e, q + side * w - e, a)); p = p + d * (L0 / seg * free); hit = solid.find_nearest(p, 2.5)
                if hit[0] is not None and (hit[0] - p).length > .35 * L0 / seg * free and L0 > 2.5: free, lost = .07, min(lost, a)  # past the hem: a short loose tip
                elif hit[0] is not None:
                    p = hit[0]; m = hit[1] if hit[1].dot(n1) > 0 else -hit[1]; n1 = (n1 * .4 + m * .6).normalized()
            if len(row) <= seg or (lost < .75 and L0 > 4.5 and tied): continue  # tied back, nothing hangs loose at the hairline
            for q0, q1, a in row: vs += [q0, q1]
            u0, u1 = (c / 4 + .012, c / 4 + .238)[::-1 if flip else 1]
            for s in range(seg): i = base + 2 * s; a, b = 1 - s / seg, 1 - (s + 1) / seg; fs.append([i, i + 2, i + 3, i + 1]); us.append([(u0, a), (u0, b), (u1, b), (u1, a)])
            if move is not None: mv += [move[near3.find(Vector(p0))[1]]] * (2 * seg + 2)
        if not fs: return None
        i, j, k, _ = fs[0]; a, b, c = vs[i], vs[j], vs[k]; turned = (b - a).cross(c - a).dot(Vector(N0[0])) > 0  # P() mirrors, so outward here is inward there
        if turned: fs = [f[::-1] for f in fs]; us = [u[::-1] for u in us]
        print("CARDS", kind, len(fs) // seg); return mesh([tuple(v) for v in vs], fs, us, "Photo_Strand" + kind, np.array(mv) if move is not None else None)
    def scatter(tv, tris, count, keep_):
        """Points spread evenly over a surface, with the way out."""
        A, B2, C2 = (tv[tris[:, k]] for k in range(3)); nn = np.cross(B2 - A, C2 - A); ar = np.linalg.norm(nn, axis=1); pick = grow.choice(len(tris), count * 6, p=ar / ar.sum()); a, b = np.sqrt(grow.random(count * 6)), grow.random(count * 6)
        p = A[pick] * (1 - a)[:, None] + B2[pick] * (a * (1 - b))[:, None] + C2[pick] * (a * b)[:, None]; g = keep_(p, pick, np.stack([1 - a, a * (1 - b), a * b], 1)); p, m = p[g][:count], (nn / (ar[:, None] + 1e-9))[pick][g][:count]; return p, m
    from mathutils.kdtree import KDTree
    near3 = KDTree(len(V3n)); [near3.insert(Vector(v), k) for k, v in enumerate(V3n)]; near3.balance(); hero = kind in HERO; heart = np.array([-1.5, 0, ez + 3.])
    grey = kind in ("PorterA", "Tomas"); lock = None
    if hair:
        me = o.data; hv = np.array([(v.co.x * 100, -v.co.y * 100, v.co.z * 100) for v in me.vertices]); ht = np.array([(q.vertices[0], q.vertices[k], q.vertices[k + 1]) for q in me.polygons for k in range(1, len(q.vertices) - 1)]); shell = BVHTree.FromPolygons([Vector(v) for v in hv], [list(map(int, q)) for q in ht])
        out = lambda p, m: np.where(((p - heart) * m).sum(1)[:, None] > 0, m, -m)
        tail = Vector((-13., 0, ez + 2.)); tied = kind in ("Nell", "JacketB", "PorterB")
        if tied: flow = lambda p, m: tail - p if (tail - p).length > 3. and p.x > -13 else Vector((-.12, 0, -1.))
        elif kind == "Kestrel":  # swept over from a parting on the side where the front edge is highest
            fr = hv[hv[:, 0] > 5.]; high = -1. if fr[fr[:, 1] > 1.5][:, 2].min() < fr[fr[:, 1] < -1.5][:, 2].min() else 1.; part = Vector((3., 3.2 * high, hv[:, 2].max())); print("PARTING", high)
            flow = lambda p, m: (p - part).normalized() + Vector((0, 0, -.75))
        else: whorl = Vector((-5., 1.2, hv[:, 2].max())); flow = lambda p, m: (p - whorl).normalized() + Vector((0, 0, -.55))
        lid = lambda p: (p[:, 2] + NECK < hat + .12 * p[:, 0] + .4) if hat else np.ones(len(p), bool)
        onhead = lambda p: np.array([(near3.find(Vector(q))[2] < 3.2) for q in p])
        long_ = 8.5 if tied else 9.5 if kind == "Kestrel" else 4.2
        # three layers, as hairdressers cut it: broad locks that cover, finer ones that part and cross, and a few that stray
        for count, long2, wide_, lift, off, tufts, wild in (((1900, 1., 1.25, .10, .04, (0, 1), .05), (1500, .85, .85, .24, .12, (0, 1, 2), .10), (260, .8, .7, .55, .18, (3,), .24)) if hero else ((260, .9, 2.0, .15, .04, (0, 1), .08), (110, .7, 1.3, .40, .15, (1, 2), .16))):
            P0, N0 = scatter(hv, ht, count, lambda p, k, b: lid(p) & (onhead(p) | tied) & (hero | (p[:, 0] < 4))); N0 = np.where((onhead(P0) | (P0[:, 0] > -9.5))[:, None], out(P0, N0), N0)
            if tied: far = ~onhead(P0) & (P0[:, 0] <= -9.5); mid2 = np.stack([np.full(len(P0), hv[hv[:, 0] < -11.][:, 0].mean() if (hv[:, 0] < -11.).any() else -13.), 0 * P0[:, 1], P0[:, 2]], 1); N0 = np.where(far[:, None], np.where(((P0 - mid2) * N0).sum(1)[:, None] > 0, N0, -N0), N0)
            cards(P0, N0, flow, shell, long_ * long2, wide_, lift * (.5 if tied else 1.), None, (7 if hero else 5) if long_ > 5 else 5 if hero else 4, off, tufts, wild)
        # the edge: fine short hairs that begin on the skin, so no line shows where hair starts
        st = np.array(tri); edge_ = see[:, 1]; P0, N0 = scatter(V3n, st, 480 if hero else 110, lambda p, k, b: ((edge_[st[k]] * b).sum(1) < .75) & ((edge_[st[k]] * b).sum(1) > (.42 if tied else .12)) & (p[:, 2] > ez + (3. if tied else -2.)) & lid(p) & ((p[:, 2] > ez + 3) | (p[:, 0] < 2)))
        if len(P0) > 5 and hero: cards(P0, out(P0, N0), flow, tree, 2.0, .55, .10, None, 4, .02, (3,), .20)
        q = picture(os.path.join(TEX, "T_Hair%s_P.png" % kind)); a = q[..., 3] > .8; lock = (np.median(q[a][:, :3], 0) * .5 + q[a][:, :3].mean(0) * .5) * 1.10
    if kind == "Tomas":  # the crowd has a painted beard only
        st = np.array(tri); tu = np.array(tuv); deep_ = lambda p, k, b: beard[tuple(np.clip((np.einsum("ij,ijk->ik", b, tu[k])[:, ::-1] * n).astype(int), 0, n - 1).T)] > grow.uniform(.12, .9, len(p))
        P0, N0 = scatter(V3n, st, 2300 if hero else 520, lambda p, k, b: deep_(p, k, b)); fl = lambda p, m: Vector((.30 if p.z < mouth else .05, 0, -1.)); out2 = np.where(((P0 - np.array([-1., 0, cz + 4])) * N0).sum(1)[:, None] > 0, N0, -N0)
        cards(P0, out2, fl, tree, 1.3, .60, .30, eight(U), 3, .02, (2, 3), .22)
        if lock is None: lock = np.array([.10, .09, .085])
    if lock is not None:  # four tufts side by side, root at the top: every strand drawn on its own
        big = 2 if hero else 1; w, hh = 1024 * big, 512 * big; T4_ = np.zeros((hh, w, 4), np.float32); T4_[..., :3] = lock; yy = np.arange(hh); a0 = yy / hh; W4 = w // 4
        for c, (count, spread) in enumerate(((64, .52), (50, .48), (32, .44), (12, .40))):
            mid_ = c * W4 + W4 // 2; half = W4 * .44; bend = grow.uniform(-.12, .12)
            for k in range(count if hero else int(count * .6)):
                clump = round(grow.normal() * 3) / 3 * .42; g0 = max(-1, min(1, grow.normal() * spread * .55 + clump * .6)); x0 = mid_ + half * g0; g1 = max(-1, min(1, g0 * grow.uniform(.45, .95) + grow.uniform(-.14, .14) + bend)); x1 = mid_ + half * g1
                s0, s1 = grow.uniform(0, .20) * (.3 + abs(g0)), 1 - grow.uniform(0, .62) * (.45 + .55 * abs(g1)); xs_ = x0 + (x1 - x0) * a0**1.4 + 4 * big * np.sin(a0 * grow.uniform(1.5, 5) + k) * a0
                tone_ = grow.uniform(.55, 1.55) if not grey else grow.uniform(.62, 1.25); th = grow.uniform(.8, 1.7) * (1.3 if big == 2 else .8); hue = lock * np.array([1 + grow.uniform(-.06, .10), 1., 1 - grow.uniform(-.04, .08)])
                if kind == "Nell" and grow.random() < .13: hue = np.array([.30, .27, .24])
                if grey and grow.random() < .22: hue = lock * .55
                taper = np.clip((a0 - s0) / .05, 0, 1)**.5 * np.clip((s1 - a0) / .30, 0, 1)**.7
                for dx_ in range(-3, 4):
                    xi = np.floor(xs_).astype(int) + dx_; g_ = (taper > 0) & (xi >= c * W4 + 2) & (xi < (c + 1) * W4 - 2); al = np.clip(th * taper - abs(xi + .5 - xs_) + .5, 0, 1) * g_; yi = yy[g_]; xi = xi[g_]; al = al[g_]; m = al > T4_[yi, xi, 3] * .8
                    T4_[yi[m], xi[m], :3] = hue * tone_; T4_[yi[m], xi[m], 3] = np.maximum(T4_[yi[m], xi[m], 3], al[m])
        keep("T_Strand%s_P" % kind, T4_[::-1])  # row 0 is the bottom
    # ---- what they wear on their heads, fitted to this head by casting rays at it
    solid = tree  # with the mouth still closed
    def wrap(m, amount, rows=30, cols=56, low=-8., thick=0):
        """Cloth over the head: amount(point) is how far it stands off; below zero there is none."""
        c = Vector((-1., 0, 14.)); R = []; keepf = []
        for i in range(rows + 1):
            row = []
            for j in range(cols):
                a = 2 * math.pi * j / cols; z = low + (29.6 - low) * i / rows
                if z < 14: org = Vector((-1. if z > 5 else -1.5, 0, z)); d = Vector((math.cos(a), math.sin(a), 0))
                else: t = (z - 14) / 15.6 * math.pi / 2; org = c; d = Vector((math.cos(a) * math.cos(t), math.sin(a) * math.cos(t), math.sin(t)))
                hit = solid.ray_cast(org + d * 30, -d); p = hit[0] or org + d * 6; row.append((p, d, amount(p)))
            R.append(row)
        # Smooth over ears and nose the way cloth does.
        rad = np.array([[(p - (Vector((-1. if p.z > 5 else -1.5, 0, p.z)) if p.z < 14 else c)).length for p, _, _ in row] for row in R])
        for _ in range(3): rad = np.maximum(rad, (np.roll(rad, 1, 1) + np.roll(rad, -1, 1)) / 2)
        for _ in range(4): rad = (rad * 2 + np.roll(rad, 1, 1) + np.roll(rad, -1, 1)) / 4
        pts = [[p + d * (max(a, -.9) + rad[i][j] - (p - (Vector((-1. if p.z > 5 else -1.5, 0, p.z)) if p.z < 14 else c)).length) for j, (p, d, a) in enumerate(row)] for i, row in enumerate(R)]
        bad = {i * cols + j for i, row in enumerate(R) for j, (_, _, a) in enumerate(row) if a <= -.6}
        o = loft(pts, m, angle=180); bm = bmesh.new(); bm.from_mesh(o.data); bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if all(v.index in bad for v in f.verts) or len(f.verts) > 4], context="FACES"); bm.to_mesh(o.data); bm.free(); return o
    zz = lambda v: v - NECK
    def oval(o, k):
        for v in o.data.vertices: v.co.y *= k
    if kind in CAP:
        oval(lathe((-.8, 0, zz(168.9)), (-.12, 0, 1), [(-1.6, 9.7), (-1.4, 10.3), (.9, 10.4), (1.5, 11.2), (2.7, 11.9), (3.9, 11.4), (5, 9.6), (5.8, 6.4), (6.2, 2), (6.25, .2)], "Hat", 28, angle=100), .86)
        loft([[(6.7 + d * math.cos(q), 7.9 * math.sin(q), zz(168.3) - .9 * math.cos(q) * (d / 7) + h) for q in (math.pi * k / 12 - math.pi / 2 for k in range(13))] for d, h in ((3, 0), (7.6, -.4), (7.8, 0), (3, .7))], "Hat", angle=50)
    if kind in BRIM:
        oval(lathe((-.8, 0, zz(170)), (-.08, 0, 1), [(-1.2, 18.6), (-.7, 19.4), (0, 19), (.9, 11.4), (1.2, 10.3), (5, 9.8), (6.6, 9.2), (7.8, 7.9), (8.5, 5.6), (8.7, 3), (8.72, .2)], "Hat", 30, angle=70), .92)
        oval(lathe((-.8, 0, zz(170)), (-.08, 0, 1), [(1, 10.7), (3, 10.5), (3.1, 9.8)], "Leather", 30), .92)
    if kind == "RobeA":
        def cloth(p):
            hh = (ez - cz) / 2 + 3.1; e = (math.sqrt((p.y / 6.2)**2 + ((p.z - (cz + ez) / 2 - 2.6) / hh)**2) - 1) * 9 if p.x > 0 else 9
            return min(1.0 + (.55 * abs(math.sin(p.z * .55 + p.x * .35 + 1.2 * math.sin(p.y * .4))) + .3 * math.sin(p.x * .9 - p.z * .3)) * step(4, -2, p.x) + 1.0 * step(cz + 2, cz - 7, p.z), e)
        wrap("Scarf", cloth, 32, 64, 3.2)
    if kind == "RobeB":
        wrap("Scarf", lambda p: min(1.6, (p.z - (ez + 5.0)) * .8), 40, 48, 8.)
        for z, r, a, c in ((168.6, 9.0, 6, 2.6), (170.2, 9.4, -7, 2.9), (171.9, 9.2, 5, 3.0), (173.6, 8.2, -6, 3.1), (175.1, 6.4, 7, 3.1), (176.2, 4, -5, 3.0), (176.7, 1.6, 0, 2.8)):
            loft([[Vector((-.9 + (r + c * .75 * math.cos(g)) * math.cos(q), (r + c * .75 * math.cos(g)) * .86 * math.sin(q), zz(z) + math.sin(q) * r * math.tan(math.radians(a)) + math.cos(q) + c * .72 * math.sin(g))) for g in (2 * math.pi * k / 10 for k in range(10))] for q in (2 * math.pi * n / 26 for n in range(26))], "Scarf", closed=True, angle=180)
    if kind == "Rider":  # sits inside the helmet, already in the rider model's place
        for o in parts:
            for v in o.data.vertices: v.co += P((17, 0, 55))
        ship("SM_RiderHead"); riders(mix)
    else: person(kind, body)

def step(a, b, v): v = max(0, min(1, (v - a) / (b - a))); return v * v * (3 - 2 * v)
def pack(src, name, size, solid=False, tint=(1, 1, 1)):
    a = picture(src, size); a[..., :3] *= tint
    if solid: a[..., 3] = 1
    keep(name, a)
for k, q, t in (("Brown", "brown", (.80, 1.02, 1.0)), ("Hazel", "brownlight", (.95, .95, .95)), ("Grey", "grey", (.70, .74, .78)), ("Blue", "lightblue", (.80, .76, .76)), ("Green", "green", (.82, .76, .70))): pack(MH + "/pack/eyes/materials/%s_eye.png" % q, "T_Eye%s_P" % k, (1024, 1024), True, t)
pack(MH + "/pack/eyes/materials/brown_eye.png", "T_Eye_P", (512, 512), True, (.72, .80, .84)); pack(MH + "/pack/teeth/teeth_base/teeth.png", "T_Teeth_P", (512, 512), True, (.62, .58, .52)); pack(MH + "/pack/eyelashes/eyelashes02/eyelashes02.png", "T_Lash_P", (512, 512))
exec(open(os.path.join(HERE, "people_body.py")).read())
hands(); arms(); (sheet() if not ONLY or "sheet" in ONLY else None)
for k in PEOPLE:
    if not ONLY or k in ONLY: make(k)

if PRE:
    s = bpy.context.scene; s.render.engine = "BLENDER_EEVEE" if "BLENDER_EEVEE" in {e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items} else "BLENDER_EEVEE_NEXT"
    s.render.resolution_x, s.render.resolution_y = 1800, 1300; s.world = bpy.data.worlds.new("w"); s.world.use_nodes = True; s.world.node_tree.nodes["Background"].inputs[0].default_value = (.45, .42, .40, 1); s.world.node_tree.nodes["Background"].inputs[1].default_value = .7
    flat = dict(Hat=(.13, .085, .05), Scarf=(.34, .035, .022), Leather=(.075, .032, .016)); tone = dict(Arm=(.36, .22, .14), JacketA=(.42, .26, .175), RobeA=(.23, .125, .078), PorterA=(.36, .22, .14), Hand=(.42, .26, .175), JacketB=(.48, .32, .225), RobeB=(.15, .082, .052), PorterB=(.40, .26, .165), Rider=(.44, .28, .19), Nell=(.40, .25, .175), Tomas=(.40, .25, .17), Kestrel=(.33, .195, .125), Eli=(.41, .255, .175))
    for m in bpy.data.materials:
        m.use_nodes = True; t = m.node_tree; b = t.nodes["Principled BSDF"]; b.inputs["Roughness"].default_value = .55; n = m.name
        if n.startswith(("Skin_", "Photo_")):
            i = t.nodes.new("ShaderNodeTexImage"); photo = n.startswith("Photo_"); i.image = bpy.data.images.load(os.path.join(TEX, "T_" + (n[6:] + "_P" if photo else n + "_D") + ".png"))
            if photo: t.links.new(i.outputs[0], b.inputs["Base Color"]); c = t.nodes.new("ShaderNodeMath"); c.operation = "GREATER_THAN"; c.inputs[1].default_value = .4; t.links.new(i.outputs[1], c.inputs[0]); t.links.new(c.outputs[0], b.inputs["Alpha"])
            else: i.image.colorspace_settings.name = "Non-Color"; x = t.nodes.new("ShaderNodeVectorMath"); x.operation = "MULTIPLY"; x.inputs[1].default_value = [2 * v for v in tone[n[5:]]]; t.links.new(i.outputs[0], x.inputs[0]); t.links.new(x.outputs[0], b.inputs["Base Color"])
        elif n == "Outfit": i = t.nodes.new("ShaderNodeTexImage"); i.image = bpy.data.images.load(os.path.join(TEX, "T_Outfit_D.png")); i.image.colorspace_settings.name = "Non-Color"; x = t.nodes.new("ShaderNodeVectorMath"); x.operation = "MULTIPLY"; x.inputs[1].default_value = (.5, .46, .4); t.links.new(i.outputs[0], x.inputs[0]); t.links.new(x.outputs[0], b.inputs["Base Color"])
        else: b.inputs["Base Color"].default_value = (*flat.get(n, (.2, .2, .2)), 1)
    show = [o for o in keepers if "Person" in o.name or o.name.endswith("Body")]
    for o in keepers: o.hide_render = o not in show
    for k, o in enumerate(show): o.location = V((0, (len(show) - 1) * .42 - k * .84, 0))
    for e, a, c in ((3.2, (50, 0, 130), (1, .88, .74)), (1.0, (60, 0, 40), (.8, .88, 1))): l = bpy.data.objects.new("l", bpy.data.lights.new("l", "SUN")); l.data.energy = e; l.data.color = c; l.rotation_euler = [math.radians(q) for q in a]; bpy.context.collection.objects.link(l)
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); bpy.context.collection.objects.link(cam); s.camera = cam; w = max(len(show) * .84, 2.4)
    for name, p, at, wide in (("people.png", (9, 1.5, 1.2), (0, 0, .88), w + .3), ("people_back.png", (-9, 2.5, 1.5), (0, 0, .88), w + .3), ("people_faces.png", (9, 2.6, 1.7), (0, 0, 1.6), .62 * len(show))):
        cam.data.type = "ORTHO"; cam.data.ortho_scale = wide; cam.location = p; cam.rotation_euler = (V(at) - V(p)).to_track_quat("-Z", "Y").to_euler(); s.render.filepath = os.path.join(PRE[0], name); bpy.ops.render.render(write_still=True)

    # portraits, with every movement tried
    for o in keepers: o.hide_render = True; o.location = V((0, 0, 0))
    cam.data.type = "PERSP"; cam.data.lens = 150; s.render.resolution_x, s.render.resolution_y = 520, 620; s.world.node_tree.nodes["Background"].inputs[1].default_value = .55
    for o in keepers:
        if not (o.name.startswith("SM_Person") and "F0" in o.data.uv_layers): continue
        o.hide_render = False; me = o.data; rest = [v.co.copy() for v in me.vertices]; mv = np.zeros((len(rest), 8))
        for c in range(4):
            d = me.uv_layers["F%d" % c].data
            for l in me.loops: q = d[l.index].uv; mv[l.vertex_index, 2 * c:2 * c + 2] = (q[0], 1 - q[1])
        for name, w, at in (("a", (0, 0, 0, 0), (1, .12, 0)), ("b", (0, 0, 0, 0), (1, .75, .05)), ("c", (1, 0, 0, 1), (1, .12, 0)), ("d", (0, .6, .7, 0), (1, .3, 0))):
            for v, r0, q in zip(me.vertices, rest, mv): v.co = r0 + P((q[0] * w[0] + q[2] * w[1] + q[7] * w[2], q[4] * w[2], q[1] * w[0] + q[3] * w[1] + q[5] * w[2] + q[6] * w[3]))
            me.update(); d = V(at).normalized(); c0 = V((.02, 0, 1.63)); cam.location = c0 + d * 1.25; cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
            s.render.filepath = os.path.join(PRE[0], "p_%s_%s.png" % (o.name[9:], name)); bpy.ops.render.render(write_still=True)
        o.hide_render = True
