# Imports Tools/art into /Game/StormRun and builds the two materials that use it. Safe to run again.
import unreal, os, glob
ART = "C:/UnrealProjects/Gamee/Tools/art"
T, M, MA = "/Game/StormRun/Textures", "/Game/StormRun/Meshes", "/Game/StormRun/Materials"
EAL, MEL, tools = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()

def task(f, dest, options=None):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f, destination_path=dest, automated=True, replace_existing=True, save=False).items(): t.set_editor_property(k, v)
    if options: t.set_editor_property("options", options)
    return t
tex = sorted(glob.glob(ART + "/tex/*.png")); tools.import_asset_tasks([task(f, T) for f in tex])
for f in tex:
    n = os.path.basename(f)[:-4]; a = EAL.load_asset(T + "/" + n)
    a.set_editor_property("srgb", False)
    a.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if n.endswith("_N") else unreal.TextureCompressionSettings.TC_DEFAULT)
    EAL.save_asset(T + "/" + n, False)
def fbx():
    o = unreal.FbxImportUI(); o.import_mesh = True; o.import_materials = False; o.import_textures = False; o.import_as_skeletal = False
    o.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH; d = o.static_mesh_import_data
    d.combine_meshes = True; d.auto_generate_collision = False; d.generate_lightmap_u_vs = False; d.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    return o
models = sorted(glob.glob(ART + "/fbx/*.fbx")); tools.import_asset_tasks([task(f, M, fbx()) for f in models])
STREET = {"SM_Window", "SM_Shop", "SM_Balcony", "SM_AirCon", "SM_Barrel", "SM_Crate", "SM_Stall", "SM_WaterTank", "SM_Truck", "SM_TruckWheel", "SM_LampPost", "SM_Sign"}
for f in models:
    n = os.path.basename(f)[:-4]; a = EAL.load_asset(M + "/" + n)
    if n in STREET:
        ns = a.get_editor_property("nanite_settings"); ns.enabled = True; a.set_editor_property("nanite_settings", ns)
    b = a.get_bounding_box(); c = lambda v: "(%.0f %.0f %.0f)" % (v.x, v.y, v.z)
    unreal.log("ART %s %s..%s slots=%s" % (n, c(b.min), c(b.max), [str(s.material_slot_name) for s in a.static_materials]))
    EAL.save_asset(M + "/" + n, False)

