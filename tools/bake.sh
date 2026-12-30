#!/bin/sh
# Works out the light of the abandoned factory and packs it: tools/bake.sh CACHE [rays]. CACHE as for photographs.py.
set -e
cd "$(dirname "$0")/.."
RL=${RAYLIB_SRC:-build/raylib/src}
g++ -std=gnu++17 -O3 -march=native -ffp-contract=off -Isrc/core -Isrc/render -I"$RL" tools/bake.cpp src/render/real.cpp src/render/picture.cpp src/core/world.cpp src/core/scenery.cpp src/core/buildings.cpp src/core/landmarks.cpp src/core/factory.cpp -Ithird_party -lpthread -o "$1/fpv_bake"
"$1/fpv_bake" data/maps/bando.json "$1/b" "${2:-256}" "$1/sky.pfm"
python3 - "$1" <<'P'
import sys
from PIL import Image
for a, q in (('light', 88), ('way', 84), ('ground', 88), ('groundway', 84)):
    Image.open(f'{sys.argv[1]}/b_{a}.ppm').save(f'data/bando/{a}.jpg', quality=q, optimize=True, subsampling=0)
open('data/bando/light.txt', 'w').write(open(f'{sys.argv[1]}/b_key.txt').read())
P
