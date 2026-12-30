#!/usr/bin/env python3
"""Real objects for all photographic maps: scans from polyhaven.com (CC0), reduced to a few hundred triangles, their
photographs packed into one picture together with photographed plants and our own graffiti.
usage: things.py CACHE data/things   needs Pillow, numpy, opencv-python-headless and meshoptimizer
Fonts of the graffiti: Sedgwick Ave Display, Permanent Marker, Bangers, Rubik (all OFL/Apache, only their letters are drawn).
Writes things.jpg (colour), things_a.jpg (where it is solid) and things.bin, see render/things.h."""
import ctypes, json, math, os, struct, sys, urllib.request
os.makedirs(sys.argv[2], exist_ok=True)
import cv2, meshoptimizer, numpy as np
from meshoptimizer._loader import lib
from PIL import Image, ImageDraw, ImageFilter, ImageFont
# The package forgets to declare this function, which then crashes.
_p, _f, _z = ctypes.POINTER, ctypes.c_float, ctypes.c_size_t
lib.meshopt_simplifyWithAttributes.argtypes = [_p(ctypes.c_uint), _p(ctypes.c_uint), _z, _p(_f), _z, _z, _p(_f), _z, _p(_f), _z,
                                               _p(ctypes.c_ubyte), _z, _f, ctypes.c_uint, _p(_f)]
lib.meshopt_simplifyWithAttributes.restype = _z
cache, out = sys.argv[1:3]
SIZE = 2048
atlas = np.zeros((SIZE, SIZE, 3), np.uint8) + 90
mask = np.zeros((SIZE, SIZE), np.uint8)
UA = {'User-Agent': 'texture-fetch'}
def get(url, f):
    f = os.path.join(cache, f)
    if not os.path.exists(f):
        os.makedirs(os.path.dirname(f), exist_ok=True)
        open(f, 'wb').write(urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60).read())
    return f
