# Blockcraft – developer guide

Blockcraft is a Minecraft-Java-1.12-style voxel sandbox written in **Java 21 + LWJGL 3 (GLFW + OpenGL)**.
Textures, models, terrain generation and physics are all generated in code; the only resource file is `font.bin`.

## Repository layout

| Path | What it is |
|---|---|
| `src/bc/*.java` | The game (package `bc`). `Game` = main loop, input, interaction; `World`/`Chunk`/`Gen`/`Structs` = world; `Blocks`/`Items`/`Recipes` = data tables; `Mobs`/`MobRender`; `Renderer`/`Mesher`/`Lod`/`Shaders`/`ShaderSrc`/`Tex`/`TexExtra`/`Gui` = rendering; `Weather`/`WeatherFx` = weather (3.8); `Skins`/`PlayerModel` = skins (3.9); `Trees` = falling trees, `Disasters`/`DisasterFx` = tornadoes, earthquakes, meteors (3.10). |
| `res/` | Files placed in the jar root (`font.bin`). |
| `libs/lwjgl-bundle.jar` | LWJGL classes **and** their Windows/Linux natives, extracted unchanged from the 3.5 jar. |
| `launcher/launch4j-stub.bin` | The 69 KB Launch4j launcher. **`Blockcraft.exe` = this stub + the jar appended** (Java opens the exe as a zip). |
| `package/` | `README.txt` and `Blockcraft-debug.bat` that ship next to the exe. |
| `Blockcraft-1.12-UPDATE3.5-windows.zip` | The last build produced before the source moved here. Used as the *base kit*: it holds the bundled Windows JRE (Temurin 21) that `--full` builds re-use. |
| `tools/` | `bootstrap.py` (get a compiler), `build.py`, `test.py`. |
| `test/bc/` | Headless tests in package `bc` (so they can see package-private members): `GameTests` (game logic), `Equivalence` (fingerprints vs the 3.5 jar), `TexSheet` (renders the procedural textures to a PNG for review). `test/equivalence-allowed.txt` lists the fingerprints that are *allowed* to differ from 3.5. |
| `.github/workflows/` | `ci.yml` (javac build + all tests on every push to `arena/**`), `visual.yml` (real game under Xvfb + Mesa software OpenGL, screenshots; trigger by editing `ci/visual-trigger.txt`, its first line selects scenes). |
| `releases/` | Output of `build.py --patch/--full` (the files the owner downloads). |

## Build

```
python3 tools/build.py             # -> build/blockcraft.jar, build/Blockcraft.exe
python3 tools/build.py --patch     # + releases/Blockcraft-UPDATE<ver>-patch.zip  (~6 MB, no JRE inside)
python3 tools/build.py --full      # + releases/Blockcraft-1.12-UPDATE<ver>-windows.zip (~55 MB, with JRE)
```

* The version comes from `Game.TITLE_STR` ("... Update 3.18"). Bump it, update `package/README.txt`, build.
* No JDK needed: `tools/bootstrap.py` fetches a Java runtime (PyPI `jdk4py`) and the Eclipse compiler ECJ (npm
  `@vscjava/java-language-server`) and compiles against the *Windows JRE's own class library*, so you cannot
  accidentally use an API newer than Java 21. If `javac` (JDK 21+) is on PATH it is used instead.
* **Gotcha:** `Blockcraft.exe` has the jar *embedded*. Replacing only `blockcraft.jar` next to an old exe changes
  nothing for people who start the exe. The build therefore always rebuilds the exe (stub + jar).
* Local test run of the real game needs a display + OpenGL 2.1; on a headless box use Xvfb + Mesa llvmpipe, e.g.
  `xvfb-run -a java -Dbc.auto=1 -Dbc.cam=0,90,0,0,20 -Dbc.shot=120 -jar build/blockcraft.jar`
  (`bc.*` system properties are the built-in screenshot/test hooks – see `Game.autoTest()`).

## Tests

```
python3 tools/runtests.py equivalence   # fingerprints terrain/lighting/physics/crafting/simulation/meshing vs the ORIGINAL 3.5 jar
python3 tools/runtests.py unit          # test/bc/GameTests.java + Tests37 .. 312 / TestsFall / TestsDisasters: ~880,000 checks of the game logic, no GPU needed
python3 tools/runtests.py               # both (this is what CI runs)
```

`GameTests` builds a real `Game` + flat `World` + `Player` without OpenGL (`Game.rend` is null; `Game.meshNow()` is the
null-safe seam) and drives the same methods the mouse and keyboard reach: `useSpecial`, `useBlock`, `placeBlock`,
`breakBlock`, `interact`, `useOnMob`, `World.tick`, `Player.tick`, `Mobs.tickMob`, `Mobs.blast`, save/load ...
Remember that every `newGame()` re-seeds its RNGs identically - reuse one game when a test needs many different rolls.

`Equivalence` proves that the code you did *not* touch still behaves exactly like the shipped 3.5 build: it prints
"label = value" fingerprints (4 seeds of terrain, the threaded world+lighting pipeline, spawn search, 6000 collision
trials, crafting lookups, a 600-tick fluid/sand/TNT simulation, chunk meshing of terrain and of every block id,
every procedural texture, every static table) for the old jar and for the freshly built classes and compares them
key by key. A value that changed on purpose must be listed in `test/equivalence-allowed.txt`; brand-new
fingerprints are always accepted; anything else is a regression.

`runtests.py equivalence` also runs a **strict pass**: with `-Dbc.noextras=true` (switches off the one worldgen addition since 3.5,
`Gen.plantShoreAndPatches` = shore sugar cane + pumpkin patches) the `gen`, `world`, `tick` and `mesh terrain` fingerprints must be
*identical* to the 3.5 jar - proof that the extras are purely additive and that nothing else in terrain generation changed. New
worldgen features must keep working that way: use their own `Random` stream (never the shared chunk RNG) and put the whole pass behind
`Gen.extras`. `Tests37.worldgen` additionally checks cell by cell that only cane / pumpkins were added, only into air.

**What is NOT covered headless:** everything that calls OpenGL (`Renderer`, `Shaders`, `Gui` drawing, `MobRender`
drawing, `Lod` upload). That is what the *Visual* workflow is for.

### Visual workflow (headless OpenGL on GitHub)

Edit `ci/visual-trigger.txt` (first line = comma separated scene names from `tools/shots.py`, or `all`; an optional second line
`jar=build` tests the freshly built jar instead of the newest committed `releases/*-patch.zip`) and push:
GitHub runs the real game under Xvfb with Mesa llvmpipe, the scenes use the game's own `-Dbc.*` hooks (below), and
side-by-side JPEGs + `report.md` (with timings) are committed to `ci-results/shots/` on the same branch.
Scenes marked *only new* run with the new jar only; the others also run the original 3.5 jar (`ref`) for an A/B picture.
Logs cannot be downloaded in the assistant sandbox, so workflows copy what matters into *annotations*
(`tools/ci_annotate.py`) which are readable through `gh api repos/<o>/<r>/check-runs/<job id>/annotations`.

