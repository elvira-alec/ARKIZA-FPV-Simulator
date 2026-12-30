#!/usr/bin/env python3
"""Fetches the photographs of a map from polyhaven.com (all CC0) and packs them for the game.
usage: photographs.py CACHE MAP   needs Pillow, numpy and opencv-python-headless
       photographs.py CACHE --hd data_hd   builds the surfaces of the optional HD pack from the same photographs, see hd_pack() below
tools/looks/MAP.json says which. Each surface becomes NAME.jpg (colour) and NAME_n.jpg (slope x, slope y, height); the sky becomes sky.jpg (square root of
a quarter of the light) and, for tools/bake.cpp, CACHE/sky.pfm."""
import json, os, sys, urllib.request
import cv2, numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
def hd_pack(cache, out):
    """The same surfaces at 4096 pixels (colour), 2048 (slope x, slope y, height) and 1024 (roughness, 128 is the average), each picture
    once however many maps use it. MAP.txt says for every layer of a map: picture, how much of its colour is kept, and a factor for
    red, green and blue that gives it the average of the normal picture. So the baked light and the colours still fit."""
    import cv2, numpy as np
    from PIL import Image
    from concurrent.futures import ThreadPoolExecutor
    os.makedirs(cache, exist_ok=True), os.makedirs(out + '/surfaces', exist_ok=True)
    def get(url):
        f = os.path.join(cache, os.path.basename(url))
        if not os.path.exists(f):
            r = urllib.request.Request('https://dl.polyhaven.org/file/ph-assets/' + url, headers={'User-Agent': 'texture-fetch'})
            data = urllib.request.urlopen(r, timeout=300).read()
            open(f, 'wb').write(data)
        return f
    def tex(n, maps, size, flag=cv2.IMREAD_COLOR):
        for m in maps:
            try:
                a = cv2.imread(get(f'Textures/jpg/4k/{n}/{n}_{m}_4k.jpg'), flag)
                return a if a.shape[0] == size else cv2.resize(a, (size, size), interpolation=cv2.INTER_AREA)
            except urllib.error.HTTPError:
                pass
        raise SystemExit(f'{n}: no {maps}')
    def even(a, much=.85):  # as below, only the slow part at 512 pixels
        n = 512
        s = cv2.resize(a, (n, n), interpolation=cv2.INTER_AREA).astype(np.float32) + 1
        low = cv2.GaussianBlur(np.tile(s, (3, 3, 1)), (0, 0), n / 11)[n:2 * n, n:2 * n]
        k = np.clip(s.mean((0, 1)) / low, .5, 2) ** much
        return np.clip(a * cv2.resize(k, a.shape[1::-1], interpolation=cv2.INTER_LINEAR), 0, 255).astype(np.uint8)
    def save(name, a, q, fine=False):
        s = cv2.IMWRITE_JPEG_SAMPLING_FACTOR_444 if fine else cv2.IMWRITE_JPEG_SAMPLING_FACTOR_420
        cv2.imwrite(f'{out}/surfaces/{name}.jpg', a, [cv2.IMWRITE_JPEG_QUALITY, q, cv2.IMWRITE_JPEG_OPTIMIZE, 1, cv2.IMWRITE_JPEG_SAMPLING_FACTOR, s])
    def relief(n):
        nor = tex(n, ['nor_gl'], 2048)
        h = tex(n, ['disp', 'height'], 2048, cv2.IMREAD_GRAYSCALE).astype(np.float32)
        lo, hi = np.percentile(h[::4, ::4], [.5, 99.5])
        save(n + '_n', np.dstack([np.clip((h - lo) / max(hi - lo, 1e-6), 0, 1) * 255, nor[..., 1], nor[..., 2]]).astype(np.uint8), 82, True)
        r = tex(n, ['rough'], 1024, cv2.IMREAD_GRAYSCALE).astype(np.float32)
        save(n + '_r', np.clip(r * 128 / max(r.mean(), 1), 0, 255).astype(np.uint8), 80)
    looks = {f[:-5]: json.load(open(f'{HERE}/looks/{f}')) for f in sorted(os.listdir(HERE + '/looks')) if f.endswith('.json')}
    used = sorted({l[0] for k in looks.values() for l in k['layers'].values()})
    def surface(n):
        save(n, even(tex(n, ['diff', 'col', 'diffuse'], 4096)), 76), relief(n)
    with ThreadPoolExecutor(2) as pool:
        list(pool.map(surface, used))
    # Painted metal, as below: rust eats through paint. The pictures it is made of are larger here, so the edges of the spots are sharp.
    for amount in sorted({k['paint'].get('amount', 1) for k in looks.values()}):
        P = looks['bando']['paint']
        spots, grain, rust = (tex(P[k], ['diff'], 2048).astype(np.float32) for k in ('spots', 'grain', 'rust'))
        grain = grain @ np.array([.114, .587, .299], np.float32)
        m = amount * np.clip((1 - spots[..., 0] / np.maximum(spots[..., 2], 1) - .50) / .35, 0, 1)[..., None]
        paint = np.repeat((185 * (grain / grain.mean()) ** .8)[..., None], 3, 2) * (.80 + .20 * spots[..., 2:] / spots[..., 2].max())
        name = 'sheet_%d' % round(amount * 100)
        save(name, even(np.clip(paint * (1 - m) + rust * 1.1 * m, 0, 255).astype(np.uint8), .6), 82, True)
        soft = cv2.GaussianBlur(np.tile(m[..., 0], (2, 2)), (0, 0), 2)[1024:3072, 1024:3072]
        soft = np.roll(soft, (1024, 1024), (0, 1))
        gx, gy = np.roll(soft, -1, 1) - np.roll(soft, 1, 1), np.roll(soft, -1, 0) - np.roll(soft, 1, 0)
        save(name + '_n', (np.clip(np.stack([.85 - soft * .6, .5 - gy * 2, .5 + gx * 2], -1), 0, 1) * 255).astype(np.uint8), 82, True)
        save(name + '_r', np.clip(128 * (.8 + soft * .9) + .3 * (cv2.resize(grain, (2048, 2048)) - grain.mean()), 0, 255).astype(np.uint8)[::2, ::2], 80)
    for M, look in looks.items():
        with open(f'{out}/{M}.txt', 'w') as f:
            rows = [(k, v[0]) for k, v in look['layers'].items()] + [('sheet', 'sheet_%d' % round(look['paint'].get('amount', 1) * 100))]
            for ours, n in rows:
                a = cv2.resize(cv2.imread(f'{out}/surfaces/{n}.jpg'), (512, 512), interpolation=cv2.INTER_AREA).astype(np.float32)
                keep = look.get('desaturate', {}).get(ours, 1)
                grey = (a @ np.array([.114, .587, .299], np.float32))[..., None]
                now, then = (grey + (a - grey) * keep).mean((0, 1)), cv2.imread(f'data/{M}/{ours}.jpg').astype(np.float32).mean((0, 1))
                f.write('%s %s %g %.3f %.3f %.3f\n' % ((ours, n, keep) + tuple((then / np.maximum(now, 1))[::-1])))
        # The sky with four times the pixels, as bright as the normal one.
        old = cv2.imread(get(f'HDRIs/hdr/4k/{look["sky"]}_4k.hdr'), -1)
        gain = .42 / np.median((old[..., ::-1] @ np.array([.2126, .7152, .0722], np.float32))[:old.shape[0] // 2 - 40])
        f = f'{out}/surfaces/{look["sky"]}.jpg'
        if not os.path.exists(f):
            hdr = np.minimum(cv2.imread(get(f'HDRIs/hdr/8k/{look["sky"]}_8k.hdr'), -1) * gain, 4)
            sky = (np.sqrt(np.clip(hdr[:hdr.shape[0] * 9 // 16] / 4, 0, 1)) * 255 + .5).astype(np.uint8)
            cv2.imwrite(f, sky, [cv2.IMWRITE_JPEG_QUALITY, 84, cv2.IMWRITE_JPEG_OPTIMIZE, 1])
        open(f'{out}/{M}.txt', 'a').write(f'sky {look["sky"]} 1 1 1 1\n')
    print('%.0f MB' % (sum(os.path.getsize(f'{out}/surfaces/{f}') for f in os.listdir(out + '/surfaces')) / 1e6))
if sys.argv[2] == '--hd':
    hd_pack(sys.argv[1], sys.argv[3])
    sys.exit()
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
