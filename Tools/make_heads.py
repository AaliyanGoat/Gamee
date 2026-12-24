# Builds realistic heads and hands from the MakeHuman base body and its CC0 skins, hair and eyes, then dresses them with our own hats, cloths and beards.
# Run with Blender: blender -b -P make_heads.py -- <makehuman folder> <fbx out> <texture out> [preview folder]
# The makehuman folder holds base/ (base.obj and targets from the MPFB2 repository) and pack/ (makehuman_system_assets_cc0.zip unpacked).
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
    for n, w in mix.items(): b += w * target(n)
    return b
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
def ss(a, b, v): t = np.clip((v - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)

def mesh(verts, faces, uvs, m):
    """verts in Unreal cm; faces keep their own UVs."""
    used = sorted({i for f in faces for i in f}); at = {i: k for k, i in enumerate(used)}
    me = bpy.data.meshes.new("m"); me.from_pydata([P(verts[i]) for i in used], [], [[at[i] for i in f] for f in faces])
    uv = me.uv_layers.new(name="UV").data; k = 0
    for u in uvs:
        for q in u: uv[k].uv = q; k += 1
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
                for d in c.data.uv_layers["UV"].data: d.uv = (.42, .52)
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
BODY = [(f, u) for g, f, u in BF if g == "body"]
def make(kind):
    mix, skin, hair, tint = PEOPLE[kind]; B = shape(mix)
    ids = np.array(sorted({i for f, _ in BODY for i in f})); b = B[ids]
    eye = fit(MH + "/pack/eyes/low-poly/low-poly.mhclo", B); E = eye[0].mean(0)
    front = b[(abs(b[:, 0]) < .06) & (b[:, 1] > E[1] - 1.32) & (b[:, 1] < E[1] - .6)]
    chin = front[np.argmax(front @ np.array([0, -.6, .8]))]; top = b[:, 1].max(); s = 23.4 / (top - chin[1])
    level = b[abs(b[:, 1] - E[1]) < .25]; level = level[abs(level[:, 0]) < 1]; mz = (level[:, 2].max() + level[:, 2].min()) / 2
    U = lambda v: np.stack([(v[:, 2] - mz) * s - .6, -v[:, 0] * s, (v[:, 1] - chin[1]) * s + 151. - NECK], 1)  # to our axes, origin at the base of the neck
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
        if not inside: G.append((f, u))
    F = G; uv = BT[np.array(sorted({i for _, u in F for i in u}))]; lo, hi = uv.min(0) - .004, uv.max(0) + .004; side = (hi - lo).max(); lo = (lo + hi) / 2 - side / 2
    CU = (BT - lo) / side
    mesh(V3, [f for f, _ in F], [[CU[i] for i in u] for _, u in F], "Skin_" + kind)
    crown = {"JacketA": 173, "JacketB": 173, "PorterA": 173, "PorterB": 173, "RobeB": 172, "Rider": 171}.get(kind, 999) - NECK; o = parts[-1]; bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if min(v.co.z for v in f.verts) * 100 > crown], context="FACES"); bm.to_mesh(o.data); bm.free()  # hidden by the hat
    d = o.modifiers.new("d", "DECIMATE"); d.ratio = .62
    # ---- the photograph, divided by its own average so the game can give each person their own skin tone
    n = 2048; full = picture(glob.glob("%s/pack/skins/%s/*_diffuse*.png" % (MH, skin))[0]); H = full.shape[0]
    g = (np.arange(n) + .5) / n; px = np.clip(((lo[0] + g * side) * H - .5), 0, H - 1.001); py = np.clip(((lo[1] + g * side) * H - .5), 0, H - 1.001)
    x0, y0 = px.astype(int), py.astype(int); fx, fy = (px - x0)[None, :, None], (py - y0)[:, None, None]; q = full[..., :3]
    ph = (q[y0][:, x0] * (1 - fx) + q[y0][:, x0 + 1] * fx) * (1 - fy) + (q[y0 + 1][:, x0] * (1 - fx) + q[y0 + 1][:, x0 + 1] * fx) * fy
    tri = [(f[0], f[k], f[k + 1]) for f, _ in F for k in range(1, len(f) - 1)]; tuv = [np.array([CU[u[0]], CU[u[k]], CU[u[k + 1]]]) for _, u in F for k in range(1, len(u) - 1)]
    M = positions([list(t) for t in tri], tuv, V3, n); has = ~np.isnan(M[..., 0]); X, Y, Z = (np.nan_to_num(M[..., k], nan=-99) for k in range(3)); Y = abs(Y)
    L = lin(ph); lum = L.mean(-1); face = has & (X > 3) & (Z > cz + 3); mean = np.median(L[face], 0); r = L / mean * .5
    rng = np.random.default_rng(len(kind) * 7 + ord(kind[-1]))
    h = ez - cz; mouth, nose = cz + .36 * h, cz + .57 * h  # rough face landmarks
    beard = None
    if kind in ("PorterA", "RobeB", "JacketA", "Rider"):
        edge = np.minimum.reduce([X + 1.2 + np.clip(Z - mouth, 0, 9) * .1, nose + 1.4 + np.clip(Y - 4., 0, 9) * .9 - np.clip(3.6 - Y, 0, 9) * .55 - Z, Z - (cz - 2.6)])
        lips = np.sqrt((Y / 3.0)**2 + ((Z - mouth - .1) / 1.15)**2); edge = np.minimum(edge, (lips - 1) * 2.2); beard = np.where(has, edge, -9)
        speck = blur(rng.standard_normal((n, n)), 1.1); speck = speck / speck.std()
        shade = ss(0, 1.6, beard) * ((.30 if kind in ("JacketA", "Rider") else .88) * (.82 + .18 * np.clip(speck, -1, 1)))
        hue = np.array([.55, .56, .60] if kind != "PorterA" else [.75, .74, .72]); r = r * (1 - shade[..., None] * (1 - hue))
    fine = lum - blur(lum, 10); fine = fine / (abs(fine[face]).mean() * 4 + 1e-6); rough = np.clip(.50 + .10 * ss(cz, ez, Z) * 0 + .06 * fine, .35, .75)
    keep("T_Skin_%s_D" % kind, np.dstack([r, rough]))
    bump = np.clip(blur(lum, 1.6) - blur(lum, 14.), -.05, .05) * 26 / max(lum[face].mean(), .05) * .16; dx, dy = np.gradient(bump, axis=1), np.gradient(bump, axis=0); nz = 1 / np.sqrt(1 + dx * dx + dy * dy)
    keep("T_Skin_%s_N" % kind, np.dstack([-dx * nz * .5 + .5, dy * nz * .5 + .5, nz * .5 + .5, np.ones((n, n))]))
    # ---- eyes, brows, lashes, hair
    def add(path, slot, lift=0., keepif=None):
        v, vt, f = fit(path, B); v = U(v); v[:, 0] += lift; f = [x for x in f if keepif is None or keepif(v[x[1]])]
        return mesh(v, [x[1] for x in f], [[vt[i] for i in x[2]] for x in f], slot)
    add(MH + "/pack/eyes/low-poly/low-poly.mhclo", "Photo_Eye")
    fem = kind in ("RobeA", "JacketB", "PorterB")
    if kind != "Rider": add(MH + "/pack/eyebrows/%s.mhclo" % ({"RobeA": "eyebrow010/eyebrow010", "JacketB": "eyebrow009/eyebrow009", "PorterB": "eyebrow009/eyebrow009"}[kind] if fem else "eyebrow001/eyebrow001"), "Photo_Brow%s" % (kind if fem else "A"), .05)
    add(MH + "/pack/eyelashes/%s.mhclo" % ("eyelashes01/eyelashes01" if fem else "eyelashes02/eyelashes02"), "Photo_Lash")
    hat = {"JacketA": 168.6, "JacketB": 168.6, "PorterA": 169.4, "PorterB": 169.4}.get(kind)
    if hair:
        cut = lambda p: (p[:, 2] + NECK - hat - .12 * (p[:, 0])).min() < 1.5
        o = add(MH + "/pack/hair/%s/%s.mhclo" % (hair, hair), "Photo_Hair" + kind, 0., cut)
        for v in o.data.vertices:  # tuck the top under the hat
            x, y = v.co.x * 100 + .8, v.co.y * 100; k = math.sqrt((x / 9.5)**2 + (y / 8.15)**2); h2 = v.co.z * 100 + NECK - hat - .12 * x
            if h2 > -2.4 and k > .97: k = .97 + (k - .97) * max(0, min(1, (-h2 - .6) / 1.8)); q = math.sqrt((x / 9.5)**2 + (y / 8.15)**2); v.co.x = (x * k / q - .8) / 100; v.co.y = y * k / q / 100
        if len(o.data.polygons) > 3000: d = o.modifiers.new("d", "DECIMATE"); d.ratio = .5
        a = picture(glob.glob("%s/pack/hair/%s/*_diffuse.png" % (MH, hair))[0], (1024, 1024)); a[..., :3] *= tint
        if kind == "PorterA": m = a[..., :3].mean(-1, keepdims=True); a[..., :3] = m * [1.30, 1.28, 1.24] + .16
        keep("T_Hair%s_P" % kind, a)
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
    if kind in ("JacketA", "JacketB"):
        oval(lathe((-.8, 0, zz(168.9)), (-.12, 0, 1), [(-1.6, 9.7), (-1.4, 10.3), (.9, 10.4), (1.5, 11.2), (2.7, 11.9), (3.9, 11.4), (5, 9.6), (5.8, 6.4), (6.2, 2), (6.25, .2)], "Hat", 28, angle=100), .86)
        loft([[(6.7 + d * math.cos(q), 7.9 * math.sin(q), zz(168.3) - .9 * math.cos(q) * (d / 7) + h) for q in (math.pi * k / 12 - math.pi / 2 for k in range(13))] for d, h in ((3, 0), (7.6, -.4), (7.8, 0), (3, .7))], "Hat", angle=50)
    if kind in ("PorterA", "PorterB"):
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
pack(MH + "/pack/eyes/materials/brown_eye.png", "T_Eye_P", (512, 512), True, (.72, .80, .84))
pack(MH + "/pack/eyebrows/eyebrow001/eyebrow001.png", "T_BrowA_P", (512, 512)); [pack(MH + "/pack/eyebrows/eyebrow%s/eyebrow%s.png" % (q, q), "T_Brow%s_P" % k, (512, 512)) for k, q in (("RobeA", "010"), ("JacketB", "009"), ("PorterB", "009"))]; pack(MH + "/pack/eyelashes/eyelashes02/eyelashes02.png", "T_Lash_P", (512, 512))
exec(open(os.path.join(HERE, "people_body.py")).read())
hands(); arms(); (sheet() if not ONLY or "sheet" in ONLY else None)
for k in PEOPLE:
    if not ONLY or k in ONLY: make(k)

if PRE:
    s = bpy.context.scene; s.render.engine = "BLENDER_EEVEE" if "BLENDER_EEVEE" in {e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items} else "BLENDER_EEVEE_NEXT"
    s.render.resolution_x, s.render.resolution_y = 1800, 1300; s.world = bpy.data.worlds.new("w"); s.world.use_nodes = True; s.world.node_tree.nodes["Background"].inputs[0].default_value = (.45, .42, .40, 1); s.world.node_tree.nodes["Background"].inputs[1].default_value = .7
    flat = dict(Hat=(.13, .085, .05), Scarf=(.34, .035, .022), Leather=(.075, .032, .016)); tone = dict(Arm=(.36, .22, .14), JacketA=(.42, .26, .175), RobeA=(.23, .125, .078), PorterA=(.36, .22, .14), Hand=(.42, .26, .175), JacketB=(.48, .32, .225), RobeB=(.15, .082, .052), PorterB=(.40, .26, .165), Rider=(.44, .28, .19))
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
