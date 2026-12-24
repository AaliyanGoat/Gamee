# Storm Run

A third-person motorcycle delivery game made in Unreal Engine 5.8. Carry fragile cargo through a crowded industrial city, outrun the storm and light the beacon.

- Ten deliveries, with stars and saved best results. Five are special jobs: hand parcels over at gates, race a rival, outrun a storm wall, keep a pressure lamp alight, and a finale that mixes them.
- Free ride: one open district of seven joined streets with no storm and no clock. Ten people have small jobs, twenty parcels are hidden about, and there are ramps, traffic, snow at the sidings and rain by the harbour. A map shows the way.
- Every delivery has its own road through nine districts, among them a harbour, railway sidings, a quarry and a lantern-lit alley, and each one opens differently.
- Barriers that move: trains, swinging crane loads, falling rock, rolling barrels, trucks pulling out and a collapsing chimney, as well as road works, wrecks, pipes and barricades. A warning comes up before each one.
- Crashes that hurt: hard knocks throw the bike about and damage it. A battered bike is slower, smokes, pulls to one side and can be wrecked. Repair crates mend it.
- Two bikes: a steady sidecar and a faster sport bike you earn.
- A garage: deliveries pay coins for engine, tyre, padding and tank upgrades, paint and helmets.
- Wind everywhere outdoors, rain in some districts and heavy snow in others. Rain and snow cut your grip, and gusts push you sideways.
- A boost, charged by near misses, jumps, drifts and riding in the slipstream of trucks. Spend it on speed or on slowing time.
- Air tricks off the ramps: superman, whip and backflip. Finish the trick before you land, or it hurts.
- A perfect start if you set off with the needle in the gold, low beams to duck under, and lightning that marks the road before it strikes.
- Raiders on six of the deliveries, who come up alongside and swing at you. Steer into them to knock them down, brake to let them miss, or lead them into something solid.
- A ghost of your best ride to race against, one for each bike on every delivery. It can be turned off in the settings.
- Hints that explain each move the first time it is useful, for keyboard or gamepad.
- Three bonus challenges on every delivery, each paying coins once.
- Stunt combos, repair crates and boost cans on the road, and a horn that makes people and trucks give way.

![The lit beacon](docs/beacon.png)
![The market street](docs/street.png)
![Lightning strikes ahead of the bike](docs/lightning.png)
![A whip off a quarry ramp](docs/whip.png)

## Controls

| Key | Action |
|---|---|
| W / S | Ride and brake |
| A / D | Steer |
| Space | Drift; in the air, superman |
| Space + A / D | In the air: whip |
| Space + S | In the air: backflip |
| C | Duck: under beams, faster and steadier in wind, but slower to turn |
| Shift | Boost, once the bar is gold |
| Ctrl | Slow time, using the boost |
| H | Horn |
| E | Light the beacon; in free ride, take a job |
| Q | In free ride, give up a job |
| R | Reset |
| P or Esc | Pause |

## Opening the project

You need Windows, Unreal Engine 5.8, Visual Studio with C++ game development tools, and Git LFS.

1. Run `git lfs install`, then clone the repository.
2. Open `Gamee.uproject` and choose **Yes** when Unreal offers to build the missing modules.
3. Open `/Game/StormRun/Maps/L_StormRun` and press **Play**.

## How it is made

- `Source/Gamee`: the game in C++. The city, crowd, traffic and beacon are built in code when the level loads.
- `Tools`: Python scripts that generate the Storm Run models, textures and sounds with Blender 5.3 and import them into Unreal. Their output is in `Tools/art`.
- `Content/StormRun`: the imported results. Change the scripts rather than these files, or the next import will overwrite your edits.
- `Tools/make_heads.py` and `Tools/people_body.py`: build the people and the rider from the [MakeHuman](https://static.makehumancommunity.org/) base body, skins and clothes, which are released under CC0. The top of the script says which files it needs. They are not included here; the finished people are.
