# Clothed bodies for the crowd: MakeHuman's CC0 body and garments, brought to one resting pose and weighted to eleven bones.
# Runs inside make_heads.py, after its helpers. All positions here are in Unreal cm with the ground at zero.
BONES = ["pelvis", "chest", "head", "armL", "foreL", "armR", "foreR", "thighL", "shinL", "footL", "thighR", "shinR", "footR"]
JOINTS = {}
for g, f, _ in BF:
    if g.startswith("joint-"): JOINTS.setdefault(g[6:], set()).update(f)
JOINTS = {k: sorted(v) for k, v in JOINTS.items()}
HIP, KNEE, ANKLE, HIPY, SHOULDER, ELBOW, WRIST = 87., 46., 8., 9.2, 139., 110., 87.5

def frame_of(B):
    """The same scale and place that make() gives the head, but measured from the ground."""
    ids = np.array(sorted({i for f, _ in BODY for i in f})); b = B[ids]
    E = fit(MH + "/pack/eyes/low-poly/low-poly.mhclo", B)[0].mean(0)
    front = b[(abs(b[:, 0]) < .06) & (b[:, 1] > E[1] - 1.32) & (b[:, 1] < E[1] - .6)]; chin = front[np.argmax(front @ np.array([0, -.6, .8]))]; s = 23.4 / (b[:, 1].max() - chin[1])
    level = b[abs(b[:, 1] - E[1]) < .25]; level = level[abs(level[:, 0]) < 1]; mz = (level[:, 2].max() + level[:, 2].min()) / 2
    return lambda v: np.stack([(v[:, 2] - mz) * s - .6, -v[:, 0] * s, (v[:, 1] - chin[1]) * s + 151.], 1)

def heat(V, J):
    """Skin weights from Blender's own bone heat."""
    ids = sorted({i for f, _ in BODY for i in f}); at = {i: k for k, i in enumerate(ids)}
    me = bpy.data.meshes.new("w"); me.from_pydata([P(V[i]) for i in ids], [], [[at[i] for i in f] for f, _ in BODY]); o = bpy.data.objects.new("w", me); bpy.context.collection.objects.link(o)
    a = bpy.data.objects.new("a", bpy.data.armatures.new("a")); bpy.context.collection.objects.link(a)
    for x in bpy.data.objects: x.select_set(False)
    bpy.context.view_layer.objects.active = a; a.select_set(True); bpy.ops.object.mode_set(mode="EDIT")
    seg = {"pelvis": ("pelvis", "spine-3"), "chest": ("spine-3", "neck"), "head": ("neck", "head-2")}
    for q, c in (("L", "l"), ("R", "r")):
        seg.update({"clav" + q: (c + "-clavicle", c + "-shoulder"), "arm" + q: (c + "-shoulder", c + "-elbow"), "fore" + q: (c + "-elbow", c + "-hand-3"), "thigh" + q: (c + "-upper-leg", c + "-knee"), "shin" + q: (c + "-knee", c + "-ankle"), "foot" + q: (c + "-ankle", c + "-foot-1")})
    for n, (h, t) in seg.items(): b = a.data.edit_bones.new(n); b.head = P(J[h]); b.tail = P(J[t])
    bpy.ops.object.mode_set(mode="OBJECT"); o.select_set(True); bpy.ops.object.parent_set(type="ARMATURE_AUTO")
    W = np.zeros((len(V), len(BONES))); names = [g.name for g in o.vertex_groups]
    for v in me.vertices:
        for g in v.groups: n = names[g.group]; W[ids[v.index], BONES.index("chest" if n.startswith("clav") else n)] += g.weight
    bpy.data.objects.remove(o); bpy.data.objects.remove(a)
    t = W.sum(1); print("WEIGHTS unweighted body points", int((t[ids] < .5).sum())); W[t > 0] /= t[t > 0][:, None]; return W

def turn(a, b):
    """Shortest rotation taking direction a to b, as a matrix."""
    a = a / np.linalg.norm(a); b = b / np.linalg.norm(b); v = np.cross(a, b); c = a @ b; K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]); return np.eye(3) + K + K @ K / (1 + c)

