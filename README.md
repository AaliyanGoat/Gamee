# Storm Run

A third-person motorcycle delivery game made in Unreal Engine 5.8. Carry fragile cargo through a crowded industrial city, outrun the storm and light the beacon.

- Ten deliveries, with stars and saved best results. Only the first is open at the start, and each one won opens the next. They climb from a short, easy ride with one barrier to a long one with sixteen. Five are special jobs: hand parcels over at gates, race a rival, outrun a storm wall, keep a pressure lamp alight, and a finale that mixes them.
- Free ride: a whole city of twenty-seven joined streets, from tight back lanes to a grand avenue with tram rails. Twenty people have small jobs or want a race, thirty parcels are hidden about, and there are ramps, traffic, snow at the sidings and rain by the harbour. A small map follows you and M opens the whole city.
- Street races against three rivals, with a countdown, a place on the road and prize money. One is only run after dark.
- Day and night in free ride: the sun crosses the sky, sets, and the lamps and windows come on. The game remembers what time it was.
- Storms in free ride: every few minutes the siren goes and one rolls in from the harbour. Race to a light tower and light it to turn the storm away, wait under a roof, or stay out among the lightning. Lighting all four towers pays a big bonus.
- A story about a lost courier. The sidecar belonged to Eli, the son of Nell at the depot, who took a boat out on the night the beacon failed. Tomas keeps the light, and Kestrel knows more about that night than she says. Short subtitled scenes play before and after each delivery, two films tell what happened, and three times you choose what to say. Every scene can be skipped.
- Eli's notebook: one page turns up on each delivery, and can be read again from the title screen.
- A city that wakes up: each delivery brings one street of free ride back to life, with more lamps, lit windows and people, and new races open as you win.
- An opening film, played live in the city, with its own music. Any key skips it.
- Music that follows the ride: calm while you roam, driving on a job, and darker as the storm closes in. It has its own volume in the settings.
- Every delivery has its own road through nine districts, among them a harbour, railway sidings, a quarry and a lantern-lit alley, and each one opens differently.
- Barriers that move: trains, swinging crane loads, falling rock, rolling barrels, trucks pulling out and a collapsing chimney, as well as road works, wrecks, pipes and barricades. A warning comes up before each one.
- Crashes that hurt: hard knocks throw the bike about and damage it. A battered bike is slower, smokes, pulls to one side and can be wrecked. Repair crates mend it.
- Handling with weight: tyres that share their grip between braking and turning and slide when asked for too much, springs that dive, squat and take the landings, rougher ground on broken stone, and a rider who goes over the bars in a wreck.
- Four bikes: a steady sidecar, a fast sport bike, a scrambler that holds on in rain and snow, and a streamliner that is the quickest of all.
- A 1930s delivery car: heavier and steadier, it shrugs off knocks and wind and pays 30% more for the bigger load, but it is wide, turns slowly, does no tricks and cannot duck under a beam. Town cars like it share the streets with the trucks.
- A garage: deliveries pay coins for engine, tyre, padding and tank upgrades, paint and helmets.
- Wind everywhere outdoors, rain in some districts and heavy snow in others. Rain and snow cut your grip, and gusts push you sideways.
- A boost, charged by near misses, jumps, drifts and riding in the slipstream of trucks, where there is no wind to push against and the bike runs faster. Spend it on speed or on slowing time.
- Tyres that share their grip between pulling, stopping and turning. The bike runs a little wide when pushed too hard, turns in tighter on the brakes, and hangs in a slide when the back wheel is locked. Puddles are slippery just where they are drawn, passing trucks push and pull, and each of the five machines lands in its own way.
- Air tricks off the ramps: superman, whip and backflip. Finish the trick before you land, or it hurts.
- A perfect start if you set off with the needle in the gold, low beams to duck under, and lightning that marks the road before it strikes.
- Raiders on six of the deliveries, who come up alongside and swing at you. Steer into them to knock them down, brake to let them miss, or lead them into something solid.
- A ghost of your best ride to race against, one for each bike or car on every delivery. It can be turned off in the settings.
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
| M | In free ride, the city map |
| R | Reset |
| Space or Esc | In a story scene: next line, skip the scene |
| Left and Right, or 1 and 2 | In a story scene: choose what to say |
| P or Esc | Pause |

### Graphics for every computer

The game picks its own graphics. Computers with a real graphics card start with the full picture, and laptops without one start with a lighter one that aims for 60 frames a second. It then watches how the ride runs, draws less or more to suit, and remembers the result. You can choose a level yourself under **Settings > Graphics**; `AUTO` hands the choice back.

### Phones (in progress)

There is no Android download yet. The game has touch controls and lighter graphics for phones, tried so far only on a PC: drag on the left to steer, use the buttons on the right, and tap through menus and scenes. It lowers its own detail to aim for 60 frames a second. Start the game with `-StormPhone` to try it with a mouse. `Tools/build_android.ps1` is meant to build it, and needs Unreal's Android component, but has not been run to the end yet.

## Opening the project

You need Windows, Unreal Engine 5.8, Visual Studio with C++ game development tools, and Git LFS.

1. Run `git lfs install`, then clone the repository.
2. Open `Gamee.uproject` and choose **Yes** when Unreal offers to build the missing modules.
3. Open `/Game/StormRun/Maps/L_StormRun` and press **Play**.

## Making the Windows game

In Unreal choose **Platforms > Windows > Package Project**, or run `RunUAT.bat BuildCookRun -project=<path to Gamee.uproject> -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -archive -archivedirectory=<folder>`. The first time takes long, because Unreal prepares all its graphics code.

## How it is made

- `Source/Gamee`: the game in C++. The city, crowd, traffic and beacon are built in code when the level loads.
- `Tools`: Python scripts that generate the Storm Run models, textures and sounds with Blender 5.3 and import them into Unreal. Their output is in `Tools/art`.
- `Tools/make_bikes.py`: models the scrambler and the streamliner with the parts in `make_models.py`.
- `Tools/make_car.py`: models the delivery car and the town car the same way.
- `Tools/make_green.py`: grows the street trees, ivy and window boxes.
- `Tools/make_music.py`: writes all the music and the siren from scratch, note by note. `Tools/make_icon.py` draws the icon.
- `Tools/make_engines.py`: writes the engine sounds, a low and a high loop for each kind of motor, which the game blends as the revs climb.
- `Tools/make_story.py`: writes the music of the story scenes and both films. `Tools/make_boat.py` models the boats and the lantern.
- `Content/StormRun`: the imported results. Change the scripts rather than these files, or the next import will overwrite your edits.
- `Tools/make_surfaces.py`: turns scanned brick, plaster, cobbles, paving, concrete, wood, cloth and metal from [ambientCG](https://ambientcg.com/), released under CC0, into the city's surfaces. The scans are not included here; the finished textures are.
- `Tools/make_heads.py` and `Tools/people_body.py`: build the people and the rider from the [MakeHuman](https://static.makehumancommunity.org/) base body, skins and clothes, which are released under CC0. The top of the script says which files it needs. They are not included here; the finished people are. Nell, Tomas, Kestrel and Eli have a head each; blinks, talking, smiles and sad looks are stored in the models and moved in the shader.
