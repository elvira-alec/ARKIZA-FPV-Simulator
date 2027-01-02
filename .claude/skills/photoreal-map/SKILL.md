---
name: photoreal-map
description: Build or change a photorealistic map for ARKIZA Flight Sim with the repo's own pipeline (CC0 photographs, scanned objects, plants, graffiti, baked light, tracks, a version for weak computers). Use whenever the user asks for a new map, a more realistic map, another bando, building or location, new props, graffiti or textures, or says a map looks fake, dark, blotchy or cartoonish, even if they do not name the pipeline.
---
# Photorealistic maps

The first one is `data/maps/bando.json`; read it as the example. Principle: shapes stay simple, everything finer comes from
pictures and from light worked out in advance. That is why it looks real and still runs on weak computers.

## Parts

| Part | Where |
|---|---|
| Map: theme, ground, props, tracks, `things`, `decals`, `weeds`, `paved`, `built` | `data/maps/MAP.json`, read in `src/core/world.cpp` |
| Building made of boxes, walls with cuts, slabs, rods | `src/core/factory.cpp` (`wall`, `slab`, `block`, `rod`, `rubble`, `bars`, `rebar`) |
| Surfaces | `tools/looks/MAP.json`, fetched by `tools/photographs.py` into `data/MAP/` |
| Objects, plant cards, graffiti (shared by all maps) | `tools/things.py` into `data/things/`, placed by `src/render/things.cpp` |
| Light | `tools/bake.sh`, `tools/bake.cpp` into `data/MAP/` |
| Medium and above / Low | `src/render/hd_real.h` / `src/render/scene_real.h` |

## Steps

1. **Shape.** Decide first what the place is and how it was used: which building does what, how people, goods and cars got
   from one to the next, what was added later. Main buildings differ in height, age, material and roof, and roads, yards, pipes
   and fences join them. Loose objects may lie anywhere; buildings may not. Write the building in its own file next to `factory.cpp`, real sizes in metres, and register its prop. Give faces
   only the photographic materials (`rConcrete` to `rRubble` in `world.h`). Put `"photographs": "MAP"` into the map file.
   Leave gaps of 2.5 m or more where tracks go. Add the new source to `CMakeLists.txt` and `tools/bake.sh`.
2. **Surfaces.** Copy `tools/looks/bando.json`, choose Poly Haven names (all CC0) and look at the pictures side by side first:
   brick with joints both ways, metal without long streaks (they turn into stripes on round bodies), nothing with a strong
   colour cast (`desaturate`). Then `python3 -I tools/photographs.py CACHE MAP`. It prints the sun of the sky picture: put
   its azimuth into `sky_sun_deg` and its elevation into the theme's `sun`.
3. **Objects.** List `things`, `decals` and `weeds` in the map file. Decals need the exact plane of the wall (`at`) and the
   direction it faces (`yaw_deg`); parts over a hole are left out by themselves. A new kind of object goes to the end of the
   solids in `tools/things.py` AND of `enum Thing`, with name, size and collision box in `world.cpp`.
4. **Tracks.** Every map has several racing courses, and a rework has at least as many as the map it replaces, of different
   length and difficulty. Each course needs:
   - its own start platform, on solid ground or a roof, clear of walls, props and the other platforms;
   - gates and checkpoints with room for the 5-inch, and buildings that are part of the line instead of beside it;
   - arrows that lead round obstacles to the next gate, never through a wall and never to a later gate.

   Prove it, do not judge it from the map file: `build/x64/test_tracks data MAP` plans the arrows and flies every course with
   the 5-inch and the Air75. Then look at the start platform and at the arrows of each course in pictures. Repeat both after
   every change of shapes or objects, because a new wall can close a line that worked.
   When all courses are final, `build/x64/rank_tracks data docs/tracks.md` (own target, up to 20 minutes) works out their
   difficulty and medal times in `data/medals.json`; the test fails for a course that has none.
5. **Light.** `tools/bake.sh CACHE MAP 48` to look at (about a minute), 256 rays for a release. Needed after every change of
   shapes or `things`; otherwise the game falls back to even light.
