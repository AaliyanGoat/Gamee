import bpy, sys, math, os
from mathutils import Vector
A = sys.argv[sys.argv.index("--") + 1:]; D, OUT, MODE = A
bpy.ops.wm.read_factory_settings(use_empty=True)
C = dict(Paint=(.35,.03,.02),Chrome=(.7,.7,.7),Steel=(.45,.43,.4),Dark=(.05,.05,.05),Leather=(.14,.07,.04),Rubber=(.03,.03,.03),Brass=(.7,.45,.15),Canvas=(.4,.32,.2),Wood=(.4,.25,.13),Glass=(.5,.7,.75),LampGlass=(.8,.95,.95),Skin=(.6,.38,.26),Jacket=(.17,.11,.07),Trousers=(.12,.13,.15),Helmet=(.08,.08,.08),Scarf=(.55,.06,.04),Tail=(1,0,0),Head=(1,.9,.6),Main=(.6,.35,.2),Trim=(.55,.45,.35),Pane=(.1,.13,.17),Shutter=(.15,.35,.33),Frame=(.3,.2,.12),Metal=(.35,.33,.3),Leaf=(.15,.3,.08),Fruit=(.8,.3,.05),Hat=(.3,.2,.12),Clay=(.6,.25,.12),Straw=(.7,.55,.25),Bulb=(1,.8,.4),Lamp=(1,.9,.6))
def load(n, loc=(0,0,0), scale=(1,1,1), rot=(0,0,0)):
    bpy.ops.import_scene.fbx(filepath=os.path.join(D, n + ".fbx")); o = bpy.context.selected_objects[0]
    from mathutils import Matrix, Euler
    o.matrix_world = Matrix.LocRotScale(Vector((loc[0]/100,-loc[1]/100,loc[2]/100)), Euler([math.radians(r) for r in rot]), None) @ o.matrix_world @ Matrix.Diagonal((*scale,1))
    for m in o.data.materials: m.diffuse_color = (*C.get(m.name.split(".")[0], (.5,.5,.5)), 1)
    return o
s = bpy.context.scene; s.render.engine = "BLENDER_WORKBENCH"; s.display.shading.light = "STUDIO"; s.display.shading.color_type = "MATERIAL"; s.display.shading.show_cavity = True; s.display.shading.show_shadows = True
s.render.resolution_x = 1000; s.render.resolution_y = 750; s.world = bpy.data.worlds.new("w"); s.display.shading.background_type = "VIEWPORT"; s.display.shading.background_color = (.5,.5,.5)
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); bpy.context.collection.objects.link(cam); s.camera = cam
def shot(name, pos, look, lens=50):
    p = Vector((pos[0]/100,-pos[1]/100,pos[2]/100)); l = Vector((look[0]/100,-look[1]/100,look[2]/100))
    cam.location = p; cam.rotation_euler = (l-p).to_track_quat("-Z","Y").to_euler(); cam.data.lens = lens; s.render.filepath = os.path.join(OUT, name); bpy.ops.render.render(write_still=True)
