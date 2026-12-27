# Thin Fences

Improves climbing and jumping with [Dynamic Locomotion](https://www.patreon.com/c/MrRealistic). CJ can also climb thin fences and the low rims of flat roofs, jumps over a gap to a wall, holds on to a car that drives, and no longer climbs through ceilings.

This is one part of [my custom GTA San Andreas mod set](https://github.com/Jorl17/gtasa-mods), the way in which I play the game.

## What you need

- GTA San Andreas **1.0 US** (`gta_sa.exe`). If you have the Steam or the Rockstar version, downgrade it to 1.0 US first.
- [Mod Loader](https://github.com/thelink2012/modloader) and an [ASI loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader).
- [Dynamic Locomotion](https://www.patreon.com/c/MrRealistic), the build of 4 December 2026.
- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), to build the add-on. There is no finished file to download yet.

## Install

1. Install everything under "What you need".
2. Download this repository and build the add-on, see [Build and tests](#build-and-tests). You get the file `AppRecipes.ThinFences.asi`.
3. Close the game. Make a new folder in `modloader`, for example `modloader/Thin Fences`, and copy `AppRecipes.ThinFences.asi` into it.
4. Start the game and load a save. Then open `AppRecipes.ThinFences.log`, which is in the same folder. The line `1.5.0 on.` means that the add-on works.

To remove the add-on, delete that folder.

I normally install my whole game with [App Recipes](https://github.com/Jorl17/app-recipes), my personal installer. You do not need it here.

## How it works

We change [Dynamic Locomotion](https://www.patreon.com/c/MrRealistic) in memory, only in the build that is listed above. These are the problems and what we do about them.

**Climbing**

- **Thin fences.** Some fences, for example around the trailer park in Angel Pine, are a sheet without thickness. The mod finds the face of an obstacle and then looks straight down behind it for the top, but a sheet has no top. When nothing is found 4 cm behind the face, we follow the sheet up to its edge.
- **The other side of a fence.** The game returns the same direction for both sides of a sheet, and the mod ignores a face that points away from CJ. We turn the direction around. We do the same for floors and roofs that point down.
- **Rims of flat roofs.** A low rim counts as a thin wall without room on top, even when the roof is just behind it. We mark such an edge as one with room.
- **Corners.** A climb at an angle moves CJ sideways, so next to a corner he could end up beside the obstacle. We calculate where the climb ends. When there is no floor, he only jumps.
- **Ceilings.** Indoors, the floor of an attic could count as the top of a wall. An edge counts only when there is a free way to it.
- **Cars.** When a car drove away, CJ stayed behind in the air. He now moves with the car, and from 10 m/s it throws him off.

**Jumping**

- **Early jumps.** A jump that you press early waits until the obstacle is within reach, but the mod looked only 0.4 m further than that. We look as far as he can run in that time.
- **Gaps.** With a gap before a wall, CJ walked through the air. He now jumps over the gap and grabs the edge.
- **Speed.** When CJ is stuck in a jump, the mod gives him more speed in every frame, up to 35 m/s. He is hurt when he lands with more than 12.5 m/s, and he could be thrown 2 m into the air. We limit the speed over the ground and upwards.
- **Short drops.** When he walks off something low, he now has the animation of a hop and not that of a fall.

[Dynamic Locomotion](https://www.patreon.com/c/MrRealistic) also creates messages about its decisions that are normally not written anywhere. We write them to our log.

### Addresses in gta_sa.exe 1.0 US

We read, call or change these addresses:

| Address | Name in the source | What it is |
|---|---|---|
| `0x53E981` | `GAME_PROCESS_CALL` | in Idle: call CGame::Process |
| `0x56BA00` | `LINE_OF_SIGHT` | CWorld::ProcessLineOfSight |
| `0xB74494` | `VEHICLE_POOL` | the list of vehicles |
| `0xB7CD98` | `PLAYER` | CWorld::Players[0].m_pPed |

### Offsets in DynamicLocomotion.asi of 4 December 2026

The offsets count from the start of the loaded file:

| Address | Name in the source | What it is |
|---|---|---|
| `0x4E90` | `FIND_LEDGE` | SAWorld::FindLedge, finds an edge from the ground |
| `0x4F05` | `LOOK_AHEAD_LOAD` | in FindLedge: how far to look past the reach |
| `0x57FB` | `TOP_CALL` | in FindLedge: looks for the top of an obstacle |
| `0x68D0` | `FIND_GRAB` | SAWorld::FindGrab, finds an edge in the air |
| `0xC166` | `POSITION_CALL` | sets the position of CJ while he climbs or holds on |
| `0xC17D` | `HEADING_CALL` | the same for his direction |
| `0xC209` | `SPEED_CALL` | in OnPlayerAnimUpdated: the speed in a jump |
| `0x1FFD0` | `FALL` | Traversal::Fall, starts a fall |
| `0x634DC` | `JUMP_STATE` | 0 when CJ does not jump, climb or land |
| `0x634F8` | `MESSAGES` | the function that gets the messages |
| `0x6433C` | `JUMP_BUFFER` | how long a jump may wait, in seconds |

## Build and tests

Put the `bin` folder of [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) in `PATH` and run this in a shell such as [Git Bash](https://git-scm.com/downloads):

    sh build.sh

`build.sh` builds the add-on and both tests.

The tests cannot run from this repository alone. Both use your own `DynamicLocomotion.asi`, but they also need data that is not here:

- `test_thin_fences.exe <DynamicLocomotion.asi> <fence.txt> <settings.bin>` checks climbs over the fence of the trailer park from both sides. `fence.txt` contains the collision of that fence, and `settings.bin` contains the settings of the mod, copied from its memory while the game ran.
- `test_ceilings.exe <gta_sa.exe> <DynamicLocomotion.asi> <settings.bin> <rooms.bin>` looks for climbs through ceilings. `export_rooms.py` writes `rooms.bin`. For this, this folder must be in your copy of [Walk-in Rooms](https://github.com/Jorl17/gtasa-walk-in-rooms), next to its folder `walk-in-rooms`, with the rooms already built.

## Licence

GNU General Public License, version 3, see [LICENSE](LICENSE). GTA San Andreas belongs to Rockstar Games, and the other mods belong to their authors. This project has no connection to them.
