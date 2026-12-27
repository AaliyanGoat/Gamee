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
# Set STORM_SINCE to a number of minutes to bring in only the files changed since then.
import time; SINCE = float(os.environ.get("STORM_SINCE", "0")) * 60; fresh = lambda F: [f for f in F if not SINCE or time.time() - os.path.getmtime(f) < SINCE]
tex = fresh(sorted(glob.glob(ART + "/tex/*.png"))); tools.import_asset_tasks([task(f, T) for f in tex])
for f in tex:
    n = os.path.basename(f)[:-4]; a = EAL.load_asset(T + "/" + n)
    photo = n.endswith("_P")  # photographs with cut-out alpha: hair, brows, eyes
    a.set_editor_property("srgb", photo)
    if photo: a.set_editor_property("do_scale_mips_for_alpha_coverage", True); a.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0, 0, 0, .4))
    a.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if n.endswith("_N") else unreal.TextureCompressionSettings.TC_DEFAULT)
    if n.startswith(("T_Skin", "T_Eye", "T_Hair", "T_Strand", "T_Brow", "T_Outfit", "T_Plaster", "T_Brick", "T_Street", "T_Paving", "T_Concrete", "T_WetFloor", "T_Metal", "T_Wood", "T_Water")): a.set_editor_property("never_stream", True)  # close-ups open on a cut, and the sizes the game guesses for bent people and world-mapped walls are too small. About 300 MB in all
    EAL.save_asset(T + "/" + n, False)
def fbx():
    o = unreal.FbxImportUI(); o.import_mesh = True; o.import_materials = False; o.import_textures = False; o.import_as_skeletal = False
    o.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH; d = o.static_mesh_import_data
    d.combine_meshes = True; d.auto_generate_collision = False; d.generate_lightmap_u_vs = False; d.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    return o
