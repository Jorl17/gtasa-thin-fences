# Thin Fences

With [Dynamic Locomotion](https://www.patreon.com/c/MrRealistic), CJ also climbs thin fences and the rims of flat roofs, and short drops look right.

An add-on for GTA San Andreas. It is part of [my custom GTA San Andreas mod set](https://github.com/Jorl17/gtasa-mods), the way in which I play the game. That repository lists all the parts.

## What you need

- GTA San Andreas **1.0 US** (`gta_sa.exe`). Other versions have other addresses, and Steam and Rockstar copies must be downgraded first.
- [Mod Loader](https://github.com/thelink2012/modloader) and an [ASI loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader).
- [Dynamic Locomotion](https://www.patreon.com/c/MrRealistic), the build of 4 December 2026.

## Install

1. Install everything under "What you need".
2. Build the add-on, see "Build". There are no ready builds here yet.
3. Close the game and put the `.asi` file into a new folder in `modloader`, for example `modloader/Thin Fences/`.
4. Start the game. The `.log` file next to the add-on says whether it works. To remove the add-on, delete the file again.

I install my own setup with [App Recipes](https://github.com/Jorl17/app-recipes), my personal tool that puts a whole modded game together from a recipe. You do not need it for this add-on.

## How it works

AppRecipes.ThinFences.asi 1.5.0: makes jumps at fences and roofs and short drops work with Dynamic Locomotion, in GTA San Andreas 1.0 US.

- The collision of some fences, for example around the trailer park in Angel Pine, is a sheet without thickness. Dynamic Locomotion
  finds the face of an obstacle, and then looks straight down at five places behind the face for its top. A sheet has no top. When
  nothing is found 4 cm behind the face, we follow the sheet upwards to its edge and use that.
- The game returns the same normal for both sides of a sheet, and Dynamic Locomotion ignores a face with a normal that points away
  from CJ. We turn that normal around, so both sides work.
  The same for a floor or roof with a normal that points down, which some models of the game have too.
- A jump that is pressed early waits until the obstacle is within reach, but the obstacle was only looked for up to 0.4 m past that.
  We look as far as he can run in the time that a jump may wait.
- When he is stuck in a jump, Dynamic Locomotion gives him more speed in every frame, up to 35 m/s. The game hurts someone who lands
  with more than 12.5 m/s. We limit the speed over the ground in a jump. The speed upwards has a limit for the same reason: when his
  legs were stuck at the edge of a roof, the jump threw him 2 m into the air as soon as they came free.
- A climb at an angle carries him sideways. Next to a corner he ended up beside the obstacle, holding on to nothing. We work out where
  the climb ends, and without a floor there he only jumps.
- When he held on to a car that drove away, he stayed behind, holding on to nothing. Now he moves with the car. From 10 m/s it throws him
  off, with the speed of the car.
- With a gap between him and a wall, he walked through the air to the wall and climbed. Now he jumps over the gap and grabs the edge.
- In the air he only grabs an edge with room on top. The low rim around a flat roof counts as a thin wall without room, even when
  the roof is just behind it. We mark such an edge as one with room, for a climb from the ground too.
- Indoors, the floor of an attic counted as the top of the wall, and he climbed through the ceiling. An edge counts only when there is a
  free way to it.
- When he walks off something low, he had the animation of a real fall. He has the one of a hop down now.

Dynamic Locomotion has messages about its decisions that it sends nowhere. We put them in our log.

## Addresses

What we read, call or change in `gta_sa.exe` 1.0 US, with the names from the source:

| Address | Name | |
|---|---|---|
| `0x53E981` | `GAME_PROCESS_CALL` | in Idle: call CGame::Process |

## Build

`sh build.sh`, with the `bin` folder of [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (i686) in `PATH`.

Tests: `test_ceilings.c`, `test_thin_fences.c`. The comment at the top of each one says how to run it.

## Licence

GNU General Public License, version 3, see [LICENSE](LICENSE). GTA San Andreas belongs to Rockstar Games, and the other mods to their authors. This project has no connection to them.