def material(name, world, kind=""):
    p = MA + "/" + name
    if EAL.does_asset_exist(p): EAL.delete_asset(p)
    m = tools.create_asset(name, MA, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_instanced_static_meshes", True); m.set_editor_property("used_with_nanite", True)
    X = unreal
    def node(c, x, y, **k):
        e = MEL.create_material_expression(m, c, x, y)
        for a, v in k.items(): e.set_editor_property(a, v)
        return e
    def scalar(n, v, y): return node(X.MaterialExpressionScalarParameter, -1200, y, parameter_name=n, default_value=v)
    def link(a, b, pin, out=""):
        assert MEL.connect_material_expressions(a, out, b, pin), (name, pin)
    def mul(a, b, x, y, oa="", ob=""):
        e = node(X.MaterialExpressionMultiply, x, y); link(a, e, "A", oa); link(b, e, "B", ob); return e
    color = node(X.MaterialExpressionVectorParameter, -1200, 0, parameter_name="Color", default_value=X.LinearColor(.3, .3, .3, 1))
    if kind == "person":  # clothes, trousers and skin colours come with each person
        d = [node(X.MaterialExpressionPerInstanceCustomData3Vector, -1900, 200 * k, data_index=3 * k, const_default_value=X.LinearColor(.2, .12, .07, 1)) for k in range(3)]
        which = scalar("Which", 0., -300)
        def pick(p, q, alpha, x): e = node(X.MaterialExpressionLinearInterpolate, x, -200); link(p, e, "A"); link(q, e, "B"); link(alpha, e, "Alpha"); return e
        first = node(X.MaterialExpressionSaturate, -1600, -300); link(which, first, "")
        less = node(X.MaterialExpressionSubtract, -1700, -400, const_b=1.); link(which, less, "A"); second = node(X.MaterialExpressionSaturate, -1550, -400); link(less, second, "")
        color = mul(color, pick(pick(d[0], d[1], first, -1500), d[2], second, -1300), -1150, -100)  # Color tints the person's own colour
    tile = scalar("Tile", 400. if world else 1., 200); D0, N0 = EAL.load_asset(T + "/T_Plaster_D"), EAL.load_asset(T + "/T_Plaster_N")
    normal = node(X.MaterialExpressionVertexNormalWS, -1200, 900)
    if world:
        pos = node(X.MaterialExpressionWorldPosition, -1500, 500)
        def tri(tname, default, sampler, code, ot, y):
            o = node(X.MaterialExpressionTextureObjectParameter, -1200, y, parameter_name=tname, texture=default, sampler_type=sampler)
            c = node(X.MaterialExpressionCustom, -800, y, code=code, output_type=ot)
            ins = []
            for n in ("Tex", "P", "N", "T"): i = X.CustomInput(); i.set_editor_property("input_name", n); ins.append(i)
            c.set_editor_property("inputs", ins); link(o, c, "Tex"); link(pos, c, "P"); link(normal, c, "N"); link(tile, c, "T"); return c
        head = "float3 q=P/T; float3 w=pow(abs(N),6); w/=(w.x+w.y+w.z);\n"
        s = lambda uv: "Texture2DSample(Tex,TexSampler,%s)" % uv
        uv = ("float2(q.y,-q.z)", "float2(q.x,-q.z)", "q.xy")
        d = tri("TexD", D0, X.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, head + "return %s*w.x+%s*w.y+%s*w.z;" % tuple(map(s, uv)), X.CustomMaterialOutputType.CMOT_FLOAT4, 300)
        n = tri("TexN", N0, X.MaterialSamplerType.SAMPLERTYPE_NORMAL, head + "float2 a=%s.xy*2-1,b=%s.xy*2-1,c=%s.xy*2-1;\nreturn normalize(N+w.x*float3(0,a.x,-a.y)+w.y*float3(b.x,0,-b.y)+w.z*float3(c.x,c.y,0));" % tuple(map(s, uv)), X.CustomMaterialOutputType.CMOT_FLOAT3, 600)
        m.set_editor_property("tangent_space_normal", False)
        rgb = node(X.MaterialExpressionComponentMask, -600, 300, r=True, g=True, b=True, a=False); link(d, rgb, "")
        al = node(X.MaterialExpressionComponentMask, -600, 420, r=False, g=False, b=False, a=True); link(d, al, "")
        pins = ("", "")
    else:
        uvw = mul(node(X.MaterialExpressionTextureCoordinate, -1500, 300), tile, -1000, 300)
        rgb = al = node(X.MaterialExpressionTextureSampleParameter2D, -800, 300, parameter_name="TexD", texture=D0, sampler_type=X.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR); link(uvw, rgb, "UVs")
        n = node(X.MaterialExpressionTextureSampleParameter2D, -800, 600, parameter_name="TexN", texture=N0, sampler_type=X.MaterialSamplerType.SAMPLERTYPE_NORMAL); link(uvw, n, "UVs")
        pins = ("RGB", "A")
    rnd = node(X.MaterialExpressionPerInstanceRandom, -1200, 100); vary = node(X.MaterialExpressionLinearInterpolate, -1000, 100, const_a=2. if kind else 1.45, const_b=2. if kind else 2.5); link(rnd, vary, "Alpha")
    base = mul(mul(color, vary, -700, 0), rgb, -450, 100, ob=pins[0])
    up = node(X.MaterialExpressionComponentMask, -1000, 900, r=False, g=False, b=True, a=False); link(normal, up, "")
    sat = node(X.MaterialExpressionSaturate, -800, 900); link(mul(up, scalar("Dust", 0., 1000), -900, 950), sat, "")
    dusty = node(X.MaterialExpressionLinearInterpolate, -200, 100); link(base, dusty, "A"); link(node(X.MaterialExpressionConstant3Vector, -500, 800, constant=X.LinearColor(.30, .185, .105, 1)), dusty, "B"); link(sat, dusty, "Alpha")
    MEL.connect_material_property(dusty, "", X.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(mul(al, scalar("Rough", 1., 400), -300, 400, oa=pins[1]), "", X.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(scalar("Metallic", 0., 500), "", X.MaterialProperty.MP_METALLIC)
    glow = mul(color, scalar("Emissive", 0., 700), -300, 700)
    if kind == "lamp": glow = mul(glow, node(X.MaterialExpressionPerInstanceCustomData, -500, 850, data_index=0, const_default_value=0.), -150, 750)
    MEL.connect_material_property(glow, "", X.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(n, "", X.MaterialProperty.MP_NORMAL)
    MEL.recompile_material(m); EAL.save_asset(p, False)
material("M_Surface", True); material("M_Part", False); material("M_Person", False, "person"); material("M_Lamp", False, "lamp")
def beam():
    p = MA + "/M_Beam"; X = unreal
    if EAL.does_asset_exist(p): EAL.delete_asset(p)
    m = tools.create_asset("M_Beam", MA, X.Material, X.MaterialFactoryNew())
    for k, v in dict(blend_mode=X.BlendMode.BLEND_ADDITIVE, shading_model=X.MaterialShadingModel.MSM_UNLIT, two_sided=True).items(): m.set_editor_property(k, v)
    n = lambda c, x, y: MEL.create_material_expression(m, c, x, y)
    uv = n(X.MaterialExpressionTextureCoordinate, -900, 0); s = n(X.MaterialExpressionScalarParameter, -900, 300); s.set_editor_property("parameter_name", "Strength")
    nw = n(X.MaterialExpressionPixelNormalWS, -900, 450); cv = n(X.MaterialExpressionCameraVectorWS, -900, 600)
    c = n(X.MaterialExpressionCustom, -500, 100); c.set_editor_property("output_type", X.CustomMaterialOutputType.CMOT_FLOAT3)
    c.set_editor_property("code", "float t=saturate(1-UV.x); float e=abs(dot(N,V)); return float3(1,.66,.32)*S*t*t*e*e*(.35+.65*t);")
    ins = []
    for k in ("UV", "S", "N", "V"): i = X.CustomInput(); i.set_editor_property("input_name", k); ins.append(i)
    c.set_editor_property("inputs", ins)
    for e, k in ((uv, "UV"), (s, "S"), (nw, "N"), (cv, "V")): assert MEL.connect_material_expressions(e, "", c, k)
    MEL.connect_material_property(c, "", X.MaterialProperty.MP_EMISSIVE_COLOR); MEL.recompile_material(m); EAL.save_asset(p, False)
beam()
for old in ("SM_PersonBody", "SM_PersonLeg"):  # replaced by the jointed people
    if EAL.does_asset_exist(M + "/" + old): EAL.delete_asset(M + "/" + old)
unreal.log("ART done")
