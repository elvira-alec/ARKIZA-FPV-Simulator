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

## Budget

Everything for one map stays below about 7 MB. Relief at 512 px is enough for grass and asphalt. Low draws walls, ground,
sky and objects with one or two pictures per pixel and no more than about 60,000 triangles.

## Rights

Only CC0 or own work; fonts under OFL or Apache. No real brands, no copied models of other simulators.