if MODE == "faces":
    C.update(Lips=(.42,.18,.14), Stubble=(.42,.27,.19), HairDark=(.04,.03,.025), HairBrown=(.16,.08,.04), HairGrey=(.45,.42,.38), EyeWhite=(.85,.82,.78), Iris=(.09,.05,.03))
    s.render.resolution_x = 1500; s.render.resolution_y = 900
    for k,n in enumerate(("JacketA","RobeA","PorterA","JacketB","RobeB","PorterB")): load("SM_Head"+n,(0,(k%3)*44,-(k//3)*44))
    load("SM_HandL",(0,140,18)); load("SM_HandR",(0,164,18)); load("SM_HandR",(0,140,-20),rot=(0,0,90)); load("SM_HandL",(0,164,-20),rot=(0,0,90))
    shot("faces.png",(300,72,-8),(0,72,-8),58); shot("faces2.png",(230,-160,0),(0,72,-8),58)
elif MODE == "people":
    C.update(Stone=(.45,.33,.23), Core=(1,.8,.4))
    for k,n in enumerate(("Jacket","Robe","Porter")):
        x=k*110; load("SM_Person"+n,(x,0,88)); load("SM_Head"+n+"A",(x,0,146))
        for sd,h,kn,ar,el in ((-1,24,-6,-20,15),(1,-14,-50,22,40)):
            R=lambda a,l:(math.sin(math.radians(a))*l,-math.cos(math.radians(a))*l)
            hx,hz=x,86; a=R(h,41); b=R(kn,38); load("SM_LegUpper",(hx,9*sd,hz),rot=(0,-h,0)); load("SM_LegLower",(hx+a[0],9*sd,hz+a[1]),rot=(0,-kn,0)); load("SM_Foot",(hx+a[0]+b[0],9*sd,hz+a[1]+b[1]))
            u=R(ar,29); load("SM_ArmUpper",(x,21*sd,139),rot=(0,-ar,0)); load("SM_ArmLower",(x+u[0],21*sd,139+u[1]),rot=(0,-ar-el,0)); w=R(ar+el,22.5); load("SM_Hand"+("L" if sd<0 else "R"),(x+u[0]+w[0],21*sd,139+u[1]+w[1]),rot=(0,-ar-el,0))
    shot("people.png",(380,-420,150),(110,0,92),50)
elif MODE == "beacon":
    C.update(Stone=(.45,.33,.23), Core=(1,.8,.4))
    load("SM_Beacon"); load("SM_BeaconLens",(0,0,3930)); load("SM_DamTower",(-1800,3300,0))
    for y in range(24):
        for z in range(5): q=-2156+y*187.5; load("SM_BeaconLamp",(-330-150*(1-(q/2250)**2)+20,q,1941+z*182))
    cam.data.clip_end=1000; shot("beacon.png",(-8800,-300,350),(0,0,1750),24); shot("beacon2.png",(-3800,-2600,900),(0,300,2000),24)
elif MODE == "bike":
    load("SM_BikeBody"); load("SM_BikeFork",(72,-30,0)); load("SM_Rider",(-22,-30,42)); load("SM_RiderCoat",(-34,-30,48),rot=(0,-14,0))
    for l in ((80,-30,-10),(-68,-30,-10),(-8,72,-10)): load("SM_Wheel", l)
    shot("bike_back.png",(-330,60,150),(0,10,35)); shot("bike_side.png",(90,-400,110),(0,0,35)); shot("grip.png",(-60,60,130),(40,5,68),50); shot("bike_front.png",(330,250,140),(0,5,35))
elif MODE == "sport":
    load("SM_SportBody"); load("SM_SportFork",(72,0,0)); load("SM_SportRider",(-22,0,42))
    for l in ((80,0,-10),(-68,0,-10)): load("SM_SportWheel", l)
    shot("sport_side.png",(20,-420,70),(0,0,30)); shot("sport_front.png",(330,240,120),(0,0,30)); shot("sport_back.png",(-330,120,150),(0,0,30))
elif MODE == "car":
    C.update(Main=(.1,.16,.2), Pane=(.25,.35,.4), Head=(1,.95,.8), Tail=(.8,.05,.03), Straw=(.7,.55,.25), Helmet=(.05,.05,.05), Scarf=(.5,.05,.04))
    for y,n in ((0,"SM_CarBody"),(-420,"SM_TownCar")):
        load(n,(0,y,0))
        for x in (106,-106):
            for q in (-1,1): load("SM_CarWheel",(x,y+60*q,32),rot=(0,0,0 if q>0 else 180))
    for n in ("SM_Rider","SM_RiderBody","SM_RiderHead"): load(n,(-22,-12,64))
    shot("car_side.png",(20,-330,120),(0,0,90),26); shot("car_side2.png",(0,640,130),(0,0,85),50); shot("car_front.png",(480,330,190),(0,0,80),50); shot("car_back.png",(-520,260,260),(0,0,90),50); shot("town.png",(480,-780,190),(0,-420,80),50); shot("town2.png",(-480,-780,220),(0,-420,80),50); shot("car_chase.png",(-560,0,260),(200,0,120),30); shot("car_driver.png",(230,-170,170),(0,-27,120),50)
elif MODE in ("scram", "stream"):
    k = MODE == "scram"; C.update(Paint=(.05,.2,.35) if k else (.5,.3,.08))
    load("SM_ScramBody" if k else "SM_StreamBody"); load("SM_ScramFork" if k else "SM_SportFork",(72,0,0))
    for n in ("SM_Rider","SM_RiderBody","SM_RiderHead") if k else ("SM_SportRider","SM_SportRiderBody"): load(n,(-22,0,42))
    for l in ((80,0,-10),(-68,0,-10)): load("SM_ScramWheel" if k else "SM_StreamWheel", l)
    shot(MODE+"_side.png",(20,420,70),(0,0,30)); shot(MODE+"_front.png",(330,240,120),(0,0,30)); shot(MODE+"_back.png",(-330,120,150),(0,0,30))
else:
    for i,(n,sz) in enumerate([("SM_Window",(214,17,159)),("SM_Shop",(119,16,199)),("SM_Balcony",(200,110,116)),("SM_AirCon",(70,50,56)),("SM_Barrel",(70,70,100)),("SM_Crate",(104,104,99)),("SM_Awning",(330,240,40)),("SM_Stall",(260,90,100)),("SM_WaterTank",(180,180,225))]):
        load(n,((i%5)*300,0,(i//5)*300),[v/100 for v in sz])
    load("SM_PersonJacket",(1200,0,308))
    load("SM_Truck",(400,-100,-330),(6.56,2.44,2.68)); load("SM_LampPost",(1050,0,-450),(.5,.5,.5)); shot("kit.png",(500,-2100,260),(600,0,20),44); shot("truck.png",(1150,-700,-150),(400,-100,-330),45)
