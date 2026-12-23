# Storm Run

A third-person sidecar motorcycle game made in Unreal Engine 5.8. Carry fragile lamp glass through a dusty industrial city, outrun the storm and light the beacon.

![The lit beacon](docs/beacon.png)
![The market street](docs/street.png)

## Controls

| Key | Action |
|---|---|
| W / S | Ride and brake |
| A / D | Steer |
| Space | Handbrake |
| E | Light the beacon |
| R | Reset |

## Opening the project

You need Windows, Unreal Engine 5.8, Visual Studio with C++ game development tools, and Git LFS.

1. Run `git lfs install`, then clone the repository.
2. Open `Gamee.uproject` and choose **Yes** when Unreal offers to build the missing modules.
3. Open `/Game/StormRun/Maps/L_StormRun` and press **Play**.

## How it is made

- `Source/Gamee`: the game in C++. The city, crowd, traffic and beacon are built in code when the level loads.
- `Tools`: Python scripts that generate the Storm Run models, textures and sounds with Blender 5.3 and import them into Unreal. Their output is in `Tools/art`.
- `Content/StormRun`: the imported results. Change the scripts rather than these files, or the next import will overwrite your edits.