models = fresh(sorted(glob.glob(ART + "/fbx/*.fbx"))); tools.import_asset_tasks([task(f, M, fbx()) for f in models])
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
    def custom(code, kind_, y, **pins):
        c = node(X.MaterialExpressionCustom, -100, y, code=code, output_type=kind_); ins = []
        for n_ in pins: i = X.CustomInput(); i.set_editor_property("input_name", n_); ins.append(i)
        c.set_editor_property("inputs", ins)
        for n_, (e, o) in pins.items(): link(e, c, n_, o)
        return c
    F1, F3 = X.CustomMaterialOutputType.CMOT_FLOAT1, X.CustomMaterialOutputType.CMOT_FLOAT3
    tile = scalar("Tile", 400. if world else 1., 200); D0, N0 = EAL.load_asset(T + "/T_Plaster_D"), EAL.load_asset(T + "/T_Plaster_N")
    normal = node(X.MaterialExpressionVertexNormalWS, -1200, 900)
    if world:
        pos = node(X.MaterialExpressionWorldPosition, -1500, 500)
        flat_ = scalar("Flat", 0., 150); rnd_ = node(X.MaterialExpressionPerInstanceRandom, -1500, 700)
        def tri(tname, default, sampler, code, ot, y):
            o = node(X.MaterialExpressionTextureObjectParameter, -1200, y, parameter_name=tname, texture=default, sampler_type=sampler)
            c = node(X.MaterialExpressionCustom, -800, y, code=code, output_type=ot)
            ins = []
            for n in ("Tex", "P", "N", "T", "Flat", "R"): i = X.CustomInput(); i.set_editor_property("input_name", n); ins.append(i)
            c.set_editor_property("inputs", ins); link(o, c, "Tex"); link(pos, c, "P"); link(normal, c, "N"); link(tile, c, "T"); link(flat_, c, "Flat"); link(rnd_, c, "R"); return c
        head = "float3 q=P/T; float3 w=pow(abs(N),6); w/=(w.x+w.y+w.z);\n"
        s = lambda uv: "Texture2DSample(Tex,TexSampler,%s)" % uv
        uv = ("float2(q.y,-q.z)", "float2(q.x,-q.z)", "q.xy")
        # Boxes have flat sides: one look at the texture along the wall is sharper than three blended, and half the work.
        side = "float3 n0=normalize(N); float3 t0=normalize(float3(-n0.y,n0.x,1e-5)); float2 v0=abs(n0.z)>.7?P.xy:float2(dot(P.xy,t0.xy),-P.z); v0=v0/T+R*float2(7.31,3.17); float2 gx=ddx(v0), gy=ddy(v0);\n"
        d = tri("TexD", D0, X.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, side + "[branch] if(Flat>.5){ float4 e=Texture2DSampleGrad(Tex,TexSampler,v0,gx,gy); float k=dot(Texture2DSampleGrad(Tex,TexSampler,v0.yx*.137+.37,gx.yx*.137,gy.yx*.137).rgb,.667); e.rgb*=lerp(1,clamp(k,.5,1.5),.35); return e; }\n" + head + "float4 c=%s*w.x+%s*w.y+%s*w.z;\n// The same texture again, many times larger, so walls and roads do not repeat.\nfloat2 g=w.z>.5?q.xy:float2(q.x+q.y,-q.z); float3 b=Texture2DSample(Tex,TexSampler,g*.119).rgb*Texture2DSample(Tex,TexSampler,g.yx*.031+.37).rgb*4;\nc.rgb*=lerp(1,clamp(dot(b,.333),.35,1.7),.55); return c;" % tuple(map(s, uv)), X.CustomMaterialOutputType.CMOT_FLOAT4, 300)
        n = tri("TexN", N0, X.MaterialSamplerType.SAMPLERTYPE_NORMAL, side + "[branch] if(Flat>.5){ float2 e=Texture2DSampleGrad(Tex,TexSampler,v0,gx,gy).xy*2-1; return abs(n0.z)>.7?normalize(n0+float3(e.x,e.y,0)):normalize(n0+t0*e.x-float3(0,0,1)*e.y); }\n" + head + "float2 a=%s.xy*2-1,b=%s.xy*2-1,c=%s.xy*2-1;\nreturn normalize(N+w.x*float3(0,a.x,-a.y)+w.y*float3(b.x,0,-b.y)+w.z*float3(c.x,c.y,0));" % tuple(map(s, uv)), X.CustomMaterialOutputType.CMOT_FLOAT3, 600)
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
    if kind: base = mul(mul(color, vary, -700, 0), rgb, -450, 100, ob=pins[0])
    else:  # paint takes the colour it is given; brick, mud and rust under it stay as they are
        base = custom("float own=saturate((T.r-T.b-.045)*14)*Bare; return lerp(C*V*T,T*.62,own);", F3, 100, C=(color, ""), V=(vary, ""), T=(rgb, pins[0]), Bare=(scalar("Bare", 0., 1500), ""))
        if world:
            lp = node(X.MaterialExpressionLocalPosition, -1500, 1500); up_ = node(X.MaterialExpressionTransform, -1300, 1600, transform_source_type=X.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE, transform_type=X.MaterialVectorCoordTransform.TRANSFORM_WORLD); link(node(X.MaterialExpressionConstant3Vector, -1500, 1600, constant=X.LinearColor(0, 0, 1, 0)), up_, "")
            rise = node(X.MaterialExpressionVertexInterpolator, -900, 1500); link(custom("return float3((L.z+50)*length(U),0,0);", F3, 1500, L=(lp, ""), U=(up_, "")), rise, "")
            base = custom("float h=max(H.x,0); float a=dot(T,.667); float s=saturate(exp(-h/85)*1.25-.45*(a-.6))+.35*exp(-h/320); return C*lerp(1,float3(.50,.44,.36),saturate(s*Grime));", F3, 100, C=(base, ""), H=(rise, ""), T=(rgb, pins[0]), Grime=(scalar("Grime", 0., 1600), ""))
    up = node(X.MaterialExpressionComponentMask, -1000, 900, r=False, g=False, b=True, a=False); link(normal, up, "")
    sat = node(X.MaterialExpressionSaturate, -800, 900); link(mul(up, scalar("Dust", 0., 1000), -900, 950), sat, "")
    dusty = node(X.MaterialExpressionLinearInterpolate, -200, 100); link(base, dusty, "A"); link(node(X.MaterialExpressionConstant3Vector, -500, 800, constant=X.LinearColor(.30, .185, .105, 1)), dusty, "B"); link(sat, dusty, "Alpha")
    rough = mul(al, scalar("Rough", 1., 400), -300, 400, oa=pins[1]); out_n = n
    if not kind:  # rain and snow: per instance (9 and 10), or from the vertex colour on the road
        vc = node(X.MaterialExpressionVertexColor, -900, 1200); vw = scalar("VertexWeather", 0., 1300); ip = [node(X.MaterialExpressionPerInstanceCustomData, -900, 1400 + 100 * k, data_index=9 + k, const_default_value=0.) for k in range(2)]
        wx = custom("return float3(lerp(I,V.r,W),lerp(J,V.g,W),0);", F3, 1200, V=(vc, ""), W=(vw, ""), I=(ip[0], ""), J=(ip[1], ""))
        pos2 = node(X.MaterialExpressionWorldPosition, -900, 1650)
        # x = snow cover, y = standing water, z = damp
        k = custom("float2 p=P.xy/100; float a=sin(p.x*.61+sin(p.y*.37)*1.9)*sin(p.y*.53+sin(p.x*.29)*2.3); a=a*.5+.5; float b=sin(p.x*2.3+a*4)*sin(p.y*1.9-a*3)*.5+.5; float h=a*.7+b*.3;\nfloat s=smoothstep(.25,.65,X.y*1.12-h*.55+T.r*.36)*smoothstep(.30,.75,U); float w=X.x*smoothstep(.52,.70,h)*step(.85,U)*(1-s); return float3(s,w,X.x*(1-s));", F3, 1200, P=(pos2, ""), X=(wx, ""), T=(rgb, pins[0]), U=(up, ""))
        dusty = custom("return lerp(C*(1-.42*K.z)*(1-.35*K.y),float3(.66,.715,.79)*(.72+.5*C.g/(C.g+.12)),K.x);", F3, 100, C=(dusty, ""), K=(k, ""))
        rough = custom("return lerp(lerp(lerp(R,min(R,.34),K.z*.8),.045,K.y),.78,K.x);", F1, 400, R=(rough, ""), K=(k, ""))
        flat = (normal, "") if world else (node(X.MaterialExpressionConstant3Vector, -400, 800, constant=X.LinearColor(0, 0, 1, 1)), "")
        out_n = custom("return normalize(lerp(N,F,max(K.y*.95,K.x*.6)));", F3, 600, N=(n, "" if world else "RGB"), F=flat, K=(k, ""))
    MEL.connect_material_property(dusty, "", X.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", X.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(scalar("Metallic", 0., 500), "", X.MaterialProperty.MP_METALLIC)
    glow = mul(color, scalar("Emissive", 0., 700), -300, 700)
    if kind == "lamp": glow = mul(glow, node(X.MaterialExpressionPerInstanceCustomData, -500, 850, data_index=0, const_default_value=0.), -150, 750)
    MEL.connect_material_property(glow, "", X.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(out_n, "", X.MaterialProperty.MP_NORMAL)
    MEL.recompile_material(m); EAL.save_asset(p, False)
material("M_Surface", True); material("M_Part", False); material("M_Lamp", False, "lamp")
# People: one mesh each, bent at the joints in the vertex shader. Bones and weights sit in spare UV channels (see Tools/people_body.py), the pose in per-instance data (see UpdateCrowd).
POSE = """struct F{ float3 R(float3 q,float3 v){precise float w=sqrt(saturate(1-dot(q,q))); precise float3 a=cross(q,v)+w*v; precise float3 e=v+2*cross(q,a); return e;} float3 K(float a,float3 v){precise float s=sin(a), c=cos(a); precise float3 e=float3(v.x*c-v.z*s,v.y,v.x*s+v.z*c); return e;} } f;
// The face first: a blink, an open mouth, a smile and a sad look, each a short way to go (see moves() in Tools/make_heads.py).
precise float3 go=float3(U4.x*Fa.x+U5.x*Fa.y+U7.y*Fa.z,U6.x*Fa.z,U4.y*Fa.x+U5.y*Fa.y+U6.y*Fa.z+U7.x*Fb)*Face; P+=go;
precise float3 Pel=float3(0,H.x,H.y), n=NRM, no=0; precise float3 o=0; float b[3]={round(A.x),round(A.y),round(B.x)}, w[3]={C.x,C.y,1-C.x-C.y};
for(int i=0;i<3;i++){ if(w[i]<.004) continue; int k=(int)b[i]; precise float3 q=P; float3 m=n;
 if(k==0) q=P-float3(0,0,88)+Pel;
 else if(k==1){ q=Pel+f.R(Ch,P-float3(0,0,88)); m=f.R(Ch,n); }
 else if(k==2){ q=Pel+f.R(Ch,float3(0,0,58))+f.R(Hd,P-float3(0,0,146)); m=f.R(Hd,n); }
 else if(k<7){ bool r=k>4; float s=r?SY:-SY; float3 U=r?UR:UL, L=r?LR:LL; float3 S=Pel+f.R(Ch,float3(0,s,51)); bool up=(k==3||k==5);
  q=up?S+f.R(U,P-float3(0,s,139)):S+f.R(U,float3(0,0,-29))+f.R(L,P-float3(0,s,110)); m=f.R(up?U:L,n); }
 else { bool r=k>9; float s=r?9.2:-9.2; float3 G=r?GR:GL; float3 T=Pel+float3(0,s,-1); int j=(k-7)%3;
  if(j==0){ q=T+f.K(G.x,P-float3(0,s,87)); m=f.K(G.x,n); } else { float3 N=T+f.K(G.x,float3(0,0,-41));
   if(j==1){ q=N+f.K(G.y,P-float3(0,s,46)); m=f.K(G.y,n); } else { float3 E=N+f.K(G.y,float3(0,0,-38)); float a=r?.105:-.105; float3 d=P-float3(0,s,8); d=float3(d.x*cos(a)-d.y*sin(a),d.x*sin(a)+d.y*cos(a),d.z); q=E+f.K(G.z,d); m=f.K(G.z,n); } } }
 o+=w[i]*(q-P); no+=w[i]*m; }
o+=go;
"""
def human(name, kind):
    X = unreal; p = MA + "/" + name; MP = X.MaterialProperty; C = X.CustomMaterialOutputType; ST = X.MaterialSamplerType
    if EAL.does_asset_exist(p): EAL.delete_asset(p)
    m = tools.create_asset(name, MA, X.Material, X.MaterialFactoryNew()); m.set_editor_property("used_with_instanced_static_meshes", True); m.set_editor_property("tangent_space_normal", False)
    if kind in ("photo", "hair"): m.set_editor_property("blend_mode", X.BlendMode.BLEND_MASKED); m.set_editor_property("two_sided", True); m.set_editor_property("opacity_mask_clip_value", .4)
    if kind == "cloth": m.set_editor_property("two_sided", True)
    if kind == "skin": m.set_editor_property("shading_model", X.MaterialShadingModel.MSM_SUBSURFACE_PROFILE); m.set_editor_property("subsurface_profile", EAL.load_asset(MA + "/SSP_Skin"))
    def node(c, **k):
        e = MEL.create_material_expression(m, c, -600, 0)
        for a, v in k.items(): e.set_editor_property(a, v)
        return e
    def link(a, b, pin="", out=""): assert MEL.connect_material_expressions(a, out, b, pin), (name, pin, out)
    def cust(code, ot, **pins):
        c = node(X.MaterialExpressionCustom, code=code, output_type=ot); ins = []
        for n in pins: i = X.CustomInput(); i.set_editor_property("input_name", n); ins.append(i)
        c.set_editor_property("inputs", ins)
        for n, e in pins.items(): link(e[0] if isinstance(e, tuple) else e, c, n, e[1] if isinstance(e, tuple) else "")
        return c
    data = lambda i: node(X.MaterialExpressionPerInstanceCustomData3Vector, data_index=i, const_default_value=X.LinearColor(.2, .12, .07, 1) if i < 9 else X.LinearColor(0, 0, 0, 0))
    scal = lambda n, v: node(X.MaterialExpressionScalarParameter, parameter_name=n, default_value=v); uv = lambda i: node(X.MaterialExpressionTextureCoordinate, coordinate_index=i)
    def world(e, pos=False): x = node(X.MaterialExpressionTransform, transform_source_type=X.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE, transform_type=X.MaterialVectorCoordTransform.TRANSFORM_WORLD); link(e, x); return x
    nrm = node(X.MaterialExpressionTransform, transform_source_type=X.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD, transform_type=X.MaterialVectorCoordTransform.TRANSFORM_INSTANCE); link(node(X.MaterialExpressionVertexNormalWS), nrm)
    pins = dict(P=node(X.MaterialExpressionLocalPosition), NRM=nrm, A=uv(1), B=uv(2), C=uv(3), SY=scal("ShoulderY", 18.), H=data(9), Ch=data(12), Hd=data(15), GL=data(18), GR=data(21), UL=data(24), LL=data(27), UR=data(30), LR=data(33), Fa=data(36), Fb=node(X.MaterialExpressionPerInstanceCustomData, data_index=39, const_default_value=0.), U4=uv(4), U5=uv(5), U6=uv(6), U7=uv(7), Face=scal("Face", 0.))
    on = scal("Skinned", 1.)
    axis = lambda x, y, z: world(node(X.MaterialExpressionConstant3Vector, constant=X.LinearColor(x, y, z, 0)))  # exact sums throughout: the depth and colour passes must agree to the last bit
    move = cust(POSE + "precise float3 r=(o.x*IX+o.y*IY+o.z*IZ)*W; r=round(r*256)/256; return r;", C.CMOT_FLOAT3, IX=axis(1, 0, 0), IY=axis(0, 1, 0), IZ=axis(0, 0, 1), W=on, **pins); MEL.connect_material_property(move, "", MP.MP_WORLD_POSITION_OFFSET)
    bent = cust("return normalize(lerp(N,V,W));", C.CMOT_FLOAT3, V=world(cust(POSE + "return normalize(no+1e-5);", C.CMOT_FLOAT3, **pins)), N=node(X.MaterialExpressionVertexNormalWS), W=on)
    vi = node(X.MaterialExpressionVertexInterpolator); link(bent, vi)
    tuv = cust("return U*T;", C.CMOT_FLOAT2, U=uv(0), T=scal("Tile", 1.)); smp = lambda n, d, s, u, k=None: node(X.MaterialExpressionTextureSampleParameter2D, parameter_name=n, texture=EAL.load_asset(T + "/" + d), sampler_type=s)
    D = smp("TexD", "T_Eye_P" if kind in ("photo", "hair") else "T_Cloth_D", ST.SAMPLERTYPE_COLOR if kind in ("photo", "hair") else ST.SAMPLERTYPE_LINEAR_COLOR, tuv); link(tuv, D, "UVs"); flat = cust("return normalize(N)*(F?1:-1);" if False else "return normalize(N);", C.CMOT_FLOAT3, N=vi)
    if kind == "hair":
        # Every strand is a little round: it leans to one side or the other, so light breaks up into threads. (Unreal's own hair lighting was tried: white rims and black bands on cards this small.)
        shell = scal("Shell", 0.)
        along = cust("float3 n=normalize(N); float k=dot(n,V); if(k<0) n-=2*k*V; float3 s=normalize(cross(n,float3(0,0,1))+1e-4); float l=dot(C,float3(.4,.4,.2)); return normalize(n+s*(frac(l*47.3+floor(U.x*220)*.37)-.5)*lerp(.95,.4,S)+float3(0,0,.35));", C.CMOT_FLOAT3, N=flat, V=node(X.MaterialExpressionCameraVectorWS), U=uv(0), S=shell, C=(D, "RGB"))
        MEL.connect_material_property(along, "", MP.MP_NORMAL)
        MEL.connect_material_property(cust("float g=dot(C,.333); C=max(0,g+(C-g)*1.05); return saturate(C*Lift*(.85+.35*R)*(S>.5?.55:lerp(.50,1.08,smoothstep(0,.45,U.y))));", C.CMOT_FLOAT3, C=(D, "RGB"), Lift=scal("Lift", 1.), R=node(X.MaterialExpressionPerInstanceRandom), S=shell, U=uv(0)), "", MP.MP_BASE_COLOR)
        soft = cust("float2 p=Parameters.SvPosition.xy+5.588238*(View.StateFrameIndexMod8); float d=frac(52.9829189*frac(dot(p,float2(.06711056,.00583715)))); return A+(d-.5)*.55;", C.CMOT_FLOAT1, A=(D, "A")); MEL.connect_material_property(soft, "", MP.MP_OPACITY_MASK)
        MEL.connect_material_property(scal("Rough", .46), "", MP.MP_ROUGHNESS); MEL.connect_material_property(cust("return Spec*(S>.5?.4:smoothstep(.05,.5,U.y));", C.CMOT_FLOAT1, Spec=scal("Spec", .15), S=shell, U=uv(0)), "", MP.MP_SPECULAR)
    elif kind == "photo":
        hair, eye = scal("Hair", 0.), scal("Eye", 0.); V_ = node(X.MaterialExpressionCameraVectorWS)
        # Eyes, from the place of the two irises in the picture: a dark ring, a lens that catches light low down, whites that fall into shadow toward the corners and under the lid
        col = cust("""float3 c=saturate(C*Lift)*lerp(1,.80,Hair)*lerp(1,.80+.45*R,Hair);
float r=min(length(U-float2(.292,.702)),length(U-float2(.706,.296)))/.115;
float in_=1-smoothstep(.96,1.06,r); float3 i=c*(.62+.55*saturate(.35-N.z*1.6))*lerp(1,.22,smoothstep(.70,1.,r)); float3 w=c*float3(.70,.655,.63)*lerp(1,.50,smoothstep(1.15,2.1,r)); float3 e=lerp(w,i,in_)*lerp(1,.34,saturate(N.z*2.6-.10));
return lerp(c,e,E);""", C.CMOT_FLOAT3, C=(D, "RGB"), Hair=hair, Lift=scal("Lift", 1.), R=node(X.MaterialExpressionPerInstanceRandom), N=flat, E=eye, U=uv(0)); MEL.connect_material_property(col, "", MP.MP_BASE_COLOR)
        spark = cust("float3 s=normalize(cross(V,float3(0,0,1))+1e-4); float3 h=normalize(V+.42*float3(0,0,1)+.26*s); return E*.35*smoothstep(.9950,.9985,dot(normalize(N),h));", C.CMOT_FLOAT3, V=V_, N=flat, E=eye); MEL.connect_material_property(spark, "", MP.MP_EMISSIVE_COLOR)
        flat = cust("float3 n=normalize(N); float k=dot(n,V); if(k<0) n-=2*k*V*Hair; /* the back of a lock seen from behind */ float l=dot(C,float3(.4,.4,.2)); float3 s=normalize(cross(n,float3(0,0,1))+1e-4); return normalize(n+s*(frac(l*23.7)-.5)*.75*Hair+float3(0,0,.45)*Hair);", C.CMOT_FLOAT3, N=flat, V=V_, C=(D, "RGB"), Hair=hair)
        # strands thin out softly instead of ending in a hard edge
        soft = cust("float2 p=Parameters.SvPosition.xy+5.588238*(View.StateFrameIndexMod8); float d=frac(52.9829189*frac(dot(p,float2(.06711056,.00583715)))); return A+(d-.5)*.7*S;", C.CMOT_FLOAT1, A=(D, "A"), S=scal("Soften", 1.)); MEL.connect_material_property(soft, "", MP.MP_OPACITY_MASK); MEL.connect_material_property(scal("Rough", .6), "", MP.MP_ROUGHNESS); MEL.connect_material_property(scal("Spec", .5), "", MP.MP_SPECULAR); MEL.connect_material_property(flat, "", MP.MP_NORMAL)
    else:
        Nn = smp("TexN", "T_Cloth_N", ST.SAMPLERTYPE_NORMAL, tuv); link(tuv, Nn, "UVs"); fuv = cust("return U*T;", C.CMOT_FLOAT2, U=uv(0), T=scal("FineTile", 30.)); Fn = node(X.MaterialExpressionTextureSampleParameter2D, parameter_name="TexFine", texture=EAL.load_asset(T + "/" + ("T_Pores_N" if kind == "skin" else "T_Cloth_N")), sampler_type=ST.SAMPLERTYPE_NORMAL); link(fuv, Fn, "UVs")
        nor = cust("float3 g=normalize(N), dx=ddx(P), dy=ddy(P); float2 ux=ddx(U), uy=ddy(U); float3 px=cross(dy,g), py=cross(g,dx); float3 t=px*ux.x+py*uy.x, b=px*ux.y+py*uy.y; float q=rsqrt(max(max(dot(t,t),dot(b,b)),1e-20)); float2 s=M.xy*Bump+Fi.xy*Fine; float h=sign(dot(cross(dx,dy),g)); return normalize(g+(t*s.x+b*s.y)*q*h);", C.CMOT_FLOAT3, N=vi, P=node(X.MaterialExpressionWorldPosition), U=uv(0), M=(Nn, "RGB"), Fi=(Fn, "RGB"), Bump=scal("Bump", 1.), Fine=scal("Fine", .45 if kind == "skin" else .25))
        MEL.connect_material_property(nor, "", MP.MP_NORMAL); tint = node(X.MaterialExpressionVectorParameter, parameter_name="Color", default_value=X.LinearColor(1, 1, 1, 1))
        base = cust("float r=round(B.y); float3 c=Sk>.5||abs(r-2)<.5?C2:r<.5?C0:r<1.5?C1:float3(1,1,1); return c*K*T*2;", C.CMOT_FLOAT3, B=uv(2), C0=data(0), C1=data(3), C2=data(6), K=tint, T=(D, "RGB"), Sk=scal("IsSkin", 1. if kind == "skin" else 0.))
        if kind == "cloth": base = cust("float u=saturate(N.z*Dust); return lerp(C,float3(.30,.185,.105),u);", C.CMOT_FLOAT3, N=nor, Dust=scal("Dust", .15), C=base)
        MEL.connect_material_property(base, "", MP.MP_BASE_COLOR); MEL.connect_material_property(cust("return saturate(A*R);", C.CMOT_FLOAT1, A=(D, "A"), R=scal("Rough", 1.)), "", MP.MP_ROUGHNESS)
        MEL.connect_material_property(scal("Spec", .42 if kind == "skin" else .3), "", MP.MP_SPECULAR)
        if kind == "skin": MEL.connect_material_property(scal("Soft", 1.), "", MP.MP_OPACITY)
    MEL.recompile_material(m); EAL.save_asset(p, False)
def skin_profile():
    p = MA + "/SSP_Skin"
    a = EAL.load_asset(p) if EAL.does_asset_exist(p) else tools.create_asset("SSP_Skin", MA, unreal.SubsurfaceProfile, unreal.SubsurfaceProfileFactory()); s = a.get_editor_property("settings")
    s.set_editor_property("mean_free_path_distance", .075); s.set_editor_property("surface_albedo", unreal.LinearColor(.58, .44, .36, 1)); s.set_editor_property("extinction_scale", 3.); s.set_editor_property("transmission_tint_color", unreal.LinearColor(.25, .10, .06, 1)); a.set_editor_property("settings", s); EAL.save_asset(p, False)
skin_profile(); human("M_Person", "cloth"); human("M_Skin", "skin"); human("M_PersonPhoto", "photo"); human("M_Hair", "hair")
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
def photo():
    p = MA + "/M_Photo"; X = unreal
    if EAL.does_asset_exist(p): EAL.delete_asset(p)
    m = tools.create_asset("M_Photo", MA, X.Material, X.MaterialFactoryNew())
    for k, v in dict(blend_mode=X.BlendMode.BLEND_MASKED, two_sided=True, opacity_mask_clip_value=.4, used_with_instanced_static_meshes=True).items(): m.set_editor_property(k, v)
    t = MEL.create_material_expression(m, X.MaterialExpressionTextureSampleParameter2D, -700, 0); t.set_editor_property("parameter_name", "TexD"); t.set_editor_property("texture", EAL.load_asset(T + "/T_Eye_P")); t.set_editor_property("sampler_type", X.MaterialSamplerType.SAMPLERTYPE_COLOR)
    r = MEL.create_material_expression(m, X.MaterialExpressionScalarParameter, -700, 300); r.set_editor_property("parameter_name", "Rough"); r.set_editor_property("default_value", .6)
    MEL.connect_material_property(t, "RGB", X.MaterialProperty.MP_BASE_COLOR); MEL.connect_material_property(t, "A", X.MaterialProperty.MP_OPACITY_MASK); MEL.connect_material_property(r, "", X.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(m); EAL.save_asset(p, False)
def shader(name, props, code, out, pins, wpo=None, wpins=None, extra=None):
    """A material that is one custom node, or two when it also moves its vertices. Pins: name -> number, colour or node class."""
    p = MA + "/" + name; X = unreal; C = X.CustomMaterialOutputType
    if EAL.does_asset_exist(p): EAL.delete_asset(p)
    m = tools.create_asset(name, MA, X.Material, X.MaterialFactoryNew())
    for k, v in props.items(): m.set_editor_property(k, v)
    made = {}
    def get(n, v):
        if n not in made:
            if isinstance(v, float): e = MEL.create_material_expression(m, X.MaterialExpressionScalarParameter, -900, 100 * len(made)); e.set_editor_property("parameter_name", n); e.set_editor_property("default_value", v)
            elif isinstance(v, X.LinearColor): e = MEL.create_material_expression(m, X.MaterialExpressionVectorParameter, -900, 100 * len(made)); e.set_editor_property("parameter_name", n); e.set_editor_property("default_value", v)
            elif isinstance(v, str): e = MEL.create_material_expression(m, X.MaterialExpressionTextureObjectParameter, -900, 100 * len(made)); e.set_editor_property("parameter_name", n); e.set_editor_property("texture", EAL.load_asset(T + "/" + v)); e.set_editor_property("sampler_type", X.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
            elif isinstance(v, int): e = MEL.create_material_expression(m, X.MaterialExpressionPerInstanceCustomData, -900, 100 * len(made)); e.set_editor_property("data_index", v)
            else: e = MEL.create_material_expression(m, v, -900, 100 * len(made))
            made[n] = e
        return made[n]
    def cust(code, ps, kind_):
        c = MEL.create_material_expression(m, X.MaterialExpressionCustom, -300, 0); c.set_editor_property("code", code); c.set_editor_property("output_type", kind_); ins = []
        for n in ps: i = X.CustomInput(); i.set_editor_property("input_name", n); ins.append(i)
        c.set_editor_property("inputs", ins)
        for n, v in ps.items(): assert MEL.connect_material_expressions(get(n, v), "", c, n), (name, n)
        return c
    c = cust(code, pins, C.CMOT_FLOAT4)
    for mask, prop in out:
        k = MEL.create_material_expression(m, X.MaterialExpressionComponentMask, 0, 0)
        for ch in "rgba": k.set_editor_property(ch, ch in mask)
        assert MEL.connect_material_expressions(c, "", k, ""); MEL.connect_material_property(k, "", prop)
    if wpo: MEL.connect_material_property(cust(wpo, wpins, C.CMOT_FLOAT3), "", X.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(m); EAL.save_asset(p, False)
X_ = unreal; MP = X_.MaterialProperty; LC = X_.LinearColor; UVn, WP, TM = X_.MaterialExpressionTextureCoordinate, X_.MaterialExpressionWorldPosition, X_.MaterialExpressionTime
GLOW = dict(blend_mode=X_.BlendMode.BLEND_TRANSLUCENT, shading_model=X_.MaterialShadingModel.MSM_UNLIT, two_sided=True)
# Clouds on a dome that travels with the camera
shader("M_Clouds", GLOW, "float3 d=normalize(P-Cam); float2 u=d.xy/(max(d.z,0)+.16); float2 w=Wind.xy*T;\nfloat a=Texture2DSample(TexD,TexDSampler,u*.085+w).r, b=Texture2DSample(TexD,TexDSampler,u*.23+w*1.7+.4).r; float n=a*.72+b*.28;\nfloat k=smoothstep(1-Cover,1-Cover+.26,n); float thick=saturate((n-(1-Cover))*2.6);\nreturn float4(lerp(Lit.rgb,Shade.rgb,thick)*(.85+.3*b),k*saturate(d.z*5-.12)*Opacity);",
    [("rgb", MP.MP_EMISSIVE_COLOR), ("a", MP.MP_OPACITY)], dict(P=WP, Cam=LC(), Wind=LC(.004, .002, 0, 0), T=TM, TexD="T_Clouds_D", Cover=.55, Opacity=.9, Lit=LC(.8, .6, .45, 1), Shade=LC(.3, .22, .18, 1)))
# Rain, snow and flying scraps: one mesh of specks, all movement on the graphics card
shader("M_Weather", GLOW, "float2 q=UV.xy*2-1; float drop=saturate(1-abs(q.x))*saturate(1.2-abs(q.y)); float flake=smoothstep(1,.35,length(q)); float a=Round>1.5?1:lerp(drop,flake,saturate(Round));\nreturn float4(Color.rgb,a*Opacity);",
    [("rgb", MP.MP_EMISSIVE_COLOR), ("a", MP.MP_OPACITY)], dict(UV=UVn, Color=LC(.7, .7, .7, 1), Opacity=.5, Round=0.),
    "float3 L=P-Cam.xyz; float3 c=round(L/4)*4; float h=frac(sin(dot(c,float3(12.9898,78.233,37.719)))*43758.5453); float H=900;\nfloat3 r=(frac((c+Shift.xyz)/(2*H)+.5)-.5)*2*H; r+=Swirl*float3(sin(T*1.7+h*41),cos(T*1.3+h*67),.35*sin(T*1.1+h*23)); float d=length(r); float3 v=-r/max(d,1);\nfloat3 a=Axis.xyz; float w=Width; if(Tumble>0){ float s=T*(5+6*frac(h*13)); a=normalize(float3(sin(s+h*9),cos(s*.7),sin(s*.9+h*5)))*length(Axis.xyz); w*=.25+.75*abs(sin(s*1.3)); }\nfloat3 side=normalize(cross(a,v)+1e-4); float k=(h<Amount?1:0)*(.55+.9*frac(h*71.7))*saturate(d/140-.7);\nreturn r+(side*w*(UV.x-.5)+a*(UV.y-.5))*k-L;",
    dict(P=WP, Cam=LC(), Shift=LC(), Axis=LC(0, 0, 4, 0), T=TM, UV=UVn, Swirl=0., Width=2., Tumble=0., Amount=0.))
# Smoke and dust: soft balls, strength and colour from the game
shader("M_Puff", dict(GLOW, two_sided=False, used_with_instanced_static_meshes=True), "float e=saturate(dot(N,V)); float s=.75+.25*sin(P.x*.05+T)*sin(P.y*.06-T*.7)*sin(P.z*.05+T*1.3); return float4(float3(R,G,B)*(.8+.35*saturate(N.z)),saturate(A*e*e*s));",
    [("rgb", MP.MP_EMISSIVE_COLOR), ("a", MP.MP_OPACITY)], dict(P=WP, T=TM, N=X_.MaterialExpressionPixelNormalWS, V=X_.MaterialExpressionCameraVectorWS, A=0, R=1, G=2, B=3))
# Cloth streaming in the wind from its edge at x = 0
shader("M_Flag", dict(two_sided=True, used_with_instanced_static_meshes=True), "float3 t=Texture2DSample(TexD,TexDSampler,UV*float2(2,2)).rgb*2; float3 c=R<.3?float3(.42,.045,.03):R<.5?float3(.46,.28,.08):R<.7?float3(.08,.19,.20):R<.85?float3(.50,.44,.34):float3(.12,.16,.26); float f=sin(UV.x*8-T*Speed+R*40); return float4(c*t*(.8+.28*f*UV.x)*(UV.y>.82?.55:1),.95);",
    [("rgb", MP.MP_BASE_COLOR), ("a", MP.MP_ROUGHNESS)], dict(TexD="T_Cloth_D", UV=UVn, T=TM, Speed=9., R=X_.MaterialExpressionPerInstanceRandom),
    "float u=UV.x; float a=sin(u*8-T*Speed+R*40)*.6+sin(u*13-T*Speed*1.37+UV.y*3+R*17)*.4; return float3(-Side.y,Side.x,0)*a*u*34+float3(0,0,cos(u*6-T*Speed*.8+R*9)*u*16-u*u*30);",
    dict(UV=UVn, T=TM, Speed=9., R=X_.MaterialExpressionPerInstanceRandom, Side=LC(1, 0, 0, 0)))
# The ghost of the best ride: clear in the middle, bright at the edges
shader("M_Ghost", dict(GLOW, two_sided=False), "float e=1-saturate(dot(N,V)); return float4(Color.rgb*(.55+1.6*e*e),saturate(Opacity*(.10+.90*e*e)));",
    [("rgb", MP.MP_EMISSIVE_COLOR), ("a", MP.MP_OPACITY)], dict(N=X_.MaterialExpressionPixelNormalWS, V=X_.MaterialExpressionCameraVectorWS, Color=LC(.25, .85, 1., 1), Opacity=.8))
photo()
beam()
def built(name, props, parts, out, vertex=None):
    """A material out of several custom nodes. parts: name -> (code, size, pins, whether worked out per vertex); a pin is a number, colour, node class, texture name, "axis x" and so on, or an earlier part."""
    p = MA + "/" + name; X = unreal; C = X.CustomMaterialOutputType
    if EAL.does_asset_exist(p): EAL.delete_asset(p)
    m = tools.create_asset(name, MA, X.Material, X.MaterialFactoryNew()); m.set_editor_property("used_with_instanced_static_meshes", True)
    for k, v in props.items(): m.set_editor_property(k, v)
    made = {}
    def new(c, **k):
        e = MEL.create_material_expression(m, c, -900, 60 * len(made))
        for a, v in k.items(): e.set_editor_property(a, v)
        return e
    def get(n, v):
        if isinstance(v, str) and v in made: return made[v]
        if n in made: return made[n]
        if isinstance(v, float): e = new(X.MaterialExpressionScalarParameter, parameter_name=n, default_value=v)
        elif isinstance(v, X.LinearColor): e = new(X.MaterialExpressionVectorParameter, parameter_name=n, default_value=v)
        elif isinstance(v, str) and v.startswith("axis"):
            k = "xyz".index(v[-1]); e = new(X.MaterialExpressionTransform, transform_source_type=X.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE, transform_type=X.MaterialVectorCoordTransform.TRANSFORM_WORLD)
            assert MEL.connect_material_expressions(new(X.MaterialExpressionConstant3Vector, constant=X.LinearColor(*[float(q == k) for q in range(3)], 0)), "", e, "")
        elif isinstance(v, str): e = new(X.MaterialExpressionTextureObjectParameter, parameter_name=n, texture=EAL.load_asset(T + "/" + v), sampler_type=X.MaterialSamplerType.SAMPLERTYPE_NORMAL if v.endswith("_N") else X.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        else: e = new(v)
        made[n] = e; return e
    for n, (code, size, ps, per_vertex) in parts.items():
        c = new(X.MaterialExpressionCustom, code=code, output_type={1: C.CMOT_FLOAT1, 3: C.CMOT_FLOAT3, 4: C.CMOT_FLOAT4}[size]); ins = []
        for k in ps: i = X.CustomInput(); i.set_editor_property("input_name", k); ins.append(i)
        c.set_editor_property("inputs", ins)
        for k, v in ps.items(): assert MEL.connect_material_expressions(get(k, v), "", c, k), (name, n, k)
        if per_vertex: q = new(X.MaterialExpressionVertexInterpolator); assert MEL.connect_material_expressions(c, "", q, ""); c = q
        made[n] = c
    for prop, n in out.items(): MEL.connect_material_property(made[n], "", prop)
    MEL.recompile_material(m); EAL.save_asset(p, False)
NW, RN, LP, CP, CV = X_.MaterialExpressionVertexNormalWS, X_.MaterialExpressionPerInstanceRandom, X_.MaterialExpressionLocalPosition, X_.MaterialExpressionCameraPositionWS, X_.MaterialExpressionCameraVectorWS
# A window with a room behind it: the line of sight is followed into a box, so the room shifts as the rider goes past. No models, no textures.
built("M_Glass", {}, {
    "at": ("return float3(L.x*length(X),L.z*length(Z),length(Z));", 3, dict(L=LP, X="axis x", Z="axis z"), True),
    "ray": ("float3 d=P-Cam; return float3(dot(d,normalize(X)),dot(d,normalize(Y)),dot(d,normalize(Z)));", 3, dict(P=WP, Cam=CP, X="axis x", Y="axis y", Z="axis z"), True),
    "room": ("""float shop=step(200,at.z*100); float2 half_=float2(100,shop>.5?135:120); float deep=shop>.5?330:230; float3 d=normalize(ray); d.y=max(abs(d.y),.02);
float2 q=at.xy; float h1=frac(R*17.13), h2=frac(R*91.7), h3=frac(R*43.3);
float tx=(half_.x-q.x*sign(d.x))/max(abs(d.x),1e-3), tz=(half_.y-q.y*sign(d.z))/max(abs(d.z),1e-3), ty=deep/d.y; float t=min(tx,min(tz,ty)); float3 p=float3(q.x,0,q.y)+d*t;
float3 paper=h1<.35?float3(.42,.30,.18):h1<.6?float3(.22,.30,.25):h1<.8?float3(.40,.36,.30):float3(.34,.17,.12); float3 c;
if(t==ty){ c=paper*(.92+.08*sin(p.x*.8)); c=p.z<-half_.y+70?c*.55:c; float2 f=abs(float2(p.x-(h2-.5)*110,p.z-15)); if(max(f.x/26,f.y/34)<1) c=max(f.x/26,f.y/34)>.86?float3(.10,.055,.025):lerp(float3(.35,.30,.20),float3(.12,.16,.17),saturate(p.z/40+.4));
  if(shop>.5&&h3>.25){ float2 g=float2(p.x/17,(p.z+half_.y)/42); float2 i=floor(g); float2 u=frac(g); float k=frac(sin(dot(i,float2(12.98,78.23))+R*50)*43758.5); c=u.y<.10?float3(.16,.09,.045):(u.y<.35+.55*k&&abs(u.x-.5)<.40)?.55*float3(.35+.6*frac(k*7.1),.25+.45*frac(k*13.3),.15+.4*frac(k*23.9)):paper*.35; } }
else if(t==tx) c=paper*.72*(p.z<-half_.y+70?.55:1); else c=d.z<0?float3(.17,.095,.05)*(.8+.2*step(.08,frac(p.x/22))):float3(.50,.46,.40);
float3 lamp=float3((h2-.5)*60,deep*.5,half_.y-45); float fall=1/(1+dot(p-lamp,p-lamp)/16000); float day=exp(-p.y/110);
float part=lerp(.30,.72,h3); float fold=.75+.25*sin(q.x*.95+sin(q.y*.03)*1.5); float cur=(shop<.5&&h2>.30&&abs(q.x+d.x*8/d.y)>half_.x*part)?1:0; float3 cloth=(h1<.5?float3(.62,.55,.42):float3(.45,.16,.11))*fold;
c=lerp(c,cloth,cur); fall=lerp(fall*1.5,.55,cur); day=lerp(day,.85,cur); return float4(c*lerp(.42*day,fall,saturate(Lit)),1);""", 4, dict(at="at", ray="ray", R=RN, Lit=0.), False),
    "dirt": ("float2 e=abs(at.xy)/float2(100,at.z*50); float g=frac(sin(dot(floor(at.xy*.7),float2(12.9,78.2)))*4375.5); return saturate(.10+.55*smoothstep(.55,1.05,max(e.x,e.y))+.06*g);", 1, dict(at="at"), False),
    "base": ("return lerp(room.rgb*(1-.85*saturate(Lit)),float3(.17,.135,.10),dirt*.8);", 3, dict(room="room", Lit=0., dirt="dirt"), False),
    "glow": ("return room.rgb*float3(1,.66,.34)*Lit*Power*(1-dirt*.6);", 3, dict(room="room", Lit=0., Power=3.6, dirt="dirt"), False),
    "rough": ("return lerp(.05,.42,dirt);", 1, dict(dirt="dirt"), False), "spec": ("return .75;", 1, dict(dirt="dirt"), False)},
    {MP.MP_BASE_COLOR: "base", MP.MP_EMISSIVE_COLOR: "glow", MP.MP_ROUGHNESS: "rough", MP.MP_SPECULAR: "spec"})
# The sea: three sizes of ripple going three ways, calmer to the eye with distance, foam where crests meet
built("M_Water", dict(tangent_space_normal=False), {
    "wave": ("""float2 p=P.xy/100; float away=saturate(length(P-Cam)/60000); float2 a=Texture2DSample(TexN,TexNSampler,p*.021+Time*float2(.011,.006)).xy*2-1, b=Texture2DSample(TexN,TexNSampler,p.yx*.067+Time*float2(-.017,.021)).xy*2-1, c=Texture2DSample(TexN,TexNSampler,p*.23+Time*float2(.05,-.04)).xy*2-1;
float2 s=a*.55+b*.40+c*.22*(1-away); return float4(normalize(float3(s*lerp(.42,.16,away),1)),saturate(a.x*b.y*1.6+b.x*.35));""", 4, dict(P=WP, Cam=CP, Time=TM, TexN="T_Water_N"), False),
    "nor": ("return W.xyz;", 3, dict(W="wave"), False),
    "col": ("float v=1-saturate(dot(N.xyz,V)); float3 c=lerp(float3(.018,.052,.055),float3(.055,.115,.11),saturate(W.w*1.4)); return lerp(c,float3(.55,.56,.53),smoothstep(.62,.95,W.w)*.55);", 3, dict(N="wave", W="wave", V=CV), False),
    "rough": ("return lerp(.10,.30,saturate(length(P-Cam)/40000))+.35*smoothstep(.62,.95,W.w);", 1, dict(P=WP, Cam=CP, W="wave"), False)},
    {MP.MP_BASE_COLOR: "col", MP.MP_NORMAL: "nor", MP.MP_ROUGHNESS: "rough"})
# Leaves: light shines through them, no two boughs are the same green, and they stir in the wind
built("M_Leaf", dict(two_sided=True, shading_model=X_.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE), {
    "tone": ("float3 q=floor(P/9); float h=frac(sin(dot(q,float3(12.9,78.2,37.7)))*43758.5); float b=.5+.5*sin(P.x*.011+P.y*.013)*sin(P.z*.017+R*9); float3 c=C.rgb*(.62+.55*h+.35*b); return lerp(c,c*float3(1.75,1.25,.55),step(.90,h)*.7);", 3, dict(P=WP, R=RN, C=LC(.075, .15, .035, 1)), False),
    "thru": ("return T*float3(1.25,1.35,.55);", 3, dict(T="tone"), False), "rough": ("return .55+0*T.x;", 1, dict(T="tone"), False), "wet": ("return .3+0*T.x;", 1, dict(T="tone"), False),
    "sway": ("float k=saturate((P.z-180)/300); return float3(sin(Time*1.9+P.x*.02+P.z*.013),cos(Time*1.6+P.y*.021),.4*sin(Time*2.7+P.x*.05))*(1.2+2.6*sin(Time*.6+P.x*.003))*k;", 3, dict(P=WP, Time=TM), False)},
    {MP.MP_BASE_COLOR: "tone", MP.MP_SUBSURFACE_COLOR: "thru", MP.MP_ROUGHNESS: "rough", MP.MP_SPECULAR: "wet", MP.MP_WORLD_POSITION_OFFSET: "sway"})
OLD = ["SM_PersonBody", "SM_PersonLeg", "SM_PersonJacket", "SM_PersonRobe", "SM_PersonPorter", "SM_ArmUpper", "SM_ArmLower", "SM_LegUpper", "SM_LegLower", "SM_Foot", "SM_HandL", "SM_HandR", "SM_HandLFar", "SM_HandRFar", "SM_RiderCoat"] + ["SM_Head%s%s%s" % (a, b, c) for a in ("Jacket", "Robe", "Porter") for b in "AB" for c in ("", "Far")]
for old in [M + "/" + n for n in OLD] + [T + "/" + n for n in ("T_BeardPorterA_P", "T_BeardRobeB_P", "T_BrowB_P", "T_BrowA_P")]:  # replaced by the whole people
    if EAL.does_asset_exist(old): EAL.delete_asset(old)
unreal.log("ART done")