def model(name):
    """Triangles of a scan: position (z up), normal, uv, material; and its pictures."""
    j = json.load(open(get('https://api.polyhaven.com/files/' + name, f'models/{name}/files.json')))['gltf']['1k']['gltf']
    d = os.path.dirname(get(j['url'], f'models/{name}/{name}.gltf'))
    for k, v in j['include'].items():
        assert '..' not in k
        get(v['url'], f'models/{name}/{k}')
    g = json.load(open(f'{d}/{name}.gltf'))
    buf = [open(f'{d}/' + b['uri'], 'rb').read() for b in g['buffers']]
    def acc(i):
        a = g['accessors'][i]
        v = g['bufferViews'][a['bufferView']]
        n = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[a['type']]
        t = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[a['componentType']]
        o = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        s = v.get('byteStride') or n * np.dtype(t).itemsize
        raw = np.frombuffer(buf[v['buffer']], np.uint8, count=s * (a['count'] - 1) + n * np.dtype(t).itemsize, offset=o)
        idx = np.arange(a['count'])[:, None] * s + np.arange(n * np.dtype(t).itemsize)
        return raw[idx].copy().view(t).reshape(-1, n)
    parts = []
    def walk(i, m):
        n = g['nodes'][i]
        if 'matrix' in n:
            l = np.array(n['matrix'], float).reshape(4, 4).T
        else:
            x, y, z, w = n.get('rotation', [0, 0, 0, 1])
            r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                          [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                          [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
            l = np.eye(4)
            l[:3, :3] = r * np.array(n.get('scale', [1, 1, 1]))
            l[:3, 3] = n.get('translation', [0, 0, 0])
        m = m @ l
        if 'mesh' in n:
            for p in g['meshes'][n['mesh']]['primitives']:
                a = p['attributes']
                pos = acc(a['POSITION']) @ m[:3, :3].T + m[:3, 3]
                nor = acc(a['NORMAL']) @ np.linalg.inv(m[:3, :3])
                nor /= np.maximum(np.linalg.norm(nor, axis=1, keepdims=True), 1e-9)
                up = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)  # y up becomes z up
                parts.append((n.get('name', ''), pos @ up.T, nor @ up.T, acc(a[min(k for k in a if 'TEXCOORD' in k)])[:, :2].astype(float) if any('TEXCOORD' in k for k in a) else np.zeros((len(pos), 2)),
                              acc(p['indices'])[:, 0].astype(np.uint32), p.get('material', 0)))
        for c in n.get('children', []):
            walk(c, m)
    for r in g['scenes'][g.get('scene', 0)]['nodes']:
        walk(r, np.eye(4))
    pics = []
    for m in g['materials']:
        t = m['pbrMetallicRoughness'].get('baseColorTexture')
        p = Image.open(f'{d}/' + urllib.request.unquote(g['images'][g['textures'][t['index']]['source']]['uri'])) if t else None
        pics.append((p, m.get('name')))
    # A separate picture of what is solid, where there is one.
    alpha = [f for f in os.listdir(f'{d}/textures') if 'alpha' in f] if os.path.isdir(f'{d}/textures') else []
    return parts, pics, (Image.open(f'{d}/textures/' + alpha[0]).convert('L') if alpha else None)
def cell(x, y, w, h, img, alpha=None):
    atlas[y:y + h, x:x + w] = np.asarray(img.convert('RGB').resize((w, h), Image.LANCZOS))
    mask[y:y + h, x:x + w] = 255 if alpha is None else np.asarray(alpha.resize((w, h), Image.LANCZOS))
meshes = []
def solid(name, cells, budgets, size=None, tint=1.0):
    parts, pics, _ = model(name)
    for k, (x, y, s) in enumerate(cells):
        im = pics[k][0].convert('RGB')
        if tint != 1:
            im = im.point(lambda v: min(255, int(v * tint)))
        cell(x, y, s, s, im)
    P = np.concatenate([p[1] for p in parts])
    N = np.concatenate([p[2] for p in parts])
    U = np.concatenate([p[3] for p in parts])
    M = np.concatenate([np.full(len(p[1]), p[5]) for p in parts])
    o, I = 0, []
    for p in parts:
        I.append(p[4] + o)
        o += len(p[1])
    I = np.concatenate(I).astype(np.uint32)
    lo, hi = P.min(0), P.max(0)
    P = P - [(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]]
    if size:
        P = P * size
    e = P.max(0) - P.min(0)
    lods = []
    for want in budgets:
        J = I
        if len(I) > want * 3:
            dst = np.zeros(len(I), np.uint32)
            pos, att = P.astype(np.float32).copy(), np.concatenate([N * .5, U], 1).astype(np.float32).copy()
            best = None
            for weight, options in ((1, 0), (.3, 32), (.05, 32), (1, 8), (.05, 8 | 32)):  # prune loose bits, then also cut across seams
                n = meshoptimizer.simplify_with_attributes(dst, I, pos, att, np.array([.5, .5, .5, 1, 1], np.float32) * weight,
                                                           target_index_count=want * 3, target_error=1.0, options=options)
                off = abs(math.log(max(n, 1) / (want * 3)))
                if best is None or off < best[0]:
                    best = off, dst[:n].copy()
                if off < .2:
                    break
            J = best[1]
        used, J = np.unique(J, return_inverse=True)
        lods.append((used, J.reshape(-1)))
    uv = np.zeros_like(U)
    for k, (x, y, s) in enumerate(cells):
        q = M == k
        if not q.any():
            continue
        u = U[q] - np.floor(U[q].min(0) + 1e-3)
        uv[q] = (np.clip(u, .002, .998) * s + [x, y]) / SIZE
    print(f'{name:28s}', [len(j) // 3 for _, j in lods], 'of', len(I) // 3, 'size', e.round(2), 'uv', U.min(0).round(2), U.max(0).round(2))
    meshes.append((name, e, [(P[u], N[u], uv[u], j) for u, j in lods]))
def card(name, x, y, w, h, wide=1.2, copies=1, turn=0.0, tree=None):
    """A photograph of a plant, taken from the side without perspective. Returns its real width and height.
    The scans hold several sprigs in a row; they are gathered into one clump, wide times their height across.
    tree: only the parts with this in their name, as they stand."""
    parts, pics, alpha = model(name)
    rng = np.random.default_rng(5)
    tallest = max(np.ptp(p[1][:, 2]) for p in parts)
    clump = []
    for k in range(copies):
        for i, p in enumerate(parts):
            a, c = rng.uniform(0, 6.28), p[1] - [*(p[1][p[1][:, 2] < p[1][:, 2].min() + .1 * np.ptp(p[1][:, 2]), :2].mean(0)), p[1][:, 2].min()]
            m = np.array([[math.cos(a), -math.sin(a), 0], [math.sin(a), math.cos(a), 0], [0, 0, 1]])
            t = ((k * len(parts) + i + .5) / (len(parts) * copies) - .5) * 2
            grow = 1 - .45 * abs(t) * rng.uniform(.5, 1)
            clump.append((p[0], c @ m.T * grow + [t * wide * tallest / 2, rng.uniform(-.3, .3) * wide * tallest, 0], p[2] @ m.T) + p[3:])
    parts = clump if len(clump) > 1 and tree is None else parts
    if tree is not None:
        parts = [p for p in parts if tree in p[0]]
        low = min(p[1][:, 2].min() for p in parts)
        foot = np.concatenate([p[1][p[1][:, 2] < low + .5] for p in parts])
        mid = np.array([*np.median(foot[:, :2], 0), 0])
        parts = [(p[0], p[1] - mid) + p[2:] for p in parts]
        whole = sum(np.linalg.norm(np.cross(p[1][p[4][1::3]] - p[1][p[4][0::3]], p[1][p[4][2::3]] - p[1][p[4][0::3]]), axis=1).sum() for p in parts)
    q = 3
    P, C, A, Z = [], [], [], []
    for p in parts:
        tri = p[4].reshape(-1, 3)
        a, b, c = (p[1][tri[:, i]] for i in range(3))
        area = np.linalg.norm(np.cross(b - a, c - a), axis=1)
        if area.sum() <= 0:
            continue
        pick = rng.choice(len(tri), 6000000 // len(parts) if tree is None else int(9e6 * area.sum() / whole), p=area / area.sum())
        r1, r2 = np.sqrt(rng.random(len(pick))), rng.random(len(pick))
        k = np.stack([1 - r1, r1 * (1 - r2), r1 * r2], 1)
        pos = sum(p[1][tri[pick, i]] * k[:, i:i + 1] for i in range(3))
        nor = sum(p[2][tri[pick, i]] * k[:, i:i + 1] for i in range(3))
        uv = sum(p[3][tri[pick, i]] * k[:, i:i + 1] for i in range(3)) % 1
        im = pics[p[5]][0]
        full = np.asarray(im.convert('RGBA'))
        H, W = full.shape[:2]
        px = full[(uv[:, 1] * H).astype(int) % H, (uv[:, 0] * W).astype(int) % W]
        al = px[:, 3]
        if alpha is not None:
            aa = np.asarray(alpha)
            al = aa[(uv[:, 1] * aa.shape[0]).astype(int) % aa.shape[0], (uv[:, 0] * aa.shape[1]).astype(int) % aa.shape[1]]
        keep = (al > 128) & (px[:, :3].max(1) > 26)  # some scans are black where they should be empty
        shade = .80 + .20 * np.abs(nor[keep, 2:3])
        P.append(pos[keep]), C.append(px[keep, :3] * shade)
    P, C = np.concatenate(P), np.concatenate(C)
    ca, sa = math.cos(turn), math.sin(turn)
    X, Y, Zz = P[:, 0] * ca - P[:, 1] * sa, P[:, 0] * sa + P[:, 1] * ca, P[:, 2]
    x0, x1 = np.percentile(X, [.3, 99.7])
    z0, z1 = max(np.percentile(Zz, .3), -.02), Zz.max()
    s = min((w - 4) / (x1 - x0), (h - 3) / (z1 - z0)) * q
    cx = (x0 + x1) / 2 if tree is None else 0
    if tree is not None:
        s = min((w - 4) / 2 / max(-x0, x1), (h - 3) / (z1 - z0)) * q
    px = np.floor((X - cx) * s + w * q / 2).astype(int)
    py = np.floor(h * q - q - (Zz - z0) * s).astype(int)
    ok = (px >= 0) & (px < w * q) & (py >= 0) & (py < h * q)
    order = np.argsort(-Y[ok])  # nearest last
    big, al = np.zeros((h * q, w * q, 3)), np.zeros((h * q, w * q))
    depth = np.clip((Y[ok] - Y.min()) / max(np.ptp(Y), 1e-6), 0, 1)[:, None]
    high = np.clip((Zz[ok] - z0) / (z1 - z0), 0, 1)[:, None]
    big[py[ok][order], px[ok][order]] = (C[ok] * (1.30 - .45 * depth) * (.66 + .42 * high))[order]
    al[py[ok][order], px[ok][order]] = 1
    al = cv2.morphologyEx(al, cv2.MORPH_CLOSE, np.ones((3, 3)))
    # Colour spreads into the empty parts so that the edges stay clean when seen from afar.
    w0 = (big.sum(2) > 0).astype(np.float64)
    fill, wt = big * w0[..., None], w0.copy()
    for k in (3, 7, 15, 41, 121):
        f2, w2 = cv2.blur(big * w0[..., None], (k, k)), cv2.blur(w0, (k, k))
        need = wt <= 0
        fill[need] = (f2 / np.maximum(w2, 1e-9)[..., None])[need]
        wt[need] = w2[need]
    fill[wt <= 0] = (big.sum((0, 1)) / max(w0.sum(), 1))
    c = cv2.resize(fill, (w, h), interpolation=cv2.INTER_AREA)
    a = np.clip(cv2.resize(al, (w, h), interpolation=cv2.INTER_AREA) * 1.5, 0, 1)
    atlas[y:y + h, x:x + w] = np.clip(c, 0, 255)
    mask[y:y + h, x:x + w] = a * 255
    print(f'{name:28s} card, {w * q / s:.2f} x {h * q / s:.2f} m, {100 * (a > .5).mean():.0f} % solid')
    return w * q / s, h * q / s
# --- graffiti
def font(n, s):
    lic = 'apache' if n.startswith('PermanentMarker') else 'ofl'
    d = n.split('-')[0].lower()
    return ImageFont.truetype(get(f'https://raw.githubusercontent.com/google/fonts/main/{lic}/{d}/{n}.ttf', f'fonts/{n}.ttf'), s)
def noise(w, h, f, seed):
    r = np.random.default_rng(seed)
    n = np.zeros((h, w))
    for o in range(4):
        n += cv2.resize(r.random((max(2, h * f * 2 ** o // 1000), max(2, w * f * 2 ** o // 1000))), (w, h), interpolation=cv2.INTER_CUBIC) / 2 ** o
    return (n - n.min()) / np.ptp(n)
def spread(m, r):
    return cv2.dilate(m, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2 * r + 1, 2 * r + 1)))
def piece(x, y, w, h, text, face, top, low, line, halo, seed):
    """A big painted name: fat letters that lean and jump, a fade inside, outline, shadow and drips."""
    q = 2
    W, H = w * q, h * q
    rng = np.random.default_rng(seed)
    m = Image.new('L', (W, H))
    f = font(face, int(H * .70))
    wide = [f.getlength(c) for c in text]
    k = min(1.0, (W * .90) / (sum(wide) * .90))
    f = font(face, int(H * .70 * k))
    wide = [f.getlength(c) * .90 for c in text]
    at = (W - sum(wide)) / 2
    inner = np.zeros((H, W), np.uint8)
    lines = np.zeros((H, W), np.uint8)
    for i, c in enumerate(text):
        g = Image.new('L', (W, H))
        ImageDraw.Draw(g).text((at + wide[i] / 2, H * .50 + rng.uniform(-.05, .05) * H), c, font=f, fill=255, anchor='mm')
        g = np.asarray(g.rotate(rng.uniform(-9, 9), center=(at + wide[i] / 2, H / 2), resample=Image.BICUBIC))
        g = spread(g, int(H * .012))
        edge = spread(g, int(H * .016))
        inner = np.where(edge > 127, 0, inner).astype(np.uint8)  # each letter lies over the one before
        lines = np.maximum(np.where(edge > 127, 0, lines), edge).astype(np.uint8)
        inner = np.maximum(inner, g)
        at += wide[i]
    shadow = np.roll(spread(lines, int(H * .012)), (int(H * .035), int(-H * .03)), (0, 1))
    glow = spread(np.maximum(lines, shadow), int(H * .035))
    # drips
    drip = np.zeros((H, W), np.uint8)
    ys, xs = np.nonzero(lines > 127)
    for _ in range(9):
        c = rng.integers(len(xs))
        col = xs[c]
        b = ys[xs == col].max()
        n = int(rng.uniform(.05, .22) * H)
        t = int(rng.uniform(2, 4) * q / 2 + 1)
        cv2.line(drip, (int(col), int(b)), (int(col), int(min(H - 1, b + n))), 255, t), cv2.circle(drip, (int(col), int(min(H - 1, b + n))), t, 255, -1)
    img = np.zeros((H, W, 3))
    a = np.maximum(glow, drip) / 255.
    img[:] = halo
    yy = np.linspace(0, 1, H)[:, None, None]
    fade = np.clip((yy - .25) / .5 + (noise(W, H, 12, seed)[..., None] - .5) * .5, 0, 1)
    fillc = np.array(top) * (1 - fade) + np.array(low) * fade
    for layer, colr in ((shadow, np.array(line) * .8), (lines, np.array(line)), (drip, np.array(line)), (inner, fillc)):
        l = (layer / 255.)[..., None]
        img = img * (1 - l) + colr * l
    shine = np.clip(inner.astype(float) - np.roll(inner, (int(H * .022), int(H * .016)), (0, 1)), 0, 255)[..., None] / 255
    img = img * (1 - shine * .75) + 245 * shine * .75
    finish(x, y, w, h, img, a, seed)
def finish(x, y, w, h, img, a, seed):
    H, W = a.shape
    img = img * (.86 + .22 * noise(W, H, 60, seed + 1)[..., None])  # paint is never even
    worn = np.clip((noise(W, H, 14, seed + 2) * .6 + noise(W, H, 90, seed + 3) * .4 - .33) * 9, 0, 1)
    c = cv2.resize(img, (w, h), interpolation=cv2.INTER_AREA)
    al = cv2.resize(a * worn, (w, h), interpolation=cv2.INTER_AREA)
    atlas[y:y + h, x:x + w] = np.clip(c, 0, 255)
    mask[y:y + h, x:x + w] = np.clip(al, 0, 1) * 255
def tag(x, y, w, h, text, face, col, seed, lean=8, bar=False):
    q = 3
    W, H = w * q, h * q
    m = Image.new('L', (W, H))
    f = font(face, int(H * .62))
    f = font(face, int(H * .62 * min(1, W * .86 / max(f.getlength(text), 1))))
    d = ImageDraw.Draw(m)
    d.text((W / 2, H * .47), text, font=f, fill=255, anchor='mm')
    if bar:
        d.line([(W * .1, H * .86), (W * .55, H * .80), (W * .92, H * .84)], fill=255, width=int(H * .035))
    a = np.asarray(m.rotate(lean, resample=Image.BICUBIC)).astype(float) / 255
    a = np.maximum(a, cv2.GaussianBlur(a, (0, 0), H * .012) * .8)
    rng = np.random.default_rng(seed)
    ys, xs = np.nonzero(a > .6)
    for _ in range(5):
        c = rng.integers(len(xs))
        n = int(rng.uniform(.06, .28) * H)
        cv2.line(a, (int(xs[c]), int(ys[c])), (int(xs[c]), int(min(H - 2, ys[c] + n))), .95, max(2, int(H * .010)))
    finish(x, y, w, h, np.zeros((H, W, 3)) + col, a, seed)
def sign(x, y, w, h):
    """The stencil every factory has."""
    q = 3
    im = Image.new('RGB', (w * q, h * q), (186, 160, 40))
    d = ImageDraw.Draw(im)
    d.rectangle([6 * q, 6 * q, (w - 6) * q, (h - 6) * q], outline=(20, 20, 18), width=4 * q)
    d.text((w * q / 2, h * q * .34), 'DANGER', font=font('Bangers-Regular', int(h * q * .34)), fill=(20, 20, 18), anchor='mm')
    d.text((w * q / 2, h * q * .70), 'KEEP OUT', font=font('Bangers-Regular', int(h * q * .24)), fill=(20, 20, 18), anchor='mm')
    a = np.asarray(im).astype(float)
    r = np.clip((noise(w * q, h * q, 40, 3) - .56) * 8, 0, 1)[..., None]
    a = a * (1 - r) + np.array([92, 46, 24]) * r
    atlas[y:y + h, x:x + w] = cv2.resize(a, (w, h), interpolation=cv2.INTER_AREA)
    mask[y:y + h, x:x + w] = 255
# The order is the one of enum Thing in core/world.h.
solid('covered_car', [(0, 0, 512), (0, 0, 512)], [2200, 700])
solid('Barrel_01', [(0, 512, 256)], [420, 120])
solid('barrel_03', [(256, 512, 256)], [420, 120])
solid('old_tyre', [(512, 512, 256)], [420, 140])
solid('metal_office_desk', [(1024, 0, 512)], [620, 220])
solid('SchoolChair_01', [(768, 512, 256)], [620, 200])
solid('painted_wooden_shelves', [(0, 768, 256)], [300, 120])
solid('concrete_road_barrier', [(256, 768, 256)], [420, 120])
solid('dead_tree_trunk_02', [(1536, 0, 512)], [600, 180])
cards = [card('shrub_02', 0, 1536, 512, 512, .8), card('nettle_plant', 512, 1536, 256, 512, .5, 2), card('grass_medium_01', 768, 1536, 512, 256, 1.6, 2),
         card('weed_plant_02', 768, 1792, 256, 256, .8, 3), card('grass_medium_02', 1024, 1792, 256, 256, .7, 3), card('fern_02', 1280, 1792, 256, 256, .6),
         card('dandelion_01', 1280, 1536, 256, 256, .8, 3), card('shrub_04', 1536, 1792, 512, 256),
         # trees
         card('fir_tree_01', 512, 0, 256, 512, tree='_a_'), card('fir_tree_01', 768, 0, 256, 512, tree='_b_'), card('jacaranda_tree', 0, 1024, 512, 512, tree=''),
         card('tree_small_02', 512, 1024, 512, 512, tree=''), card('island_tree_02', 512, 768, 512, 256, tree='')]
CARD = [(0, 1536, 512, 512), (512, 1536, 256, 512), (768, 1536, 512, 256), (768, 1792, 256, 256), (1024, 1792, 256, 256),
        (1280, 1792, 256, 256), (1280, 1536, 256, 256), (1536, 1792, 512, 256), (512, 0, 256, 512), (768, 0, 256, 512), (0, 1024, 512, 512),
        (512, 1024, 512, 512), (512, 768, 512, 256)]
piece(1024, 512, 1024, 512, 'ARKIZA', 'RubikBubbles-Regular', (40, 170, 200), (235, 235, 225), (18, 16, 24), (220, 70, 120), 11)
tag(1024, 1024, 512, 256, 'send it', 'SedgwickAveDisplay-Regular', (228, 226, 218), 31, 6, True)
tag(1536, 1024, 512, 256, 'FULL THROTTLE', 'PermanentMarker-Regular', (190, 34, 34), 37, 4)
tag(1024, 1280, 512, 256, 'kiz', 'SedgwickAveDisplay-Regular', (24, 24, 28), 41, 10, True)
tag(1536, 1280, 512, 256, 'fly low', 'SedgwickAveDisplay-Regular', (40, 90, 170), 43, -4)
sign(1536, 1536, 256, 192)
DECAL = [(1024, 512, 1024, 512), (1024, 1024, 512, 256), (1024, 1024, 512, 256), (1536, 1024, 512, 256), (1024, 1280, 512, 256),
         (1536, 1280, 512, 256), (1536, 1536, 256, 192)]
Image.fromarray(atlas).save(f'{out}/things.jpg', quality=76, optimize=True, subsampling=2)
Image.fromarray(mask).resize((1024, 1024), Image.LANCZOS).save(f'{out}/things_a.jpg', quality=70, optimize=True)
with open(f'{out}/things.bin', 'wb') as f:
    f.write(struct.pack('<4sIII', b'THG1', len(meshes), len(cards), len(DECAL)))
    for (w, h), (x, y, a, b) in zip(cards, CARD):
        f.write(struct.pack('<6f', w, h, x / SIZE, y / SIZE, (x + a) / SIZE, (y + b) / SIZE))
    for x, y, a, b in DECAL:
        f.write(struct.pack('<6f', a / b, 1, x / SIZE, y / SIZE, (x + a) / SIZE, (y + b) / SIZE))
    for name, e, lods in meshes:
        f.write(struct.pack('<3f', *e))
        for p, n, u, j in lods:
            f.write(struct.pack('<II', len(p), len(j)))
            f.write(np.round(p / (e.max() / 32000)).astype('<i2').tobytes())
            f.write(np.round(n * 127).astype('i1').tobytes())
            f.write(np.round(np.clip(u, 0, 1) * 65535).astype('<u2').tobytes())
            f.write(j.astype('<u2').tobytes())
for n in ('things.jpg', 'things_a.jpg', 'things.bin'):
    print(n, os.path.getsize(f'{out}/{n}'))
