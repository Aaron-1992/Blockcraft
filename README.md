# Blockcraft

A voxel sandbox with a world worth getting lost in, written from scratch in C++20 and OpenGL 4.5. Original code, original
textures, no assets of any other game.

![Stone pillars above a river](assets/title.jpg)

## Playing

Windows 10 or later, 64 bit, a graphics card with OpenGL 4.5 (any from about 2014 on). Unpack the zip, start
`Blockcraft.exe`.

| | |
|---|---|
| Walk, look | `W` `A` `S` `D`, mouse |
| Jump, swim up; sneak, dive; sprint | `Space`; `Shift`; `Ctrl` or `W` twice |
| Dig; use or place; pick a block | left; right; middle mouse button |
| Fly (creative) | `Space` twice |
| Inventory, drop | `E`, `Q` |
| Picture; camera; hide the interface; technical details | `F2`; `F5`; `F1`; `F3` |

All keys can be changed under *Settings*. Worlds, settings, pictures and the log are kept in `%APPDATA%\Blockcraft`
(Linux: `~/.local/share/blockcraft`).

## How the world is made

Nothing is a height map of stacked noise. Every world is a planet, simulated once when it is made (`src/worldgen/atlas.cpp`):
plates drift and collide, ranges rise where they meet, rivers cut them down and carry the rubble away, wind brings rain from
the sea and leaves deserts behind the mountains. The page for a new world shows the map while it forms.

Everything finer is worked out block by block from that map (`terrain`, `biome`, `geology`, `caves`, `trees`, `flora`):

- **Land**: gullies that branch like real ones, rivers from spring to sea, lakes, dunes, mesas, slot canyons, karst towers,
  sinkholes, crevasses, sea stacks, atolls, craters, volcanoes, floating islands; 37 land biomes that follow the climate.
- **Rock**: six provinces with their own layers, folds and ores.
- **Caves** that widen with depth and end in *the Deep*, a second landscape with five kinds of regions.
- **Trees** that grow branch by branch: 24 kinds, no two alike.

## How it stays fast

- Making, lighting and meshing chunks runs on all processor cores but the one that draws; that one never waits for them.
- Everything is drawn with a handful of calls (multi draw indirect); a block's side takes 32 bytes, nothing is sent twice.
- What lies behind other land is left out: the graphics card finds out by itself, in the same frame (`src/render/occlusion.h`).
- Shadow maps are kept and only drawn again when the sun, the player or a block has moved.
- Beyond the loaded chunks, land is drawn straight from the terrain functions, coarser with the distance, out to 8 kilometres.
- *Quality* starts with a guess from the name of the graphics card and goes down by itself when that was too much.

`F3` shows how long each part of a frame takes.

## Building

CMake 3.21 or later and any recent compiler (MSVC 2022, GCC 12, Clang 16):

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Windows from Linux or macOS, with `pip install ziglang ninja`: add `-G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/windows-zig.cmake`.
`python3 tools/package.py build/Blockcraft.exe Blockcraft.zip` packs what players need.

| Folder | |
|---|---|
| `src/core` | mathematics, noise, jobs, files |
| `src/worldgen` | from the planet to the last blade of grass |
| `src/world` | blocks, chunks, light, meshes, storage |
| `src/game` | rules, player, creatures, recipes, saves |
| `src/render`, `assets/shaders` | deferred renderer, distant land, sky, particles |
| `src/ui`, `src/audio`, `src/platform` | menus, sound, window |
| `tools` | `worldmap` (maps of a world), the makers of textures and sounds, checks |
| `android-pe` | the separate Android edition, in Java |

`bc_tests` checks the parts that need no graphics card. `Blockcraft --script FILE --headless` plays a list of commands and
takes pictures; `src/ui/script.h` explains them.

## Textures

16 x 16 pixels, each with a normal and a specular map in the [labPBR 1.3](https://shaderlabs.org/wiki/LabPBR_Material_Standard)
format, so resource packs made for shaders can be dropped into `assets/textures`. All are sculpted by the code in
`tools/textures`: a surface is modelled at 128 x 128 with height, gloss and metal, then reduced, so that colour, relief and
shine always agree. `python3 tools/textures/make.py` makes them again.

## Credits

[GLFW](https://www.glfw.org) (zlib licence), [miniaudio](https://miniaud.io), [stb](https://github.com/nothings/stb) and
[glad](https://glad.dav1d.de) (public domain). Sounds and music are recordings released under CC0; their authors are listed in
`assets/sounds/CREDITS.txt`.