class Body:
    def __init__(s, mix):
        s.B = shape(mix); s.U = frame_of(s.B); s.V = s.U(s.B); s.J = {k: s.V[v].mean(0) for k, v in JOINTS.items()}; J = s.J; s.W = heat(s.V, J)
        s.sy = abs(J["l-shoulder"][1]) - .8
        s.move = {}; hz, cz = J["l-upper-leg"][2], J["l-shoulder"][2]; hx, cx = J["l-upper-leg"][0], J["l-shoulder"][0]; nz = J["neck"][2]
        def trunk(p):  # heights stretched so hips and shoulders land where the game bends them; the neck stays true
            q = p.copy(); q[:, 2] = np.interp(p[:, 2], [hz - 20, hz, cz, nz + 1.5, 400], [HIP - 20, HIP, SHOULDER, nz + 1.5, 400]); q[:, 0] = p[:, 0] - np.interp(p[:, 2], [hz, cz, nz + 1.5], [hx, cx, 0]); return q
        s.move.update(pelvis=trunk, chest=trunk, head=trunk)
        def bone(a, t, a2, t2):
            d = t - a; n = d / np.linalg.norm(d); M = turn(d, t2 - a2) @ (np.eye(3) + (np.linalg.norm(t2 - a2) / np.linalg.norm(d) - 1) * np.outer(n, n)); return lambda p: (p - a) @ M.T + a2
        for q, c, y in (("L", "l", -1), ("R", "r", 1)):
            A = lambda *v: np.array(v, float)
            s.move["arm" + q] = bone(J[c + "-shoulder"], J[c + "-elbow"], A(0, y * s.sy, SHOULDER), A(0, y * s.sy, ELBOW)); s.move["fore" + q] = bone(J[c + "-elbow"], J[c + "-hand"], A(0, y * s.sy, ELBOW), A(0, y * s.sy, WRIST))
            s.move["thigh" + q] = bone(J[c + "-upper-leg"], J[c + "-knee"], A(0, y * HIPY, HIP), A(0, y * HIPY, KNEE)); s.move["shin" + q] = bone(J[c + "-knee"], J[c + "-ankle"], A(0, y * HIPY, KNEE), A(0, y * HIPY, ANKLE))
            f = J[c + "-foot-1"] - J[c + "-ankle"]; yaw = -math.atan2(f[1], f[0]); R = np.array([[math.cos(yaw), -math.sin(yaw), 0], [math.sin(yaw), math.cos(yaw), 0], [0, 0, 1]]); k = ANKLE / (J[c + "-ankle"][2] - J["ground"][2])
            s.move["foot" + q] = (lambda a, R, k, y: lambda p: (p - a) * np.array([1, 1, k]) @ R.T + np.array([0, y * HIPY, ANKLE]))(J[c + "-ankle"], R, k, y)
    def rest(s, V, W): return sum(W[:, k:k + 1] * s.move[b](V) for k, b in enumerate(BONES))
    def skin(s): return s.rest(s.V, s.W), s.W
    def wear(s, name):
        """A garment from the pack, on this body in the resting pose: points, uvs, faces, weights, and the skin it hides."""
        path = glob.glob("%s/pack/clothes/%s/*.mhclo" % (MH, name))[0]; v, vt, f = fit(path, s.B); W = []; on = False; hide = set(); gone = False
        for l in open(path, encoding="utf-8", errors="ignore"):
            q = l.split()
            if not q: continue
            if q[0] == "delete_verts": gone = True; on = False; continue
            if gone:
                k = 0
                while k < len(q):
                    if k + 2 < len(q) and q[k + 1] == "-": hide.update(range(int(q[k]), int(q[k + 2]) + 1)); k += 3
                    else: hide.add(int(q[k])); k += 1
                continue
            if q[0] == "verts": on = True; continue
            if on:
                try: n = [float(x) for x in q]
                except ValueError: continue
                if len(n) == 1: W.append(s.W[int(n[0])])
                elif len(n) >= 6: W.append(sum(s.W[int(n[i])] * n[3 + i] for i in range(3)))
        W = np.clip(np.array(W[:len(v)]), 0, None); t = W.sum(1); bad = t < .2
        if bad.any():  # points hung from helper geometry take the weights of the nearest skin
            ids = np.nonzero(s.W.sum(1) > .5)[0]; pv = s.U(v)
            for i in np.nonzero(bad)[0]: W[i] = s.W[ids[np.argmin(((s.V[ids] - pv[i])**2).sum(1))]]
        W /= W.sum(1, keepdims=True); return s.rest(s.U(v), W), vt, f, W, hide

# ---------------------------------------------------------------- one sheet of cloth for everybody
# Quarters: field jacket, denim shirt and trousers, overalls, and shoes. Colours are divided by their own average; what a person wears is tinted in game.
SHEET = {"male_casualsuit05": (0, 0), "male_casualsuit01": (1, 0), "male_worksuit01": (0, 1), "shoes05": (2, 2), "shoes04": (3, 2)}
def place(name):
    x, y = SHEET[name]; return (np.array([x, y]) * (.25 if "shoes" in name else .5), .25 if "shoes" in name else .5)
def region(name, u):
    """0 takes the colour of the coat, 1 of the trousers, 3 keeps its own, None is left out. u is the middle of a face in the garment's own picture."""
    x, y = u
    if "shoes" in name: return 3
    if name == "male_casualsuit05":
        if y < .45 and x < .59: return None  # its jeans; everybody gets the better ones
        shirt = (x < .21 and .77 < y) and not (.17 < x and y > .83) or (.58 < x < .70 and y > .69) or (.83 < x and y > .44 and not (x > .84 and .76 < y)) or (.61 < x < .80 and .37 < y < .445)
        return 3 if shirt else 0
    if name == "male_casualsuit01":
        if (x < .31 and y > .69) or (x > .72 and y > .80): return None
        return 1 if .355 < x < .71 and (y > .515 or x < .70) else 0
    if name == "male_worksuit01": return 3 if .32 < x < .68 and y > .665 else 1
