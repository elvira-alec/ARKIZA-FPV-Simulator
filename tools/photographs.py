#!/usr/bin/env python3
"""Fetches the photographs of a map from polyhaven.com (all CC0) and packs them for the game.
usage: photographs.py CACHE MAP   needs Pillow, numpy and opencv-python-headless
tools/looks/MAP.json says which. Each surface becomes NAME.jpg (colour) and NAME_n.jpg (slope x, slope y, height); the sky becomes sky.jpg (square root of
a quarter of the light) and, for tools/bake.cpp, CACHE/sky.pfm."""
import json, os, sys, urllib.request
import cv2, numpy as np
from PIL import Image
look = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'looks', sys.argv[2] + '.json')))
LAYERS, SKY = look['layers'], look['sky']  # ours: (theirs, size of colour, size of relief)
cache, out = sys.argv[1], 'data/' + sys.argv[2]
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
def even(img, much=.85):
    """Large light and dark spots give a repeated picture away, so they are taken out. The game adds its own, which never repeat."""
    a = np.asarray(img).astype(np.float64) + 1
    n = a.shape[0]
    low = cv2.GaussianBlur(np.tile(a, (3, 3, 1)), (0, 0), n / 11)[n:2 * n, n:2 * n]
    return Image.fromarray(np.clip(a * np.clip(a.mean((0, 1)) / low, .5, 2) ** much - 1, 0, 255).astype(np.uint8))
total = 0
def save(img, name, q, sub=2):
    global total
    f = os.path.join(out, name)
    img.save(f, quality=q, optimize=True, progressive=False, subsampling=sub)
    total += os.path.getsize(f)
for ours, (n, a, b) in LAYERS.items():
    col = texture(n, ['diff', 'col', 'diffuse']).convert('RGB').resize((a, a), Image.LANCZOS)
    if ours in look.get('desaturate', {}):  # taken in evening light
        col = Image.blend(col.convert('L').convert('RGB'), col, look['desaturate'][ours])
    if ours in look.get('level', {}):  # too dark a picture cannot carry a strong paint
        a_ = np.asarray(col).astype(np.float64)
        col = Image.fromarray(np.clip(a_ * look['level'][ours] / a_.mean(), 0, 255).astype(np.uint8))
    save(even(col), ours + '.jpg', 78)
    nor = texture(n, ['nor_gl']).convert('RGB').resize((b, b), Image.LANCZOS)
    h = np.asarray(texture(n, ['disp', 'height'])).astype(np.float64)
    h = h[..., 0] if h.ndim > 2 else h
    lo, hi = np.percentile(h, [.5, 99.5])
    h = Image.fromarray((np.clip((h - lo) / max(hi - lo, 1e-6), 0, 1) * 255).astype(np.uint8)).resize((b, b), Image.LANCZOS)
    r, g, _ = nor.split()
    save(Image.merge('RGB', (r, g, h)), ours + '_n.jpg', 76, 0)
# Painted metal: spots of rust eat through a layer of light paint that the game tints.
spots = np.asarray(texture(look['paint']['spots'], ['diff'])).astype(np.float64)[..., :3]
grain = np.asarray(texture(look['paint']['grain'], ['diff']).convert('L')).astype(np.float64)
rust = np.asarray(texture(look['paint']['rust'], ['diff']).convert('RGB')).astype(np.float64)
m = look['paint'].get('amount', 1) * np.clip((1 - spots[..., 2] / np.maximum(spots[..., 0], 1) - .50) / .35, 0, 1)[..., None]
paint = np.repeat((185 * (grain / grain.mean()) ** .8)[..., None], 3, 2) * (.80 + .20 * spots[..., :1] / spots[..., 0].max())
save(even(Image.fromarray(np.clip(paint * (1 - m) + rust * 1.1 * m, 0, 255).astype(np.uint8)).resize((512, 512), Image.LANCZOS), .6), 'sheet.jpg', 80, 0)
soft = cv2.GaussianBlur(np.tile(m[..., 0], (2, 2)), (0, 0), 1.2)
gx, gy = (np.roll(soft, -1, 1) - np.roll(soft, 1, 1)), (np.roll(soft, -1, 0) - np.roll(soft, 1, 0))
relief = np.stack([.5 + gx * 1.2, .5 - gy * 1.2, .85 - soft * .6], -1)[512:1536, 512:1536]
relief = np.roll(relief, (512, 512), (0, 1))
save(Image.fromarray((np.clip(relief, 0, 1) * 255).astype(np.uint8)).resize((512, 512), Image.LANCZOS), 'sheet_n.jpg', 76, 0)
if not SKY:  # tools/neon.py paints the night
    print('total %.2f MB' % (total / 1e6))
    raise SystemExit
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
with open(os.path.join(cache, f'sky_{sys.argv[2]}.pfm'), 'wb') as f:
    f.write(b'PF\n512 256\n-1.0\n' + bake[::-1].astype('<f4').tobytes())
top = soft[:H * 9 // 16]  # below that is always ground
save(Image.fromarray((np.sqrt(np.clip(top / 4, 0, 1)) * 255 + .5).astype(np.uint8)), 'sky.jpg', 80)
print('total %.2f MB' % (total / 1e6))