### Windows smoke workflow

`windows-smoke.yml` (trigger: edit `ci/windows-trigger.txt`) takes the committed `releases/*-patch.zip`, installs it over the 3.5 base
zip like a player, adds Mesa's `opengl32.dll`/`libgallium_wgl.dll` next to the bundled `javaw.exe` (GitHub's Windows machines have no GPU)
and runs the real `Blockcraft.exe`; screenshots and logs land in `ci-results/windows/`. Gotcha: the Launch4j stub probes `java -version`
and **hangs on a long `JAVA_TOOL_OPTIONS`** (888 characters already did; `win_smoke.py` switches at 600), so scenes with long `-Dbc.*` values are started with `jre\bin\java.exe -jar Blockcraft.exe`
instead (the exe is a jar with a stub in front). Both visual workflows test the *committed* release zip, not a fresh build.

### Built-in test hooks (`Game.autoTest`, system properties)

`-Dbc.auto=1` starts a world and exits after one screenshot (`~/.blockcraft112/screenshots`). Useful companions:
`bc.seed`, `bc.mode`, `bc.rd` (render distance), `bc.lod`, `bc.shaders=false`, `bc.cam=x,y,z,yaw,pitch`, `bc.time`,
`bc.shot=<frame>`, `bc.set=x,y,z,id;...` (place blocks at frame 70), `bc.summon=pig,baby:cow,sheared:sheep,...` (with `bc.summonDist`, `bc.summonDy` for close-ups),
`bc.inv=creative|craft|player|furnace|chest` with `bc.page`, `bc.tnt=x,y,z`, `bc.kit`, `bc.hold=<id>`, `bc.title=<screen>`,
`bc.fire=off` (freezes fires: they neither spread nor burn out - for screenshots).
Weather hooks (3.8): `bc.weather=calm|clear|rain|thunder|cell:dx,dz,radius` (a storm cell placed relative to the player; the sky is otherwise calm),
`bc.wtime=<weather ticks>`, `bc.lightning=off` (no random lightning), `bc.bolt=dx,dz` (a fresh bolt every frame near the shot, so the screenshot
catches the first stroke), `bc.biome=<id>` (all loaded chunks get this biome, e.g. 5 = ice plains = snow).

Skin hooks (3.9): `bc.view=0|1|2` (first person / behind / in front), `bc.skin=demo|<file in the skins folder>` (`demo` = a built-in
slim-armed test skin), `bc.emptyhand=1` (first-person arm), `bc.hold=<id>` also feeds the third-person hand, `bc.bodyyaw=<deg>` (turn the body
away from the camera to see the model from the side), `bc.mouse=x,y` (framebuffer pixels; the inventory model looks at it), `bc.pause=1`
(open the pause menu, then screenshot), `bc.title=SKINS` (the Skins screen), `bc.skinuser=<name>` (import a real account's skin over the
network before the shot - the Windows smoke machine has internet), `bc.skinbrowse=1` (open the file dialog).

Update 3.10 hooks: `bc.fill=x0,y0,z0,x1,y1,z1,id;...` (fill boxes at frame 68, before `bc.set`), `bc.fell=x,y,z,dx,dz` (frame 80: cut the log at x,y,z - the tree above falls
towards dx,dz) with `bc.fellangle=<degrees>` (freeze every falling tree at that angle: a picture of the fall half way), `bc.disaster=tornado:dx,dz[,size[,speed]]`
`| quake:dx,dz[,magnitude[,life ticks]] | meteor:dx,dz[,flight ticks]` (several separated by `;`; frame 75; positions relative to the camera; a tornado is fully grown
and stands still unless a speed in blocks per tick is given), `bc.dfreeze=<ticks>` (everything the disasters do stops that many ticks after it was started).

## How the source was recovered (2026-10-02)

The 3.5 source did not survive the move away from the first chat, so it was decompiled from `blockcraft.jar`
(57 classes in package `bc`, Java 11 bytecode; everything else in the jar is LWJGL) with Vineflower
(npm `@run-slicer/vf`), then made to compile again:

* 22 generics errors fixed by hand (raw `ArrayList` locals), `Recipes.find` rewritten (decompiler mangled its loops).
* **38 `byte`/`short` locals changed to `int`.** The decompiler typed loop counters like `for (byte i = 0; i < n; i += 6)`
  from the constant 0; with a byte that overflows at 127 (infinite loop in `Gen.findSpawn`, wrong results in `Phys.move`).
  If you ever decompile again, check for this first.
* **Local variable names are lost** (`var12`, ...): the jar had no debug info. Fields, methods and classes kept their names.
  Rename locals when you touch a method; builds now include `-g` so future decompiles keep names.

## How to add content (what the code expects)

**A block** (ids 226..255 are free - 3.7 used 159-194, 3.9 195-219, 3.10 220-225; keep `Blocks.COUNT` = last id + 1, a block is ONE BYTE and has no metadata, so
rotations/stages use consecutive ids):
1. `Blocks`: constant + `def(id, name, hardness, opaque, tile)` in the static initialiser; then `kind[id]`
   (0 cube, 1 cross, 2 box, 3 fluid, 4 stair, 5 wall torch, 6 fence, 7 crop), `box`/`coll`, `drop`, `mineClass`/`needTool`,
   `faces(id, top, bottom, side)` for different tiles. Add it to `Blocks.creativeList()` if players should get it.
2. Art: a function returning `int[256]` (ARGB, 16x16) in `TexExtra` and `Tex.blit(tile, pixels)` in `TexExtra.blocks()`.
   The atlas is 16x16 tiles; tiles 0..245 are taken (3.6 uses 203 wet farmland, 204-207 carrots, 208-211 potatoes,
   212-213 hay, 214-218 item icons 336-340; 3.7 uses 219-245, all drawn in `TexArt37`: cane, bookshelf, pumpkin/melon faces,
   4 stem groups, cake, the animated fire tile 235, item icons 236-245). **Next free tile: 249** (3.10 uses 246-248 for the turned bark of logs on their side, `TexArt310`). Preview art with
   `bc.TexSheet out.png` (add `37` as 2nd argument for only the 3.7 art).
3. Behaviour: `World.blockUpdate` (reacts to neighbour changes), `World.tickCrops` (random ticks within 32 blocks of the
   player), `Game.useBlock` (right-click), `Game.placeBlock`, `Game.breakBlock` / `Game.blockDrops`.