def sheet(n=4096):
    D = np.full((n, n, 4), .5, np.float32); N = np.zeros((n, n, 4), np.float32); N[:] = (.5, .5, 1, 1); D[..., 3] = .8
    for name in SHEET:
        o, k = place(name); m = int(n * k); d = MH + "/pack/clothes/%s/" % name; c = picture(glob.glob(d + "*diffuse*.png")[0], (m, m))[..., :3]; L = lin(c); g = (np.arange(m) + .5) / m
        ao = glob.glob(d + "*ao*.png"); nn = glob.glob(d + "*normal*.png"); X, Y = np.meshgrid(g, g); out = np.zeros((m, m, 3), np.float32)
        if "shoes" in name: out = np.clip(L, 0, .5)  # shown as they are: the material doubles it
        else:
            lum = L.mean(-1); R = np.array([[9 if (r := region(name, (x, y))) is None else r for x in g[::32]] for y in g[::32]]); R = np.kron(R, np.ones((32, 32), int))[:m, :m]
            for r in (0, 1, 3):
                s = (R == r) & (lum > .012) & (np.std(c, -1) < (.3 if r == 3 else .22))
                if not s.any(): continue
                q = np.maximum(np.median(L[s], 0), .004); v = L / q; grey = v.mean(-1, keepdims=True); flat = .72 if r == 1 else 1.  # the bleached knees calmed down
                v = grey + (v - grey) * .35; v = np.clip(v, .02, 6)**flat
                own = {"male_worksuit01": (.50, .46, .38), "male_casualsuit05": (.16, .13, .105)}.get(name, (.5, .5, .5))
                v = v * .5 if r != 3 else np.clip(grey**(.45 if name == "male_casualsuit05" else 1), .3, 1.6) * np.array(own) * .5
                out[R == r] = v[R == r]
        if ao: out = out * (.45 + .55 * picture(ao[0], (m, m))[..., :3])
        y0, x0 = int(o[1] * n), int(o[0] * n); D[y0:y0 + m, x0:x0 + m, :3] = np.clip(out, 0, 1); D[y0:y0 + m, x0:x0 + m, 3] = .55 if "shoes" in name else .86
        if nn: q = picture(nn[0], (m, m))[..., :3].copy(); q[..., 1] = 1 - q[..., 1]; N[y0:y0 + m, x0:x0 + m, :3] = q
    keep("T_Outfit_D", D); keep("T_Outfit_N", N)

