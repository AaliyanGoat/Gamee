# Gives the city's models coarser versions. Only the light picture (weak graphics chips) uses them: it draws step 1 everywhere.
# Letting Unreal pick a step for each copy by distance cost more in drawing calls than it saved.
# Run after import_art.py:  UnrealEditor-Cmd Gamee.uproject -ExecutePythonScript=<this file> -unattended  (needs the whole editor, not a commandlet)
import unreal
EAL = unreal.EditorAssetLibrary
SM = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
M = "/Game/StormRun/Meshes"
# Flags need their points to wave, leaves are single cards, and the bike and the four in the story are always looked at closely.
SKIP = ("SM_Flag", "SM_Tree", "SM_Ivy", "SM_Planter", "SM_Bike", "SM_Sidecar", "SM_Rider", "SM_Sport", "SM_Stream", "SM_Scram", "SM_CarBody", "SM_CarWheel", "SM_Wheel", "SM_Weather", "SM_PersonNell", "SM_PersonTomas", "SM_PersonKestrel", "SM_PersonEli")
# share of the triangles, and how much of the screen's height the model fills when it takes over
THINGS = [(1., 1.), (.5, .13), (.2, .05), (.07, .018)]
PEOPLE = [(1., 1.), (.5, .30), (.25, .16)]
FAR = [(1., 1.), (.5, .055), (.25, .028)]
for path in sorted(EAL.list_assets(M, recursive=False)):
    n = path.split("/")[-1].split(".")[0]
    a = EAL.load_asset(path)
    if not isinstance(a, unreal.StaticMesh): continue
    tris = a.get_num_triangles(0)
    steps = None if n.startswith(SKIP) or tris < 200 else (FAR if n.endswith("Far") else None if n.endswith("Tiny") else PEOPLE) if n.startswith("SM_Person") else THINGS
    if steps:
        o = unreal.StaticMeshReductionOptions(); o.auto_compute_lod_screen_size = False
        o.reduction_settings = [unreal.StaticMeshReductionSettings(percent_triangles=p, screen_size=s) for p, s in steps]
        SM.set_lods(a, o)
        EAL.save_asset(path, False)
    unreal.log("LODS %s %s" % (n, [a.get_num_triangles(i) for i in range(a.get_num_lods())]))
unreal.log("LODS done")