**An item** (ids 351..399 free - 3.7 used 341-350; the arrays in `Items` are sized 400): `Items.def(id, name, tileOffset)` (the atlas tile is
`65 + tileOffset`), `maxStack[]`, `maxDmg[]`, `food(id, hunger, saturation)`; icon in `TexExtra.newSprite` (range hook in
`TexExtra.sprite`) - the registration loop in `TexExtra.blocks()` covers ids 256..399; recipes in `Recipes`
(`shaped`, `shapeless`, `smelt`); right-click behaviour in `Game.useSpecial` (runs *before* eating and placing).

**A mob** type: parallel arrays in `Mobs` (`NAME`, `HP`, `W`, `H`, `SPD`), AI in `Mobs.tickMob`, model in
`MobRender.build`/`drawMob`, drops in `Mobs.kill`, persistence in `mobs.dat` (space separated; append fields at the end
so old lines still load).

## Weather (Update 3.8)

`Weather.java` is the model, `WeatherFx.java` everything that draws it, `Shaders`/`ShaderSrc.CLOUD_FS` the raymarched clouds.

* **The weather is a field over the map, not a global state**: `Weather.Snap.s(x, z)` = `0.62 * mapA + 0.38 * mapB + climate (+ forcing, storm cells)`,
  where the two tileable noise maps (`Weather.MAP_A` period 9000 blocks, `MAP_B` 4500) advect independently at slightly different speeds. Thresholds
  (`C0..T1`, quantiles of the field, so ~30 % clear, ~16 % rain, ~6 % thunder) turn `s` into cloud cover, rain and a thunderstorm; `core` is the height
  of the thunderhead. A `Snap` is immutable (thread-safe); the mesher thread and the GPU use the same numbers as the game rules.
* **CPU == GPU**: the maps are uploaded as a texture (`Shaders.makeWeatherNoise`), the CPU samples the same bytes with the same bilinear/repeat maths,
  and every noise period divides 9000, so the shader can work on coordinates reduced modulo 9000 (float precision). `Tests38.gpuParity` proves both
  claims. If you change the formula in `Weather.Snap.s`, change `ShaderSrc.CLOUD_FS` (`wfield`, `weather`, `thickOf`, `dens`) and `WeatherFx.density`
  /`thickness` together - the tests will tell you if they drift apart.
* **No-shader path** = blocky clouds: `WeatherFx.build` (worker thread, every ~2.5 s or when the camera moved 40 blocks) makes a fine level (16-block
  columns out to 1120 blocks) and a coarse level (48-block columns out to 3.6 km) in the drifting frame of weather layer A (so the mesh only needs a
  translation per frame), plus the rain curtains (3 crossing planes per grid point, a veil texture so they still show from afar). Drawn with a depth
  pre-pass so overlapping translucent faces blend once. **Shader path** = the raymarch; only the curtains, the rain/snow around the player and the bolts
  are geometry (drawn after the cloud composite).
* The cloud shader marches only as tall a slab as the storms in range need (`Weather.scanSky` -> `WeatherFx.slabLo/slabHi`); fair weather uses the thin
  slab, so the fair-weather look equals 3.5's.
* **Game rules** live in `Weather` (`rainingAt`, `thunderingAt`, `strike`, `precipKind`) and are called from `Fire.update` (rain puts fires out),
  `World.hydrated` (rain waters farmland), `Mobs.tickMob` (no sun-burn in rain), `Game.sleepAt` (thunder allows sleeping; sleeping clears the sky).
  Biomes decide rain / snow (ice plains and mountains above y=112) / dry (desert).
* Weather is saved in `level.properties` (`wclock`, `wenabled`, `wforce`, `wcells`, `wcalm`). New worlds and worlds from before 3.8 start *calm*
  (fair-weather clouds only) for 5 minutes (`Weather.startFair`).
* There is no sound in the game, so thunder and rain are visual only.

## Skins (Update 3.9)

* `Skins` has no OpenGL in it (so `Tests39` runs it headless): listing / loading / importing files, legacy and HD conversion, slim detection,
  Mojang JSON extraction (`profileId`, `textureInfo`, `profileName`, `uuidOf` - plain regexes, no JSON library), the code-drawn default skin.
  `PlayerModel` is the OpenGL side: the UV layout of a 64x64 skin (`faceRects`), the body with its second layer (inflated boxes), poses.
* The skin texture is uploaded again whenever the pixel array changes identity (`Skins.pixels` caches per file stamp).
* Windows specifics that CI cannot click through: dropping a file on the window, the dialog being visible. Keep `browseSkin` leaving
  fullscreen and disposing the `FileDialog` - an undisposed AWT dialog keeps the JVM alive after the window closes (hence `System.exit(0)`
  in `Main`). `java.awt.headless` is set to `false` on Windows only.
* `Blocks.COUNT` is 226; ids 226..255 are free. 3.9 added 195..214 upside-down stairs (`Blocks.STAIR_TOP0`, material * 4 + facing; use `Blocks.stairFacing`) and 215..219 top slabs
  (`SLAB_TOP0`); 3.10 added 220..225 logs on their side (`LOG_X0` 220..222 along x, `LOG_Z0` 223..225 along z; oak / birch / spruce).

## Falling trees (Update 3.10)

`Trees.java`, one instance per world (`World.trees`, ticked from `World.tick`, landed by `World.saveAll`). `Game.breakBlock` calls `Trees.fell` after a log
(9..11) was broken; `Disasters.uproot` (tornado, earthquake) uses `Trees.collect` / `start` directly.

* **What falls** (`collect`): the logs connected (6 neighbours) to the cut cell, going up, that are not held up by anything else (a solid non-leaf block under one of them
  = nothing falls) - the *trunk* is the part in the cut's own column, the rest are *branches* - plus the leaves within 4 steps (26 neighbours: the generated crowns have
  leaves that only touch at an edge) of them that no other tree's log is closer to. Fewer than 4 leaves = not a tree (a log pillar or a cabin). Caps: 160 logs, 700 leaves.
* **Where** (`checkDirection`): the directions in the order of how well they point away from the player (`directionOrder`); a direction is free when the cells the trunk's
  log centres pass at 15 / 30 ... 75 degrees and the cells it lies in are free (air, plants, leaves; not solid blocks, not water) - only the trunk is checked, branches and
  leaves are not rigid: what does not fit when it lands is pushed up (at most 2) or snaps off (a branch drops as a log item, a leaf like a broken leaf). The trunk then drops
  until it rests (cut higher up). `Trees.rotated` is the exact 90 degree turn that puts every block in a cell (`TestsFall.geometry` proves it is a bijection).
* **How it looks**: the blocks are taken out of the world when the fall starts and live in `Trees.Fall`; `Renderer.drawFallingTrees` draws them as one rigid piece
  (`glRotatef(angle, dz, 0, -dx)` about the cut cell, the angle follows `90 * (t / T)^2`, T = 20..44 ticks by height) and `emitCube` draws a cube in immediate mode.
  Landing: side logs (`Blocks.sideLog(id, axis)`), `squash` hurts and lifts mobs / the player (7 half hearts), particles, camera shake (`Game.addShake`).
