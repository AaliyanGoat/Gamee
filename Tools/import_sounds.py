# Imports Tools/art/snd into /Game/StormRun/Sounds. Safe to run again.
import unreal, os, glob
D = "/Game/StormRun/Sounds"; LOOPS = {"S_TwinLow", "S_TwinHigh", "S_FourLow", "S_FourHigh", "S_CarLow", "S_CarHigh", "S_Heart", "S_Truck", "S_Wind", "S_Storm", "S_Crowd", "S_Foundry", "S_Skid", "S_Rain", "S_RideCalm", "S_RideDrive", "S_RideStorm"}
files = sorted(glob.glob("C:/UnrealProjects/Gamee/Tools/art/snd/*.wav")); tasks = []
# Only what is new or changed since it was last imported
def made(f): return D.replace("/Game", "C:/UnrealProjects/Gamee/Content") + "/" + os.path.basename(f)[:-4] + ".uasset"
files = [f for f in files if not os.path.exists(made(f)) or os.path.getmtime(f) > os.path.getmtime(made(f))]
for f in files:
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f, destination_path=D, automated=True, replace_existing=True, save=False).items(): t.set_editor_property(k, v)
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for f in files:
    n = os.path.basename(f)[:-4]; a = unreal.EditorAssetLibrary.load_asset(D + "/" + n)
    a.set_editor_property("looping", n in LOOPS)
    if n in LOOPS: a.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
    unreal.EditorAssetLibrary.save_asset(D + "/" + n, False)
    unreal.log("SND %s %.1fs loop=%s" % (n, a.get_editor_property("duration"), a.get_editor_property("looping")))
unreal.log("SND done")