6. **Look** at Low and High in the same spots: outside, a big room, the darkest corridor, the roof.
   `fpv_client --local --map MAP --graphics 0 --photo ... --shot`.
7. **Register**: `mapNames()` in `src/client/main.cpp`, `data/previews/MAP.png`, the map lists in `tests/test_core.cpp` and
   `tests/test_tracks.cpp`, the shape number in `test_core.cpp`, `CHANGELOG.md`.
8. **Release** game and server together, because both must have the same obstacles.

## What went wrong before

- Two calls of `b.rnd()` among the arguments of one function: compilers differ in their order, so the ARM server got other
  obstacles than the players. Use `{ }` or separate lines. `test_core` compares the shapes.
- Baker and game must agree on every texel: no decisions on the last bit of a sum in `realLayout`.
- Dark rooms: light is stored as a cube root, dark texels get more rays, and a small floor of light keeps them from going black.
- Black plants inside buildings: ground light is zero under a floor. Use `weeds` with the height of the floor.
- An invisible body: a face without a photographic material is not drawn on these maps.
- Bluish dry floors: rough surfaces must hardly reflect the sky.
- Colour noise in dark JPEG light: colours are faded out in the dark.

## Sky and surroundings

The picture of the sky holds sky only: use the Poly Haven names that end in `_puresky`. A photograph of ground, trees or houses
at the horizon looks like a poster, because it never moves with the drone. The surroundings are part of the map: `"woods": true`
and `theme.peaks` above 0 give hills, trees and mountains all around (`landMesh` in `src/render/real.cpp`).

## Reworking an existing map

Ask which of the two is wanted; when the words are "better graphics", it is the first.

- **Better graphics, same map.** Layout, size, obstacles and tracks stay exactly as they are. Copy the map file under the new id,
  add `"photographs"` and `"skins": {}`: `src/core/photograph.cpp` gives every face a photographed material and moves nothing.
  `soil_m` makes bare earth in the middle, `wear` says how worn everything is.
- **New design**, only when asked for: at least as large as the original.


Keep the original map and its file, id, tracks and leaderboards. The rework is a new map with the same name and a 2. It may take
the place of the original only when measured frame time on Low is no worse in the same views.

## Landscapes and houses to fly through