* Logs on their side are ids 220..225 (tiles: rings on the two ends, `TexArt310` bark transposed on the other faces so the grain runs along the log). `Game.placeBlock`
  turns a log put against a side face into one (clicked axis); `Blocks.drop` / `pickItem` give the upright log; `Fire` treats them like logs.
* Tests: `TestsFall` (detection, geometry, falls in all directions, blocked ways, cutting higher, neighbours, 36 generated trees, landing, harvesting, placing, meshing, saving).

## Natural disasters (Update 3.10)

`Disasters.java` (rules, one instance per world: `World.disasters`, ticked from `World.tick`), `DisasterFx.java` (drawing), `Options.disasters` + `Disasters.enabled`
(`/disaster on|off`, saved as `disasters`, `dclock`, `dquake`, `dtornado`, `dshower` in level.properties). Nothing here uses OpenGL except `DisasterFx`.

* **Tornado** (`Tornado`, up to 2): the funnel forms over 12 s (`strength` 0..1), moves 0.075-0.12 blocks per tick with a wandering heading and ropes out after 2-4 minutes.
  `pull` is the force field (swirl, inward pull, lift that fades 14 blocks above the ground; `reach` grows with height); `tornadoEntities` applies it to the player (not when
  flying), mobs and items and hurts what is in the core; `tornadoTrees` uproots trees within 5.5 blocks (every 4 ticks, one tree per look, before the leaves are gone);
  `tornadoBlocks` picks random columns in a 7-block radius and lifts what `fragility(id)` allows (terrain, stone, chests, furnaces, TNT, fire, hard blocks never) as `Debris`.
  `Debris` circles the funnel (`tickDebris`), is flung off along the tangent, hits entities (3 damage) and lands as a `World.Falling` block (60 %) or splinters.
* **Earthquake** (`Quake`, one at a time): `tickQuake` shakes the camera by distance (`Game.addShake`), and every tick picks columns in the radius (14 + 7 * magnitude) for
  `shakeColumn`: topple a tree (`uproot`), shake loose plants / torches / ladders / glass, or let an unstable block of `crumbles(id)` terrain fall (a block with air under it falls
  where it is, one at a cliff edge slides off into the open column next to it as a `World.Falling`).
* **Meteor** (`Meteor`): a straight flight in steps of < 1 block (a thin roof cannot be flown through), `impact` = `Mobs.blast` (power 4-6) + fires (`Fire.ignite`) + 1-3 obsidian blocks
  + shake. A shower is `showerLeft` meteors launched 3-10 s apart at loaded spots 40-130 blocks from the player.
* **Natural starts** (`tickNatural`, every 2 s, only while `active()` = world switch and Options): quake 20-45 minutes apart (the first one 10-30 minutes in), a tornado when a point 90-180
  blocks away has `Snap.storm > 0.3` (needs weather on; 17-33 minutes apart, the first one after 7.5-15 minutes), a meteor shower at night 30-70 minutes apart. All use the world's own
  `Random` (seeded from the world seed), so tests are deterministic. `GameTests.newGame` switches disasters off; `TestsDisasters.game` switches them on.
* **Drawing** (`DisasterFx`): `drawDebris` with the entities; `drawSky` after the clouds (before the rain curtains): two translucent shells of rings (inner dense, outer a soft veil turning
  the other way), a dust skirt, a wall cloud of stacked soft discs, tinted by `WeatherFx.cloudTint` (night / sunset / lightning flashes, never darker than 0.27); meteors are additive
  ribbons with three soft glow discs. Camera shake is in `Renderer.renderWorld` (position + a little rotation, `Game.shake` fades by itself).
* Tests: `TestsDisasters` (rule tables, ground height, the life of a tornado, what it tears and what it leaves, uprooting, the force field with a real `Player` and a cow, debris flight and landing,
  quakes, meteors, natural starts and their switches, commands, saving).

## Update 3.11 notes