def pores(n=512, m=15):
    """The skin's own grain, a patch 1.4 cm across that repeats: little plates between fine furrows, a pore where furrows meet."""
    g = np.random.default_rng(5); Y, X = (np.mgrid[0:n, 0:n] + .5) / n * m; d = np.full((3, n, n), 9.)
    for j in range(m):
        for i in range(m):
            q = g.uniform(-.42, .42, 2); dx, dy = (X - i - .5 - q[0] + m / 2) % m - m / 2, (Y - j - .5 - q[1] + m / 2) % m - m / 2; e = np.sqrt(dx**2 * 1.25 + dy**2 * .8 + .3 * dx * dy); d = np.sort(np.concatenate([d, e[None]]), 0)[:3]
    furrow = np.exp(-((d[1] - d[0]) / .10)**2); pit = np.exp(-((d[2] - d[0]) / .16)**2); h = -.45 * furrow - 1.3 * pit * (g.random((8, 8))[(Y / m * 8).astype(int), (X / m * 8).astype(int)] > .35) + .10 * (blur(g.standard_normal((n, n)), 2) * 7); h = blur(h, 1.1)
    px, py = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 3.4, (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 3.4; q = 1 / np.sqrt(1 + px * px + py * py); keep("T_Pores_N", np.dstack([-px * q * .5 + .5, py * q * .5 + .5, q * .5 + .5, np.ones((n, n))]))

def arms(n=1024):
    """Bare arms: the same photograph as the hands, evened out the same way."""
    global ARM_UV
    B = shape(mid("caucasian", "male", .2)); J = {k: B[v].mean(0) for k, v in JOINTS.items()}; e = J["l-shoulder"]; F = [u for f, u in BODY if all(B[i][0] > e[0] + .6 and B[i][1] < 6 and B[i][1] > J["l-hand"][1] - .4 for i in f) or all(-B[i][0] > e[0] + .6 and B[i][1] < 6 and B[i][1] > J["l-hand"][1] - .4 for i in f)]
    uv = BT[np.array(sorted({i for u in F for i in u}))]; lo, hi = uv.min(0) - .004, uv.max(0) + .004; print("ARM uv", lo, hi); ARM_UV = lambda q: (np.array(q) - lo) / (hi - lo)
    full = picture(glob.glob(MH + "/pack/skins/middleage_caucasian_male/*_diffuse*.png")[0]); H = full.shape[0]; g = (np.arange(n) + .5) / n
    ph = lin(full[np.clip(((lo[1] + g * (hi - lo)[1]) * H).astype(int), 0, H - 1)][:, np.clip(((lo[0] + g * (hi - lo)[0]) * H).astype(int), 0, H - 1), :3]);
    pores()
    keep("T_Skin_Arm_D", np.dstack([ph / ARM[0] * .5, np.full((n, n), .55)]))
    l = ph.mean(-1); bump = np.clip(blur(l, .7) - blur(l, 4), -.05, .05) * 3; dx, dy = np.gradient(bump, axis=1), np.gradient(bump, axis=0); nz = 1 / np.sqrt(1 + dx * dx + dy * dy); keep("T_Skin_Arm_N", np.dstack([-dx * nz * .5 + .5, dy * nz * .5 + .5, nz * .5 + .5, np.ones((n, n))]))

# ---------------------------------------------------------------- putting a person together
def bind(o, W, reg):
    """Weights as vertex groups, so they survive joining and thinning; the colour region as a UV layer. reg is one number, or one per face."""
    gs = {k: o.vertex_groups.new(name=b) for k, b in enumerate(BONES)}
    for i, w in enumerate(W):
        for k in np.nonzero(w > .01)[0]: gs[k].add([i], float(w[k]), "REPLACE")
    lay = o.data.uv_layers.new(name="R").data
    for p in o.data.polygons:
        for li in p.loop_indices: lay[li].uv = (reg if np.isscalar(reg) else reg[p.index], 0)
def only(**w):
    a = np.zeros(len(BONES))
    for k, v in w.items(): a[BONES.index(k)] = v
    return a
def dress(body, name, drop=None):
    v, vt, f, W, hide = body.wear(name); o, k = place(name); F = []; R = []
    for _, a, u in f:
        r = region(name, vt[u].mean(0))
        if r is None or (drop is not None and r in drop): continue
        F.append((a, u)); R.append(r)
    used = sorted({i for a, _ in F for i in a}); ob = mesh(v, [a for a, _ in F], [[vt[i] * k + o for i in u] for _, u in F], "Outfit"); bind(ob, W[used], R); return ob, hide
def solid_tree(obs):
    """What the clothes look like to a ray, without the sleeves."""
    vs, fs = [], []
    for o in obs:
        b = len(vs); limb = {g.index for g in o.vertex_groups if g.name[:3] in ("arm", "for")}; arm = {v.index for v in o.data.vertices if sum(g.weight for g in v.groups if g.group in limb) > .4}; vs += [Vector((v.co.x * 100, -v.co.y * 100, v.co.z * 100)) for v in o.data.vertices]; fs += [[b + i for i in p.vertices] for p in o.data.polygons if not any(i in arm for i in p.vertices)]
    return BVHTree.FromPolygons(vs, fs)
def around(tree, z, off, n=40, cx=-2.):
    """A ring of points standing off the clothes at one height."""
    R = []
    for k in range(n):
        d = Vector((math.cos(2 * math.pi * k / n), math.sin(2 * math.pi * k / n), 0)); h = tree.ray_cast(Vector((cx, 0, z)) + d * 24, -d)[0]; R.append((h - Vector((cx, 0, z))).length if h else 14.)
    R = np.array(R)
    for _ in range(3): R = np.maximum(R, (np.roll(R, 1) + np.roll(R, -1)) / 2)
    return [Vector((cx + (R[k] + off) * math.cos(2 * math.pi * k / n), (R[k] + off) * math.sin(2 * math.pi * k / n), z)) for k in range(n)]
def hang(body, tree, hem, flare, frames=45, n=150, seed=1):
    """A long skirt: cut full, gathered at the waist and left to fall under its own weight."""
    top = 104.; rows = int((top - hem) / 1.7); rng = np.random.default_rng(seed); ring = around(tree, top, .5, n); ph = rng.random(6) * 6.28; P0 = []
    for i in range(rows + 1):
        t = i / rows; row = []
        for k, p in enumerate(ring):
            a = 2 * math.pi * k / n; c = Vector((-2, 0, 0)); d = Vector((math.cos(a), math.sin(a) * 1.04, 0)); r0 = (Vector((p.x, p.y, 0)) - c).length; r = r0 + (flare - r0) * min(1, t * 1.15)
            r += t**.6 * (1.7 * math.sin(a * 12 + ph[0]) + .8 * math.sin(a * 19 + ph[1] + 2 * t) + 1.3 * math.sin(a * 7 + ph[2])); q = c + d * r; row.append((q.x, q.y, top - (top - hem) * t))
        P0.append(row)
    me = bpy.data.meshes.new("k"); me.from_pydata([P(p) for r in P0 for p in r], [], [[i * n + k, i * n + (k + 1) % n, (i + 1) * n + (k + 1) % n, (i + 1) * n + k] for i in range(rows) for k in range(n)])
    o = bpy.data.objects.new("k", me); bpy.context.collection.objects.link(o); pin = o.vertex_groups.new(name="pin"); pin.add(list(range(2 * n)), 1, "REPLACE")
    v, _ = body.skin(); F = [f for f, _ in BODY]; used = sorted({i for f in F for i in f}); at = {i: k for k, i in enumerate(used)}
    cm = bpy.data.meshes.new("c"); cm.from_pydata([P((v[i] - (-2, 0, 0)) * (1.05, 1.03, 1) + (-2, 0, 0)) for i in used], [], [[at[i] for i in f] for f in F]); co = bpy.data.objects.new("c", cm); bpy.context.collection.objects.link(co)
    co.modifiers.new("c", "COLLISION"); co.collision.thickness_outer = .008; co.collision.cloth_friction = 8
    c = o.modifiers.new("cloth", "CLOTH"); s = c.settings; s.quality = 6; s.mass = .35; s.tension_stiffness = s.compression_stiffness = 18; s.bending_stiffness = .6; s.air_damping = 3; s.vertex_group_mass = "pin"; c.collision_settings.distance_min = .006; c.point_cache.frame_end = frames
    sc = bpy.context.scene
    for fr in range(1, frames + 1): sc.frame_set(fr)
    apply(o); bpy.data.objects.remove(co); o.vertex_groups.clear(); sc.frame_set(1); print("SKIRT", len(o.data.vertices), [round(max(v.co[k] for v in o.data.vertices) - min(v.co[k] for v in o.data.vertices), 2) for k in range(3)])
    o.data.materials.append(mat("Main")); o["smooth"] = 180; W = []
    for q in o.data.vertices:
        y = -q.co.y * 100; low = ss(HIP + 6, KNEE + 4, -np.array(-q.co.z * 100)) if False else float(np.clip((HIP + 6 - q.co.z * 100) / 44, 0, 1)); side = float(np.clip(.5 + y / 16, 0, 1)); k = .58 * low
        W.append(only(pelvis=1 - k, thighL=k * (1 - side), thighR=k * side))
    lay = o.data.uv_layers.new(name="UV").data
    for p in o.data.polygons:
        i, k = divmod(p.index, n)
        for li, (a, b) in zip(p.loop_indices, ((k, i), (k + 1, i), (k + 1, i + 1), (k, i + 1))): lay[li].uv = (a / n * 2.4, -b * .017)
    o["photo"] = 1; bind(o, np.array(W), 0); parts.append(o); return o

WEAR = {  # upper garment, trousers, shoes, skirt (hem, flare, seed)
    "JacketA": ("male_casualsuit05", "male_casualsuit01", "shoes05", None), "JacketB": ("male_casualsuit05", "male_casualsuit01", "shoes05", None),
    "PorterA": ("male_worksuit01", None, "shoes05", None), "PorterB": ("male_casualsuit01", "", "shoes05", None),
    "RobeA": ("male_casualsuit01", "none", "shoes04", (17., 36., 3)), "RobeB": ("male_casualsuit01", "", "shoes04", (40., 31., 8))}
WEAR.update(Nell=WEAR["PorterB"], Tomas=WEAR["PorterA"], Kestrel=WEAR["JacketB"], Eli=WEAR["JacketA"])
def person(kind, body):
    """The head pieces are waiting in parts, measured from the neck. Adds the rest and sends it all off as one model."""
    global parts
    head = parts; parts = []; from mathutils.kdtree import KDTree
    sv, sw = body.skin(); ids = [i for i in range(len(sv)) if sw[i].sum() > .5 and sv[i][2] > 128]; kd = KDTree(len(ids)); [kd.insert(Vector(sv[i]), i) for i in ids]; kd.balance()
    for o in head:
        apply(o); W = []
        for v in o.data.vertices:
            v.co.z += NECK / 100; p = Vector((v.co.x * 100, -v.co.y * 100, v.co.z * 100)); w = only(head=1)
            if p.z < 153:
                near = kd.find_n(p, 3); w = sum(sw[i] for _, i, _ in near) / len(near); t = float(np.clip((p.z - 148) / 5, 0, 1)); w = w * (1 - t) + only(head=1) * t
            W.append(w)
        n = o.data.materials[0].name; bind(o, W, 2 if n.startswith("Skin_") else 1 if n == "Scarf" else 3)
    top, legs, shoes, skirt = WEAR[kind]; worn = []; hide = set()
    for name, drop in ((top, (1,) if legs == "none" else None), (legs, (0,)), (shoes, None)):
        if not name or name == "none": continue
        o, h = dress(body, name, drop); worn.append(o); hide |= h
    parts = worn[:]; tree = solid_tree(worn)
    def ring(z, off, high, m, reg, w):
        o = loft([[p + Vector((0, 0, d)) for p in around(tree, z, off + k)] for d, k in ((-high, -.3), (-high * .8, .25), (high * .8, .25), (high, -.3))], m, cap=False, angle=60); bind_flat(o, w, reg)
    def bind_flat(o, w, reg): apply(o); bind(o, [w] * len(o.data.vertices), reg)
    if skirt:
        o = hang(body, tree, skirt[0], skirt[1], seed=skirt[2]); d = o.modifiers.new("d", "DECIMATE"); d.ratio = 5200 / (len(o.data.polygons) * 2); worn.append(o); tree = solid_tree(worn[:1])
        ring(104.5, 1.2, 2.2, "Scarf", 1, only(pelvis=.6, chest=.4))
    if kind == "RobeA":  # the end of the head cloth, wound round the neck and over the collar
        skin = BVHTree.FromPolygons([Vector(q) for q in sv], [f for f, _ in BODY if all(124 < sv[i][2] < 160 and sw[i][3] + sw[i][5] < .3 for i in f)]); rows = []
        RR = np.zeros((17, 60))
        for k in range(17):
            z = 153.5 - k * 1.05; a, b = around(skin, z, 0, 60, -3.), around(tree, z, 0, 60, -3.)
            for n in range(60):
                ra = math.hypot(a[n].x + 3, a[n].y); rb = math.hypot(b[n].x + 3, b[n].y); RR[k, n] = min(max(ra if ra < 13.9 or z < 143 else 7, rb if abs(rb - 14) > .01 else 0), 7.2 + k * .68)
        for _ in range(8): RR = (np.roll(RR, 1, 1) + 2 * RR + np.roll(RR, -1, 1)) / 4
        for _ in range(3): Q = np.pad(RR, ((1, 1), (0, 0)), mode="edge"); RR = (Q[:-2] + 2 * RR + Q[2:]) / 4
        for k in range(17):
            row = []
            for n in range(60):  # soft folds, and lying on the shoulders instead of cutting through them
                g = 2 * math.pi * n / 60; rr = RR[k, n] + 1.8 + .1 * k + .75 * abs(math.sin(k * .62 + 1.1 * math.sin(g + .6))) * min(1, k / 3) + .25 * math.sin(3 * g + k * .5); q = Vector((-3 + rr * math.cos(g), rr * math.sin(g), 153.5 - k * 1.05 - (1.6 * math.cos(g) + .8) * k / 16))
                h = tree.ray_cast(Vector((q.x, q.y, 160)), Vector((0, 0, -1)))[0]
                if h and k > 3: q.z = max(q.z, h.z + 1.1)
                row.append(q)
            rows.append(row)
        rows.append([Vector((-3 + (q.x + 3) * .97, q.y * .97, q.z - 1.6)) for q in rows[-1]]); bind_flat(loft(rows, "Scarf", cap=False, angle=180), only(chest=.75, head=.25), 1)
    if "Porter" in kind:  # a bale and a rolled blanket, strapped on
        back = min((tree.ray_cast(Vector((-60, y, z)), Vector((1, 0, 0)))[0] or Vector((-14, 0, 0))).x for y in (-6, 0, 6) for z in (112, 120, 128)); C = only(chest=1)
        for o in (box((back - 8, 0, 116), (15, 33, 32), "Canvas", 4.5, (0, 4, 0), .9, 4), lathe((back - 7.5, -20, 137), (0, 1, 0), [(0, 1), (0, 6.5), (1.2, 7.8), (20, 8.1), (38.8, 7.8), (40, 6.5), (40, 1)], "Canvas", 20)): bind_flat(o, C, 3)
        for s in (-1, 1):
            bind_flat(loft([[(back - 8 + 8.6 * a, 9 * s + w, 116 + 17.6 * b) for a, b in ((-1, -1), (-1.03, 0), (-1, .97), (0, 1.02), (1, .97), (1.02, 0), (1, -1), (0, -1.02))] for w in (-1.5, 1.5)], "Leather", cap=False, angle=50), C, 3)
            path = []
            for a in range(0, 181, 15):  # over the shoulder, from the bale round to under the arm
                q = math.radians(a); d = Vector((-math.cos(q), 0, math.sin(q))); org = Vector((-2, (11 - 2.5 * math.sin(q)) * s, 124)); h = tree.ray_cast(org + d * 45, -d)[0]; path.append((h or org + d * 12) + d * 1.)
            for z in (117, 110): h = tree.ray_cast(Vector((40, 13 * s, z)), Vector((-1, 0, 0)))[0]; path.append((h or Vector((10, 13 * s, z))) + Vector((.9, 0, 0)))
            path.append(Vector((back + 4, 12.5 * s, 104)))
            bind_flat(loft([[p + Vector((0, y, 0)) + n * e for y, e in ((-1.7, -.2), (-1.6, .35), (1.6, .35), (1.7, -.2))] for p, n in zip(path, [((Vector((p.x + 2, 0, p.z - 124)).normalized()) if (p.x or p.z) else Vector((1, 0, 0))) for p in path])], "Leather", cap=False, angle=50), C, 3)
    # skin that shows between sleeve and glove line, and the hands
    if kind in ("PorterA", "Tomas"):
        F = [(f, u) for f, u in BODY if not all(i in hide for i in f) and all(sv[i][2] < 140 and sw[i][3] + sw[i][4] + sw[i][5] + sw[i][6] > .5 and sv[i][2] > WRIST - .5 for i in f)]
        used = sorted({i for f, _ in F for i in f}); o = mesh(sv, [f for f, _ in F], [[ARM_UV(BT[i]) for i in u] for _, u in F], "Skin_Arm"); bind(o, sw[used], 2); flip_out(o); d = o.modifiers.new("d", "DECIMATE"); d.ratio = .45
    for s, n, b in ((-1, "SM_HandL", "foreL"), (1, "SM_HandR", "foreR")):
        src = next(k for k in keepers if k.name.startswith(n)); o = bpy.data.objects.new("h", src.data.copy()); bpy.context.collection.objects.link(o); o["smooth"] = 180; o["photo"] = 1; o.data.uv_layers[0].name = "UV"
        for v in o.data.vertices: v.co += P((0, s * body.sy, WRIST))
        bind(o, [only(**{b: 1})] * len(o.data.vertices), 2); parts.append(o)
    for o in worn:
        if "Outfit" in o.data.materials[0].name and len(o.data.polygons) > 2200: d = o.modifiers.new("d", "DECIMATE"); d.ratio = 5200 / (2 * len(o.data.polygons))
    # Shoulders fall instead of standing up. Every layer in a column comes down by the same amount, so none shows through another.
    CAP = lambda y: float(np.interp(y, [8, 14, 18, 20.5, 22.5, 24.5, 30], [150, 144, 139.5, 136.3, 133, 131, 130])); vs, fs = [], []
    for o in worn[:1]: vs = [Vector((v.co.x * 100, -v.co.y * 100, v.co.z * 100)) for v in o.data.vertices]; fs = [list(q.vertices) for q in o.data.polygons]
    outer = BVHTree.FromPolygons(vs, fs); xs, ys = np.arange(-24, 20, 1.), np.arange(-34, 35, 1.); H = np.zeros((len(xs), len(ys)))
    for a, x in enumerate(xs):
        for b, y in enumerate(ys):
            h = outer.ray_cast(Vector((x, y, 200)), Vector((0, 0, -1)))[0]; H[a, b] = .85 * max(0, h.z - CAP(abs(y))) if h and h.z > 125 else 0
    for _ in range(4): Q = np.pad(H, 1, mode="edge"); H = np.maximum(H * .6, (Q[:-2, 1:-1] + Q[2:, 1:-1] + Q[1:-1, :-2] + Q[1:-1, 2:] + 4 * H) / 8)
    for o in parts + [h for h in head if h.data.materials[0].name.startswith("Skin_") or h.data.materials[0].name == "Scarf"]:
        apply(o); own = o in head
        for v in o.data.vertices:
            x, y, z = v.co.x * 100, -v.co.y * 100, v.co.z * 100
            if own and z > 150: continue
            a = float(np.clip(x + 24, 0, len(xs) - 1.01)); b = float(np.clip(y + 34, 0, len(ys) - 1.01)); i, j = int(a), int(b); a -= i; b -= j
            d = (H[i, j] * (1 - a) + H[i + 1, j] * a) * (1 - b) + (H[i, j + 1] * (1 - a) + H[i + 1, j + 1] * a) * b; v.co.z -= .01 * d * float(np.clip((z - 112) / 22, 0, 1))
    parts = head + parts; ship("SM_Person" + kind, far=0 if kind in HERO else 2900, drop=("Lash", "Strand", "shell1", "shell2", "shell3")); print("BUILT", kind, "shoulder", round(body.sy, 1))
# ---------------------------------------------------------------- the rider, sat on each bike
SEATS = {  # hip, how far the hips and the chest lean, wrist, ankle and which way knee and elbow point; from the rider's own pivot
    "SM_RiderBody": dict(hip=(-3, 0, 3), hips=4, chest=13, wrist=(47, 34, 26), ankle=(20, 21, -48), knee=(1, .5, .7), elbow=(-.35, .8, -.6), foot=8),
    "SM_SportRiderBody": dict(hip=(-9, 0, 9), hips=26, chest=56, wrist=(69.5, 26.5, 7), ankle=(-5, 19.5, -42), knee=(1, .42, .45), elbow=(-.3, .8, -.35), foot=-6)}
def riders(mix):
    global parts
    body = Body(mix); RY = lambda d: np.array([[math.cos(math.radians(d)), 0, math.sin(math.radians(d))], [0, 1, 0], [-math.sin(math.radians(d)), 0, math.cos(math.radians(d))]]); A = lambda *v: np.array(v, float)
    def two(a, b, l1, l2, pole):  # the middle joint of a limb from a to b
        d = b - a; L = min(np.linalg.norm(d), l1 + l2 - .3); u = d / np.linalg.norm(d); p = pole - u * (pole @ u); p /= np.linalg.norm(p); c = (l1 * l1 + L * L - l2 * l2) / (2 * l1 * L); return a + u * l1 * c + p * l1 * math.sqrt(max(0, 1 - c * c)), a + u * L
    for name, q in SEATS.items():
        parts = []; pel = A(*q["hip"]); Rp, Rc = RY(q["hips"]), RY(q["chest"]); Rm = RY((q["hips"] + q["chest"]) / 2); waist = A(0, 0, 100); w1 = pel + Rp @ (waist - A(0, 0, HIP)); T = {"pelvis": (Rp, A(0, 0, HIP), pel), "chest": (Rc, waist, w1)}
        T["head"] = (RY(q["chest"] * .4), A(0, 0, 146), w1 + Rc @ (A(0, 0, 146) - waist))
        for s, k in ((-1, "L"), (1, "R")):
            m = A(1, s, 1); H = pel + Rp @ A(0, s * HIPY, 0); K, N = two(H, A(*q["ankle"]) * m, HIP - KNEE, KNEE - ANKLE, A(*q["knee"]) * m); dn = A(0, 0, -1)
            T["thigh" + k] = (turn(dn, K - H), A(0, s * HIPY, HIP), H); T["shin" + k] = (turn(dn, N - K), A(0, s * HIPY, KNEE), K); T["foot" + k] = (RY(q["foot"]), A(0, s * HIPY, ANKLE), N)
            S = w1 + Rc @ (A(0, s * body.sy, SHOULDER) - waist); El, Wr = two(S, A(*q["wrist"]) * m, SHOULDER - ELBOW, ELBOW - WRIST, A(*q["elbow"]) * m)
            tw = turn(Rc @ dn, El - S) @ Rc; T["arm" + k] = (tw, A(0, s * body.sy, SHOULDER), S); T["fore" + k] = (turn(El - S, Wr - El) @ tw, A(0, s * body.sy, ELBOW), El); print("SEAT", name, k, "reach", round(float(np.linalg.norm(A(*q["wrist"]) * m - Wr)), 1), "knee", K.round(), "elbow", El.round())
        for g, drop, slot in (("male_casualsuit05", (1,), "RiderCoat"), ("male_casualsuit01", (0,), "RiderJeans"), ("shoes04", None, "RiderBoots")):
            o, _ = dress(body, g, drop); o.data.materials[0] = mat(slot); names = [x.name for x in o.vertex_groups]; X = np.array([(v.co.x * 100, -v.co.y * 100, v.co.z * 100) for v in o.data.vertices]); W = np.zeros((len(X), len(BONES)))
            for v in o.data.vertices:
                for e in v.groups: W[v.index, BONES.index(names[e.group])] = e.weight
            W /= W.sum(1, keepdims=True)
            Y = sum(W[:, k:k + 1] * ((X - T[b][1]) @ T[b][0].T + T[b][2]) for k, b in enumerate(BONES))
            if slot == "RiderCoat":  # the skirts of the jacket lie over the thighs instead of following one leg
                low = np.clip((99 - X[:, 2]) / 10, 0, 1)[:, None] * (W[:, [BONES.index(b) for b in ("armL", "foreL", "armR", "foreR")]].sum(1) < .2)[:, None]; back = np.clip((2 - X[:, 0]) / 8, 0, 1)[:, None]; hem = (X - A(0, 0, HIP)) @ RY(q["hips"] - 6).T + pel; Y = Y * (1 - low * back) + hem * low * back
            for v, y in zip(o.data.vertices, Y): v.co = P(y)
            for l in o.data.uv_layers["R"].data: l.uv = (3, 0)
            parts.append(o)
        ship(name)
def flip_out(o):
    bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(o.data); bm.free()
def bake_bones(o):
    """Bones and weights into spare UV channels: (first, second), (third, colour region), (weight of first, of second)."""
    me = o.data; names = [g.name for g in o.vertex_groups]; reg = me.uv_layers.get("R"); r = [d.uv[0] for d in reg.data]; me.uv_layers.remove(reg); B = []
    face = [[tuple(d.uv) for d in me.uv_layers["F%d" % k].data] if "F%d" % k in me.uv_layers else None for k in range(4)]
    for k in range(4):
        if "F%d" % k in me.uv_layers: me.uv_layers.remove(me.uv_layers["F%d" % k])
    for v in me.vertices:
        w = sorted(((g.weight, BONES.index(names[g.group])) for g in v.groups if names[g.group] in BONES), reverse=True)[:3] or [(1, 1)]; t = sum(q for q, _ in w); w = [(q / t, b) for q, b in w] + [(0, 0)] * (3 - len(w)); B.append(w)
    L = [me.uv_layers.new(name="B%d" % k) for k in range(3)]; L = [me.uv_layers["B%d" % k].data for k in range(3)]
    for l in me.loops:
        (w0, b0), (w1, b1), (_, b2) = B[l.vertex_index]; L[0][l.index].uv = (b0, 1 - b1); L[1][l.index].uv = (b2, 1 - round(r[l.index])); L[2][l.index].uv = (w0, 1 - w1)  # the importer turns V over
    if any(face) and not o.name.endswith(("Far", "Tiny")):  # how the face moves, in the last four channels
        for k in range(4): me.uv_layers.new(name="F%d" % k)
        for k in range(4):
            d = me.uv_layers["F%d" % k].data
            for i, q in enumerate(face[k]): d[i].uv = (q[0], 1 - q[1])
