# Creates the shared material and the playable level. Safe to run again.
import unreal
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
MAT, MAP = "/Game/StormRun/Materials/M_Flat", "/Game/StormRun/Maps/L_StormRun"

if not EAL.does_asset_exist(MAT):
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_Flat", "/Game/StormRun/Materials", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_instanced_static_meshes", True)
    node = lambda c, x, y: MEL.create_material_expression(m, c, x, y)
    color = node(unreal.MaterialExpressionVectorParameter, -800, 0)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(.3, .3, .3, 1))
    rough = node(unreal.MaterialExpressionScalarParameter, -400, 250)
    rough.set_editor_property("parameter_name", "Rough")
    rough.set_editor_property("default_value", .8)
    glow = node(unreal.MaterialExpressionScalarParameter, -800, 350)
    glow.set_editor_property("parameter_name", "Emissive")
    rnd = node(unreal.MaterialExpressionPerInstanceRandom, -1000, 150)
    lerp = node(unreal.MaterialExpressionLinearInterpolate, -800, 150)
    lerp.set_editor_property("const_a", .7)
    lerp.set_editor_property("const_b", 1.25)
    MEL.connect_material_expressions(rnd, "", lerp, "Alpha")
    base = node(unreal.MaterialExpressionMultiply, -500, 0)
    MEL.connect_material_expressions(color, "", base, "A")
    MEL.connect_material_expressions(lerp, "", base, "B")
    em = node(unreal.MaterialExpressionMultiply, -500, 350)
    MEL.connect_material_expressions(color, "", em, "A")
    MEL.connect_material_expressions(glow, "", em, "B")
    MEL.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(m)
    EAL.save_asset(MAT)

if not EAL.does_asset_exist(MAP):
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).new_level(MAP)
    spawn = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class
    spawn(unreal.StormWorld, unreal.Vector(0, 0, 0)).set_actor_label("StormWorld")
    spawn(unreal.PlayerStart, unreal.Vector(1200, 0, 60)).set_actor_label("PlayerStart")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    world.get_world_settings().set_editor_property("default_game_mode", unreal.StormGameMode)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
unreal.log("STORM setup done: material %s, map %s" % (EAL.does_asset_exist(MAT), EAL.does_asset_exist(MAP)))