* **Culling.** `Renderer.renderWorld` and `Lod.render` enable `GL_CULL_FACE` only around their chunk / tile loops (everything else keeps the old state: weather, sky, entities
  draw double-sided). Every mesh must wind counter-clockwise seen from outside: cubes / boxes / stairs / fences use `Mesher.FC`, the LOD uses `Lod.quadN` (it orders the corners from the
  face's intended normal). New geometry that is seen from both sides needs a back quad (`Mesher.emitBack`). `Tests311.culling` fails if a block's face points into the block.
* **LOD summaries** (`LodMap.Sum`, 256 columns per chunk): `top` (plane of the surface = y of the top block + 1), `depth` (water over the bed), `trunk` (upright logs with leaves above), `rgb` and `side`
  colours. Made by `World.saveChunk`, `World.lodRefresh` (2 s after the last `setBlock`) and the background scan of chunk files without a summary. `Lod.build` reads a summary where it exists.
  A summary is NOT made for unchanged chunks (they equal the generator). Changing how the generator draws the LOD does not change summaries; changing `LodMap.summarize` needs `MAGIC` bumped
  (old files would be read with the wrong meaning).
* **Shader programs**: `pWorld` (terrain), `pWater` (the same source with the water branch replaced: `ShaderSrc.WATER_DECL` + `WATER_MAIN` spliced in by `deriveWater`), `pEntity`, `pLod`, `pCloud` ...
  A program that fails to compile only costs its own effect (`waterOk`, `entityOk`, `lodOk`, `cloudsOk`). Run `python3 tools/glsl_check.py` after touching any shader string.
* **Test hooks** (3.11): `bc.tp=frame:x,y,z`, `bc.lodage`, `bc.handswing`, `bc.handeat`, `bc.graze`, `bc.walkphase=phase,amp`, `bc.posewalk=phase,amp,sprint`, `bc.waterq`, `bc.nocull`, `bc.legacymesh`.

## Update 3.12 notes (dimensions, villages, colour)

* **Block ids are 12 bits wide.** `Chunk.blocks` is a `short[]`. Block ids are 0..255 (the old ones) and 1024..4095 (new: Nether 1024-1032, End 1040-1044, colour blocks from `Blocks.CONCRETE0` on);
  256..1023 are items (new items start at 352: `Items.defTile(id, name, tile)`, icon tile `TexArt312.ITEM0 + id - 352`). `Blocks.isBlockId` tells them apart. **A leftover `& 255` silently
  truncates a new id** - read blocks with `Chunk.get` / `World.getBlock` (the equivalence test had to be fixed for this). Chunk files keep the old byte array (the low 8 bits of every id) and
  append the high 4 bits behind the magic `BCX1` only when some id is above 255, so old chunk files read as before and an old game still reads the blocks it knows.
  The atlas is 32 x 32 tiles (`Tex.PX`): 256-269 blocks, 272+ items, colour tiles from 400; animated: water 23, lava 24, fire 235, portal 263; tile 64 is the white particle.
* **Dimensions.** `Dim` has the ids (Overworld 0, Nether -1, End 1), the ambient light (`Dim.ambient`: Nether 0.27, End 0.46) and its tint (`Dim.ambientTint`, used by `Renderer.updateLightmap`: the End is neutral,
  the rest warm). One `World(seed, dir, dim)` per dimension (the Overworld lives in the world folder, the others in `DIM-1` / `DIM1` inside it), `Game.switchDimension(dim, x, [y], z, kind)` and
  `Game.finishArrival` (kind 0 = come out of a portal, 1 = spawn, 2 = exact position). Dimensions other than the Overworld have no sky, weather, LOD or disasters. Villagers and golems are kept
  forever (`Mobs312.keepsForever`), everything else far away goes as before.
* **Nether**: `NetherGen` (a function of seed and position only: a chunk can always be generated again and still matches saved neighbours), `Portals` (frame detection, the 80-tick wait, 1:8 coordinates,
  `Portals.arrive` finds or builds the exit portal; portal blocks 1030 / 1031 are drawn as mesher kind 8 = a film in the blended buffer), fortresses (`NetherFortress`, `REG` 256, `CHANCE` 70 %).
* **Plans** (`BoxPlan`): a structure is a list of boxes in three layers - shell, then the air cut out of it (so crossing pieces always leave their passages open), then decor (`soft` decor never fills a passage
  another piece cut) - plus pillars that grow down to the rock. `NetherFortress` and `Stronghold` extend it. Rules that took effort to find: rooms never overlap (`roomFree`), a plan without a throne room
  / a chest is thrown away and drawn again (up to 12 attempts), and `Tests312` walks every plan with a breadth-first search (`Reach`) to prove that every room can be reached - keep those tests.
* **Everything new in worldgen is behind `Gen.extras`** (a static: restore it in `finally` in tests). With `-Dbc.noextras=true` the terrain is still bit-identical to 3.5 (the strict equivalence pass).
  Strongholds (3 / 6 / 10 in rings), emerald ore, clay and the village upgrades only exist with extras.
* **The End**: `EndGen` is the same island for every seed (top y 64, platform at (62, 63, 0), ten pillars on a ring of radius 42), `EndFight` holds the state of the fight (`fight.properties` in the End's folder),
  `Dragon` is a state machine (CIRCLE, STRAFE, LAND, PERCH, TAKEOFF; 200 ticks of dying) that simply sets its position, `EndPortals` has the frames, the eyes and the portal. Below y -12 the void kills.
* **Mobs 8..17**: pigman, ghast, blaze, magma cube, enderman, dragon, end crystal (`persistent`), villager, iron golem, parrot. Their minds are in `Mobs312.think`, their boxes in `MobModels312`, their drops in
  `Mobs312.kill`. `Mobs312.Fireball` is the one projectile: flags `big` (ghast), `dragon` (breath) and `pearl` (a thrown ender pearl: gravity 0.03, drag 0.99, lands the player at the last free position).
* **Colour** (`Color312`, by another run of the project): 16 colours x (wool, concrete, concrete powder, stained and glazed terracotta, stained glass) as consecutive ids; `dyeRecipe` is hooked into `Recipes.find`
  (dye + wool, 8 around a dye, 4 sand + 4 gravel + a dye), `wet` hardens powder next to water. **Advancements** (`Adv312`, 34 of them): polled twice a second plus `Game.adv.award` calls; screen `Game.S.ADV` (key L).
* **GL traps**: the blended pass must switch `GL_TEXTURE_2D` back on (`drawSelection` turns it off) or the portal film is flat. The End's ambient light is low, so crystals and the dragon are drawn bright / full-bright.
  The lightmap's ambient colour is warm (`Tex.ambG` / `Tex.ambB`, 0.80 / 0.78 of red) - in the End that made end stone brown, hence the neutral tint there.
* **Test traps**: `World.updateChunks` only loads chunks within a radius and unloads the ones outside the last centre (use a radius <= 3 and reload the centre before reading blocks); the flat test world covers chunks
  -2..2; an unseeded `Mobs.rnd` makes tests flaky (`g.mobs.rnd.setSeed(..)`; `World.rnd` is private); in End tests the world folder is the test folder itself (the game uses `<root>/DIM1`); water must hurt an enderman
  before it teleports; the dragon's circle can reach radius ~62 after a swoop.
* **Test hooks** (3.12): `bc.dim=-1|1` (`bc.cam` is then a position in that dimension), `bc.dragon=perch`, `bc.inv=trade` with `bc.prof`, `bc.summon=type,type..` (`bc.summonDist`, `bc.summonDy`), `bc.set=x,y,z,id;..`,
  `bc.adv=screen|toast` (`bc.advdone`, `bc.advtab`), `bc.parrot=land|shoulder`. All scenes are in `tools/shots.py`; yaw 0 looks towards +z, -90 east, 180 -z, a positive pitch looks down.
* Tests: `Tests312` (foundation, nether, netherMobs, fortress, stronghold, end, villages, colors, parrots, advancements, pearls, netherRules).

## Update 3.13 notes (terrain, menus, inventory)

- **Generators**: `Dim.makeGen(dim, seed, WorldSettings)` returns `Gen` (CLASSIC; the Nether / End ignore the settings), `FlatGen` or `TerraGen`. `World.settings` is final and is read from
  `level.properties` by `Game.load`; a world without `gentype` is CLASSIC, so saved terrain never changes under a player. Biome ids 0..6 keep the meaning they had in 3.5 (`Biomes`), 7..27 are new, and everything
  that only knows the old ids (LOD colours, weather, parrots) goes through `Biomes`.
- **`TerraGen`**: `sample(x, z, Cl)` is the single source of truth for height + biome (`column()` and `generate()` both use it, a test keeps them consistent); a chunk is built from an 18 x 18 grid of samples
  (the border is needed for slopes). Everything random inside a chunk is seeded from the seed and the chunk, so generation is order independent. Add a biome: a constant in `Biomes` (+ `NAME`, tint, LOD colour,
  `WorldPreview.COL`), a case in `TerraGen.pick`, `surface`, `treePlan`, and a row in the soak test's list.
- **Menus**: a screen is a method in `Screens` that lays widgets out with `Ui` (`button`, `toggle`, `slider`, tabs, text fields, lists) in GUI units; `Ui.hint` carries the help text of the widget under the mouse.
  Never call OpenGL from a screen - `GuiRaster` replaces `Gui` in tests and in `UiShots`. New screens belong in `TestsUi.SCENES` (they are then checked at seven sizes).
- **Panorama** (`Panorama`): a second `World` with a fixed seed (6120) is installed as `g.world` while a menu is open; `Game.quitToTitle` brings it back, a real world replaces it. The place is searched by
  looking at the generator's columns and scoring relief, water, trees and variety.
- **Bonus chest**: `Game.bonusPending` is set for a new world with the switch on; the first frame after the spawn is known calls `Bonus.place`.
- **Testing the terrain without a screen**: `bc.VoxView` draws the real generator's columns with a software ray caster (works for every type), `bc.MapDump` writes a biome map.

## Update 3.14 - 3.17 notes (structures, shapes, sky, mobs)

* **Templates** (`Tpl`): one character per cell (the legend is in the class comment); a template looks north at the street, the door is in the row z = 1, `Tpl.paste` turns it by quarter turns and clips it to a chunk. `Style` maps the
  generic characters (wall, planks, roof stairs, path ...) to blocks for a village style and a variant 0..3. `Buildings314` builds the templates with `Tpl.B` (`box`, `walls`, `gableX` ...); look at one with
  `bc.StructView out.png name style variant turns yaw pitch distance`, a whole village with `bc.VillageView out.png seed type index yaw pitch distance`. New villages only exist when `WorldSettings.structVer >= 2` and the type is
  not CLASSIC (`Structs.apply`); the old generator is untouched, so old worlds keep their villages.
* **Shapes** (`Shapes`, ids 1500-1735): a block with `Blocks.kind == K_SHAPE` is meshed and collided by `Shapes` from the blocks around it (panes, bars, walls, fences: nothing is stored in the world); gates and trapdoors keep
  their state in the id (`GATE0 + kind * 8 + open * 4 + facing`, `TRAP0 + kind * 16 + top * 8 + open * 4 + facing`). Beds and banners (`Decor315`) are boxes tinted with the colour of the wool (`Shapes.tint`), the colour and the
  facing are in the id too. `bc.MeshView out.png scene` draws the real chunk meshes without a GPU (`Scenes315` has galleries); Visual scenes `shapes315` and `decor315` do the same in the real game.
* **Sky** (`Sky`, `Fx316`): `Sky.base` / `Sky.color` are pure functions, so `SkyView` can draw them; the fog colour of the terrain and the LOD is `Sky.color` of the direction of the fragment (`ShaderSrc.WORLD_FS`, `LOD_FS`, `COMP_FS`
  changed on purpose: they are in `equivalence-allowed.txt`). Particles are `Game.Particle` with fade, shrink and glow; `Fx316` adds the ambient ones with a ceiling on the count.
* **Rigs** (`Rig`, `Rigs317` ...): bones with a pivot in absolute rest coordinates, cuboids with their own net in the skin (`ts` texels per model unit), a `Shader` that paints every texel knowing its position on the body; clips in
  `Anim317` (+ `AnimM / AnimF / AnimE / AnimW`) write into `Pose`. `RigDraw` turns every bone into display lists and sets the colour per bone (brightness, hurt flash, dye, glow); the skins are painted on a background thread
  (`RigDraw.warm`) and uploaded on first use. Add a mob: a `Rig` builder in one of the `*317` classes, a case in `Rigs317.build`, clips (or reuse a family), a row in `Tests317`. `bc.MobView out.png type [pose ...]` draws it.
  Hooks for pictures: `bc.still=1` (mobs stand still), `bc.mobpose=target=1,attack=6,cd=20`.
* **Ranges** (see `docs/THIRD_LIST.md`): block ids 1500-1899 Shapes, 1900-2199 reserved for redstone, 2200-2463 beds / banners, 2500-2599 reserved for brewing / enchanting, 3000-3499 structures; items 400-999; tiles 600-999;
  mob ids 18-39 are free for the rigs.

## Update 3.18 notes (performance: the graphics card, the frame timer, culling)

* **Which graphics chip** (`GpuPref`): Windows keeps a per-program preference in `HKCU\Software\Microsoft\DirectX\UserGpuPreferences` (value name = full path of the exe, data `GpuPreference=2;` = high performance).
  The program that draws is the bundled `javaw.exe`; the game writes the entries (for `ProcessHandle.current()`'s exe, `<java.home>\bin\javaw.exe` and `java.exe`) with `reg add` in `Game.init`, before the first window. A process chooses its chip
  when it first loads the driver, so when an entry was written *this* run and `GL_RENDERER` is a chip inside the processor (`GpuPref.isIntegrated`: Intel except Arc, AMD "Graphics" / `NNNM`), the game starts itself once more
  (`GpuPref.relaunch`: `javaw.exe` + the JVM's input arguments + `-cp <the .exe> bc.Main`, environment `BLOCKCRAFT_GPU_RETRY` so that the second start never starts a third; the window is only shown after this check, so the
  player sees nothing of the first process; if the new process is gone after 2.5 s, the first one just goes on). `Options.gpuHigh` (video tab "Fast GPU") switches it; `-Dbc.gpu=off` turns the whole thing off; everything that touches
  Windows goes through `GpuPref.runner` (tests use a pretend registry, `TestsPerf`). `-Dbc.gpuforce=1` makes the first process behave as if it had got the small chip: the Windows smoke scene `gpu-relaunch` uses it to prove that the
  second start works with `Blockcraft.exe` as the class path, and `win_smoke.py` reads the registry afterwards. **Never verified on a machine with two real graphics chips.**
* **Frame timer** (`Perf`): `Perf.mark(phase)` at the boundaries of update / sky / lod / cull / shadow / terrain / mobs / water / clouds / fx / hand / post / gui / swap. CPU time per phase always; GPU time per phase from `GL_TIMESTAMP`
  queries (`ARB_timer_query`, a ring of 4 frames, results read 3 frames later, no stall). **Shift+F3** shows the panel (average and worst frame of the last second, draws, vertices, shadow draws, garbage per frame) and writes
  `perf.log` (CSV, one line a second, 10 minutes at most) into `~/.blockcraft112`; **Ctrl+F3** = exact mode (`glFinish` at every mark: the CPU numbers then contain the GPU work; slower). Off, `mark` is one boolean test.
* **Benchmark** (`PerfBench`, `-Dbc.bench=<frames per setting>` with the usual `bc.auto` hooks): waits until the terrain round the camera is meshed, freezes the sun, turns the camera once round for every setting of a list
  (as configured, exact phases, no shadows, shadow every frame, shadow map uncut, no section culling, fast water, no clouds, no distant terrain, no shaders, render scale 50 %, view distance 4) and prints `BENCH ...` lines.
  `tools/perf.py` runs it under Xvfb + llvmpipe (workflow `Perf`, trigger `ci/perf-trigger.txt`: line 1 scenarios `forest, mountain, classic`, line 2 window, line 3 frames per setting, line 4 scenes of the culling check;
  results in `ci-results/perf/`). **llvmpipe is a processor, not a graphics card**: the numbers say where a frame's work is and what a change saves (vertices, draw calls, passes); they are no frame rates. Compare two runs, never one with a real card.
* **Culling of hidden sections** (`CaveCull`): `compute` (called by `Mesher.build`, stored in `Section.conn`) flood-fills the open blocks of a section and records which of its six faces are connected; `Walk.run` (every frame in
  `Renderer.renderWorld`) walks from the camera's section through connected faces, never turning back, inside the pyramid of view; what it does not reach is not drawn. Not for a spectator, not with the camera inside a block, `-Dbc.cavecull=false`
  switches it off. `TestsPerf` casts 32 000 rays from cameras on the ground, in the air and in caves and fails if one ends in (or passes through) a section the walk did not reach; `tools/cullcheck.py` (workflow `Perf`, line 4 of the trigger)
  photographs scenes with and without the culling in the real game and compares the pictures.
* **Shadow map**: `Renderer.renderShadowPass` only draws sections that can land inside the 168 m window of the map (an AABB test in light space; the same picture as the GL clipping gave) and leaves out sections buried under the surface of
  the chunk and its eight neighbours; the map is drawn again when the player moved 12 m or the sun turned 0.36 degrees (as before: 0.18), when terrain within 110 m was built or changed (at most every 8 frames) and after 150 frames at the latest (it was
  every 30 frames whatever happened). Frame time with a real graphics card: unknown, see the Shift+F3 numbers of your machine.
* **Render scale** (`Options.renderScale`, 50-100 %): with the shaders the world goes into the scene buffer, which can be smaller than the window (`Game.render` passes the scene size to `beginScene / renderWorld / skyMask / renderHand`;
  `Shaders.endScene(sceneW, sceneH, outW, outH, ...)` stretches it); the menus and text stay sharp. **Max FPS** (`Options.maxFps`, `Game.limitFps`): sleeps for the rest of a frame; 60 in the menus, 30 in the background, 10 minimised
  (not in the test hooks: `bc.auto`). Test hooks `bc.scale`, `bc.gamma`.

## Conventions / gotchas

* Blocks are 12 bits per cell since 3.12 (`short[]`; IDs 0..255 and 1024..4095, see the 3.12 notes) and there is **no metadata**: rotated/staged
  blocks use consecutive IDs (beds 133–140, wheat stages 124–131, ladders 119–122, doors 73–81, stairs 93–112 ...).
  Items live in the same id space as blocks below 256; non-block items start at 256 (new ones at 352).
* **Fire** (`Fire.java`, one block id 194): blocks have no metadata, so the fire's age lives in `World.fire.cells`
  (position -> {age, next update tick}); `World.setBlock` keeps it in sync and `World.updateChunks` refills it from chunk data
  (`Fire.scanChunk`), so ages restart after a reload. The rules are Minecraft 1.12's `BlockFire` (see the class comment);
  `World.fire.spread = false` (`/firespread off`) freezes everything. Other state that cannot live in a block (stem fruit
  "attachment", cane age) is deliberately not modelled: stems always count as fully grown at stage 7, cane grows by random ticks.
* World ticks run at 20 per second from `Game.update`; `World.tick()` does fluids, block updates, falling blocks/TNT,
  crops (only within 32 blocks of the player), items, furnaces.
* Save data lives in `%USERPROFILE%\.blockcraft112` (worlds under `saves\`, options, `latest.log`, `crash.log`).
* `World.game` may be `null` in tests; code that reaches the player/mobs must tolerate that or the test must provide a `Game`.

## Environment notes (assistant sandbox, 2026-10-02)

Reachable: github.com, api.github.com, npm, PyPI. Not reachable: Maven Central, Adoptium, apt mirrors, GitHub Releases
asset hosts, file-sharing sites. No JDK, no display, no GPU, no Wine – so the game itself cannot be started in the
sandbox; GitHub Actions (see `.github/workflows`) is used for real-JDK builds and headless OpenGL screenshot runs.

## Smooth Realism / held-weapon refresh (2026-10-13)

The **Default** pack uses `TexSmooth` to build a 2048x2048 GPU atlas (64px per tile).
Natural earth, six plank species, bark (including turned logs), cobble, gravel,
masonry and the six base ores have new continuous material painters. Other cells
reconstruct the authored colour layout with alpha-weighted filtering and restrained
microdetail. Sprite silhouettes are deliberately retained: `Renderer.spriteGeometry`
still extrudes the 16px alpha mask. This is a diffuse-art upgrade, not a PBR shader.
Skins, fonts and external pack assets are not upscaled or repainted.

`Tex.atlasPixels`, `Tex.PX`, tile UVs, mod/pack IO and CPU masks retain their 16px
layout. Only GPU upload dimensions change. `Tex.uploadAtlas` reallocates the atlas
on pack switches; mip levels are generated tile-by-tile down to 2px. Animated
water/lava/fire/portal updates use the same resolution and mip coordinates as the
static atlas. Intra-mip nearest sampling is intentional: the smooth colour ramps
are baked at 64px and this prevents sampling adjacent atlas cells. Older and custom
packs still upload at 16px. The HD atlas costs approximately 22 MB including mips.

`WeaponPose` defines a common +X muzzle / +Y up coordinate convention, grip offsets,
recoil timing, bow tip positions and constant-length string/nock geometry.
`BowModel` is used by both `Renderer.renderHand` and `PlayerModel.drawHeld`.
Gun and bow transforms bypass generic sprite transforms; gun arm aim compensates
for the elbow bend and does not inherit the melee swing. Bow release hides the arrow
immediately and relaxes the limbs over four ticks; leaving play cancels a draw.

Verification:
- `python3 tools/runtests.py` covers existing logic/equivalence plus
  `TestsVisualRefresh` (all atlas cells and alpha masks, mip sizes, pack switching,
  firearm directions/aim/recoil, continuous draw, string attachment/length and release).
- `bc.TexSheet build/smooth-atlas.png smooth` exports the actual default GPU atlas
  without OpenGL (use the test/classes/LWJGL classpath from `tools/runtests.py`).
- Added real-game visual scenes to `tools/shots.py`: `smooth-pistol`, `smooth-rifle`,
  `smooth-sniper`, `smooth-gun-third`, `smooth-bow-rest`, `smooth-bow-half`,
  `smooth-bow-full`; existing `pl-bow` exercises the third-person draw.
  `-Dbc.bowdraw=0..1` freezes the first-person bow only when `bc.auto` is enabled.
- In-game visual scenes still need a display/OpenGL machine or the Visual workflow;
  they cannot run in the assistant sandbox. Test shader on/off, F5, slim/default
  skins, long charge/release/cancel, inventory pack switching and transparent blocks.

### 6.2 delivery correction

The published `v6.1` revision (`7422af91dde8c9cc58437c121a0a733a83f4f83d`)
did not contain `TexSmooth`, `WeaponPose` or `BowModel`; its first-person gun still
used -84 degrees. A successful local compile was not evidence that the downloadable
release included these changes. V6.2 packages the visual refresh and retains the
6.1 showcase buttons, starter inventory and bed/turned-log fixes.

- The title screen reports the version **and active texture resolution**. Selecting
  `Smooth Realism 6.2 (Default)` enables the new atlas; deliberate older/custom pack
  selections are not overwritten and worlds/options need not be deleted.
- `tools/build.py` embeds `bc-build.properties` (version, SHA-256 of all Java source
  paths/bytes, SHA-256 of the visual implementation classes) into both JAR and EXE.
- `java -jar Blockcraft.exe --build-info` (or `Check-build.bat` in the Windows folder)
  prints the receipt and compiled renderer constants without opening GL or changing saves.
- `python3 tools/verify_release.py <zip> 6.2` compares every embedded EXE/JAR entry,
  validates receipt/class hashes against current sources, and runs the headless
  build-info entry point from both actual packaged binaries.
- `make_release.py` now defaults to the current source version, not whichever older
  patch happens to be present. For 6.2+ it verifies the patch before assembly; the
  release workflow uses `pipefail`, so a verification failure cannot be hidden by tee.
- `python3 -m unittest discover -s tools -p 'test_verify_release.py'` checks valid,
  old-EXE/new-JAR, mislabeled-version, stale-source and changed-class payloads.

### 6.3: replace the rejected soft 64px style

`TexPixel32` replaces `TexSmooth`: native 32px stepped material palettes, hard pixel
clusters/veins/mortar edges, and exact nearest expansion for remaining authored
cells. There is no spatial colour interpolation. Default GPU atlas = 1024x1024,
mips = 32/16/8/4/2px per tile; classic/custom packs still use 16px. Temporal blending
of fluid/fire frames remains, but does not spatially blur their pixels.

`BowSprite` replaces `BowModel`: one alpha-tested two-sided flat quad, nearest-filtered
32px idle + 3 draw stages, grip fixed at pixel (8,16), string and arrow painted in the
same frame. Release reuses the stages without an arrow. Inventory/default-atlas and
dropped bows share the idle artwork. `WeaponPose` retains gun/recoil and draw timing,
not the removed 3D limb geometry.

The entity shader has an explicit `handPass`. It uses the eye-position lightmap RGB
(which already contains sky/block light, torch tint, dimension ambient and gamma)
with face-shading colours at brightness 1. It bypasses world-space derivative normals,
sun/shadows/fog and derivative-based dynamic shading. Nearby camera-relative lights
are sampled by distance on the CPU and max-combined with the lightmap (not added
a second time), so a newly placed torch still illuminates the hand before chunk
light propagation catches up. `useEntity` resets the hand flag each time.
Shader-off hands now honour gamma as well. The existing post-process/GUI ordering is
unchanged. Tests cover exact non-interpolated colour edges, 32px alpha/mips, sprite
stages/nock/tips, lightmap samples and hand-pass isolation.

Visual scenes: `pixel-bow-idle`, `pixel-bow-full`, `pixel-bow-third`, `pixel-hand-day`,
`pixel-hand-night`, `pixel-hand-torch`, `pixel-materials`. CPU atlas export:
`bc.TexSheet build/pixel32-atlas.png pixel32`. Pack verification checks the 32px
renderer, sprite bow and single-lightmap flag in the actual EXE and JAR.

The gallery screenshot caught an existing 6.1 startup crash: redstone torch ID 1903
indexed the 1024-entry item stack table. `giveShowcaseStarter` now uses the extended-ID
aware `Items.maxStack(id)` accessor in both new and loaded galleries, with a regression test.

Gallery chunks also now initialize grass/foliage tint arrays (previously zero, making
tinted surfaces black). The torch screenshot fixture has a solid support so normal
block ticks cannot break it before capture. Native PNGs are retained for pixel inspection.

6.3 verification completed: GitHub CI run 38478173684 passed 3,831,102 checks plus
strict equivalence; visual runs 38476990532 / 38477711093 / 38478173788 produced
native PNGs reviewed in `ci-results/shots/pixel-*.png` (flat bow idle/full/third person,
held sword daylight/night/supported torch, gallery shader on/off). The final torch
shot visibly illuminates the sword and gallery grass/foliage no longer renders black.

## 6.4 — finish the Natural Pixel 32 atlas

`TexRemaining32` paints the 456 populated atlas cells that previously used a
nearest-enlarged 16px source. It uses a native 32px aliased canvas, explicit material
palettes, plant/crop silhouettes, work-block face layouts, mechanism details,
color-family patterns and item shapes. Water/lava/fire/portal are native animated
painters driven by the same looping animation phase. There is no image-wide
recolour/blur/relief filter. This scope is the default block/item atlas, not player
skins, fonts or UI artwork; legacy/custom resource packs remain separate.

The 60 terrain/material tiles and bow already approved in 6.3 are protected by
`test/pixel32-approved.properties` (exact ARGB array hashes). White utility tile 64
stays white. Unknown extension tiles retain nearest sampling. All **518 populated
cells** are accounted for: 61 unchanged approved tiles, 456 new native tiles, and
one utility white. `docs/texture-coverage.tsv` records each cell, artist, changed
texels and palette size. Regenerate with:

```
java -Djava.awt.headless=true -cp build/classes:build/test-classes:libs/lwjgl-bundle.jar bc.TextureAudit docs/texture-coverage.tsv
```

The renderer now extrudes the actual native 32px item alpha mask with matching UVs
and the same physical item scale. Legacy/custom packs still extrude 16px masks.
This prevents new silhouettes being clipped by old mesh outlines. Bow and gun
poses, recoil and the 6.3 hand-lighting logic were not altered.

Tests cover coverage (no silent legacy fallback), native rather than doubled pixel
detail, deterministic output, approved-art hashes, clear texels, neutral tint
masks, animation loops and matching extrusion faces/UVs. Also fixed the old tile
1000 test fixture cleanup: it previously restored just one row and contaminated
later atlas audits. Local full equivalence: 397 identical / 64 intentional / 145
new. Latest unit suite: 3,849,815 passed, zero failed; release-verifier tests: 5/5.

Remote CI 38481652563 and Visual 38481652312 passed. Reviewed the native PNGs of
workstations/glass/colored blocks, joined tall plants, the torch-lit native sword,
Nether lava and unchanged drawing bow. The first inventory fixture opened Building
Blocks instead of Tools; corrected the fixture and added Food/Materials tab shots
for a final GUI-art check. Native geometry uses the existing pack-switch cache reset.

Final 6.4 verification: CI 38482191706 passed 3,850,839 checks with zero failures,
GLSL validation, equivalence and the standalone coverage audit. Visual 38482191628
rendered the actual Tools/Food/Materials inventory tabs successfully; their native
PNGs were reviewed along with the earlier world scenes. The packaged source SHA
is b47b97dd199a3c7fecdc7be8a78483a11246a4931db30b75685cf48ca8823494.
