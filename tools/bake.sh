#!/bin/sh
# Works out the light of a photographic map and packs it: tools/bake.sh CACHE MAP [rays]. CACHE as for photographs.py.
# 48 rays are enough to look at, 256 for a release.
set -e
cd "$(dirname "$0")/.."
RL=${RAYLIB_SRC:-build/raylib/src}
g++ -std=gnu++17 -O3 -march=native -ffp-contract=off -Isrc/core -Isrc/render -I"$RL" -Ithird_party tools/bake.cpp \
  src/render/real.cpp src/render/things.cpp src/render/picture.cpp src/core/world.cpp src/core/scenery.cpp \
  src/core/buildings.cpp src/core/landmarks.cpp src/core/factory.cpp src/core/photograph.cpp src/core/town2.cpp src/core/neon.cpp -lpthread -o "$1/fpv_bake"
"$1/fpv_bake" "data/maps/$2.json" "$1/$2" "${3:-256}" "$1/sky_$2.pfm"
python3 - "$1" "$2" <<'P'
import sys
from PIL import Image
cache, name = sys.argv[1:]
# Colours of light may be coarse. In the other two pictures blue is the share of the sun, which must stay sharp.
for a, q, c in (('light', 84, 2), ('way', 70, 0), ('ground', 84, 2), ('groundway', 72, 0)):
    Image.open(f'{cache}/{name}_{a}.ppm').save(f'data/{name}/{a}.jpg', quality=q, optimize=True, subsampling=c)
open(f'data/{name}/light.txt', 'w').write(open(f'{cache}/{name}_key.txt').read())
P
