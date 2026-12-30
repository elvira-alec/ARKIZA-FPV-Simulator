#!/usr/bin/env python3
"""Fetches the photographs of the abandoned factory from polyhaven.com (all CC0) and packs them for the game.
usage: photographs.py CACHE data/bando   needs Pillow, numpy and opencv-python-headless
Each surface becomes NAME.jpg (colour) and NAME_n.jpg (slope x, slope y, height); the sky becomes sky.jpg (square root of
a quarter of the light) and, for tools/bake.cpp, CACHE/sky.pfm."""
import os, sys, urllib.request
import cv2, numpy as np
from PIL import Image
LAYERS = {  # ours: (theirs, size of colour, size of relief)
    'concrete': ('dirty_concrete', 1024, 1024), 'floor': ('rough_plasterbrick_05', 1024, 1024),
    'plaster': ('damaged_plaster', 1024, 1024), 'office': ('peeling_painted_wall', 1024, 1024),
    'brick': ('factory_brick', 1024, 1024), 'rust': ('rusty_metal_04', 512, 512),
    'sheet': ('rusty_painted_metal', 1024, 512), 'wood': ('weathered_planks', 512, 512),
    'tiles': ('long_white_tiles', 512, 512), 'roof': ('concrete_floor_02', 1024, 512),
    'rubble': ('concrete_debris', 1024, 512), 'asphalt': ('asphalt_02', 1024, 1024),
    'grass': ('forrest_ground_01', 1024, 1024)}
SKY = 'driving_school'
cache, out = sys.argv[1:3]
os.makedirs(cache, exist_ok=True), os.makedirs(out, exist_ok=True)
def get(url):
    f = os.path.join(cache, os.path.basename(url))
    if not os.path.exists(f):
        r = urllib.request.Request('https://dl.polyhaven.org/file/ph-assets/' + url, headers={'User-Agent': 'texture-fetch'})
        open(f, 'wb').write(urllib.request.urlopen(r, timeout=60).read())
    return f
def texture(n, maps):
    for m in maps:
        for e in ('jpg', 'png'):
            try:
                return Image.open(get(f'Textures/{e}/1k/{n}/{n}_{m}_1k.{e}'))
            except urllib.error.HTTPError:
                pass
    raise SystemExit(f'{n}: no {maps}')
total = 0
def save(img, name, q):
    global total
    f = os.path.join(out, name)
    img.save(f, quality=q, optimize=True, progressive=False, subsampling=2 if q < 84 else 0)
    total += os.path.getsize(f)
for ours, (n, a, b) in LAYERS.items():
    save(texture(n, ['diff', 'col', 'diffuse']).convert('RGB').resize((a, a), Image.LANCZOS), ours + '.jpg', 78)
    nor = texture(n, ['nor_gl']).convert('RGB').resize((b, b), Image.LANCZOS)
    h = np.asarray(texture(n, ['disp', 'height'])).astype(np.float64)
    h = h[..., 0] if h.ndim > 2 else h
    lo, hi = np.percentile(h, [.5, 99.5])
    h = Image.fromarray((np.clip((h - lo) / max(hi - lo, 1e-6), 0, 1) * 255).astype(np.uint8)).resize((b, b), Image.LANCZOS)
    r, g, _ = nor.split()
    save(Image.merge('RGB', (r, g, h)), ours + '_n.jpg', 84)
hdr = cv2.imread(get(f'HDRIs/hdr/4k/{SKY}_4k.hdr'), -1)[..., 2::-1].astype(np.float64)
H, W = hdr.shape[:2]
lum = hdr @ np.array([.2126, .7152, .0722])
gain = .42 / np.median(lum[:H // 2 - 40])
y, x = np.unravel_index(lum.argmax(), lum.shape)
hdr *= gain
lum *= gain
el, az = 90 - 180 * (y + .5) / H, 360 * (x + .5) / W
yy, xx = np.mgrid[0:H, 0:W]
d = np.hypot((yy - y), (xx - x) * np.sin(np.pi * (y + .5) / H)) * 180 / H
sun = (d < 3)[..., None] * hdr
solid = (np.pi / H) * (2 * np.pi / W) * np.sin(np.pi * (yy + .5) / H)
print('sun: elevation %.1f, azimuth in the picture %.1f, light / pi' % (el, az), (sun * solid[..., None]).sum((0, 1)) / np.pi)
soft = np.minimum(hdr, np.maximum(1, 4 / np.maximum(lum, 1e-9) * 1)[..., None] * 0 + 4)  # the disc itself is drawn by the game
bake = cv2.resize(np.where((d < 3)[..., None], np.median(hdr[(d > 3) & (d < 5)], axis=0), np.minimum(hdr, 8)).astype(np.float32), (512, 256), interpolation=cv2.INTER_AREA)
with open(os.path.join(cache, 'sky.pfm'), 'wb') as f:
    f.write(b'PF\n512 256\n-1.0\n' + bake[::-1].astype('<f4').tobytes())
top = soft[:H * 9 // 16]  # below that is always ground
save(Image.fromarray((np.sqrt(np.clip(top / 4, 0, 1)) * 255 + .5).astype(np.uint8)), 'sky.jpg', 80)
print('total %.2f MB' % (total / 1e6))