- `woods` (photographed trees and hills around), `rocky` (rock on slopes, gravel at the water), `lush` 0 to 1 (dry grass to green meadow), terrain `snow_z`, `light_m` (half width of the ground's light picture: cover the part people fly in, 2048 pixels above 120 m), `light_dense` (texels per metre on walls, lower it until the light picture stays below 4096 rows and about 3 MB).
- A clear sky has a bright horizon, so haze turns white: `fog_dist` 1000 or more. Set `theme.sun` and `sky_sun_deg` from what photographs.py prints.
- An island needs no land around: it is left out when the edge of the terrain lies below the water.
- Painted colours look like a toy under photographs: `skins.colour` about .5. Flat gables must not get roof tiles: name the material (`b.mat`).
- People like to fly through houses. Doors in line at least 1.6 m wide, windows 1.4 m, a window in the roof above an open half of the loft. A course through several houses needs a gate outside between two of them, or the line touches the neighbour's roof.
- Buildings that belong together are joined by `lines` of type path.
- A building needs a plan a person could have lived in: gate, yard, hall, rooms off it. Rooms cut at random feel like a maze. Openings on a course are 3 m or wider in ruins and halls; tight is a hairpin in the open, not a narrow room.
- `yard_wall` (length) follows the ground and ties houses to their yards. `cross_gate` is a bare "+" (no outline around it) with four corners of width x height. Its four openings are flown one straight after the other with no gate in between, always turning the same way: one side, back through the opening beside it, up or down through the one across, back through the last. Then two or three gates lead round again, about 130 m in all.
- A new map also needs `data/previews/<id>_wide.jpg` (1800 x 760, JPEG quality 80): the first screen and the loading picture show it. Take it with `--photo x,y,z,yaw,pitch --size 1800x760 --graphics 5`, without markers (`"course":2` in the settings).
- Repeats: photographs.py takes large spots out of every photograph, realMesh moves each plane to another part of it. Look at one large wall and at the ground from 15 m up.
- Finish the shape and pass test_tracks before the long bake: every change of a wall makes the light useless.

## A map at night with signs

`neon` is the example: `src/core/neon.cpp` (shapes), `tools/neon.py` (sky, signs, windows), `data/maps/neon.json`.

- `theme.night`, `sun_light` (colour of the moon) and a cloudy `sky.jpg`. Night must stay easy to see: blue floor of light, never black.
- Everything that shines is a `NeonSign` in `World::glows` with a cell of one picture, `data/MAP/signs.jpg` (2048 x 1024, order of `enum Cell`). `power` above 0 makes it a lamp for the baker, so its light costs nothing while flying. Few flicker.
- Shops and windows are views into CC0 interior panoramas behind a drawn frame. Painted ones looked like a toy. Look for names of real firms in them and take them out (`wipe`).
- Wet streets: `kSigns` in `hd_real.h` mirrors the 16 most important signs in view, each pixel from High on; Extreme+ traces them.
- A puddle between houses mirrors houses, not the sky (`above`), or it looks like snow.

## Why a map still looks like a game

Clean straight edges and large flat areas give it away long before the resolution of the textures does. The Zone shows that plain buildings are enough when the light is hard and nothing is perfectly straight.

- `src/render/relief.cpp` adds the damage as shapes while loading: chipped edges, plaster in sheets with a thick rim, loose bricks, dirt and rubble along the foot of walls, ragged tops on ruins (`rocky` maps). It only cuts into walls or stands out a few centimetres, so nothing a drone can hit moves and the baked light stays valid.
- Damage belongs where it would really happen: corners, window sills, foot and top of walls. Big pieces first, small ones in clumps next to them. Evenly spread damage looks like noise.
- Never glue a flat patch with its own outline on a wall. It reads as a sticker.
- Plants grow in clumps and along walls, rarely in the middle of paving.
- Compare with photographs, not with the last version.

## The frozen level

`src/render/hd_frozen.h` paints every wall and the ground once with the shader of Ultra (`kExtreme`) into one compressed texture (level 7). In flight a pixel is little more than one look-up. When the shader of the walls or the ground changes, the frozen level changes with it, except for things that depend on where the camera is. Those are lost.

On a machine without a graphics card painting takes minutes. `FPV_FROZEN=200,2` sets millions of pixels and layers, `FPV_FROZEN_NEAR=48` paints only the surroundings of the camera, `FPV_FROZEN_DIR=dir` keeps the result for the next picture. Delete the kept file after changing a shader.

Extreme (`kExtremePlus`) paints the same picture and its rays look into it (`iceBudget()`, `#define ICE` in `hd_trace.h`). A mirror must never rebuild a wall from its layers: whatever the wall shader adds would be missing in the puddle. To check, make the ground a perfect mirror for one test and compare the wall with its reflection. Trees and grass are not in the puddles; the lake shows trees through `tracePlants()`.

What the frozen level cannot paint is added live and must follow the shader of Ultra: sky in panes, sky in puddles (ground and indoor floors), haze (`haze` in `kResolveF`), shade of the trees (`iS.w`, `crown`). Change one, change the other, and compare both levels on the same view, by numbers as well: the mean of a wall in the shade shows more than the eye.

Low has a light meter of its own (`lowDraw`): rays into the view, fitted to the brightness of High on twelve views. Check it again when lights or colours change.

The lake is a second picture painted upside down. Every vertex shader for it needs `turned()` and the clip distance, every pixel shader `eyeM()`; the depth pass must use the same words, or surfaces flicker.

## Budget

Everything for one map stays below about 7 MB. Relief at 512 px is enough for grass and asphalt. Low draws walls, ground,
sky and objects with one or two pictures per pixel and no more than about 60,000 triangles.

## Rights

Only CC0 or own work; fonts under OFL or Apache. No real brands, no copied models of other simulators.
