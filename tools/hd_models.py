#!/usr/bin/env python3
"""Trees, bushes, plants and stones of the optional HD pack: scans and models from polyhaven.com (all CC0) in several levels of detail.
usage: hd_models.py CACHE data_hd   needs numpy, scipy, Pillow, opencv-python-headless and meshoptimizer
Writes models.bin and the pictures NAME.jpg (colour) and NAME_m.jpg (slope x, slope y, where it is solid), read by src/render/grove.cpp.
A tree of the scan has up to 60,000 separate leaves of some 24 triangles. Near: each becomes one quad in its own plane with the photograph
of the leaf. Farther away: pictures of whole clumps of the same tree, placed where the clumps are. Far: the whole tree from eight sides."""

import json, math, os, struct, sys, urllib.request
import cv2, numpy as np, meshoptimizer
from PIL import Image
from scipy.cluster.vq import kmeans2
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
import ctypes
from meshoptimizer._loader import lib

_p, _f, _z = ctypes.POINTER, ctypes.c_float, ctypes.c_size_t  # the package forgets to declare this function, which then crashes
lib.meshopt_simplifyWithAttributes.argtypes = [
    _p(ctypes.c_uint),
    _p(ctypes.c_uint),
    _z,
    _p(_f),
    _z,
    _z,
    _p(_f),
    _z,
    _p(_f),
    _z,
    _p(ctypes.c_ubyte),
    _z,
    _f,
    ctypes.c_uint,
    _p(_f),
]
lib.meshopt_simplifyWithAttributes.restype = _z
cache, out = sys.argv[1:3]
os.makedirs(out + '/models', exist_ok=True)
rng = np.random.default_rng(7)


def get(url, f):
    f = os.path.join(cache, f)
    if not os.path.exists(f):
        os.makedirs(os.path.dirname(f), exist_ok=True)
        data = urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'texture-fetch'}), timeout=300).read()
        open(f, 'wb').write(data)
    return f


def scan(name):
    """Parts of a model: name, material, positions (z up), normals, uv, triangles. And its pictures: colour RGBA and normals by material."""
    files = json.load(open(get('https://api.polyhaven.com/files/' + name, f'files/{name}.json')))
    j = files['gltf']['2k']['gltf']
    d = os.path.dirname(get(j['url'], f'models/{name}/{name}.gltf'))
    for k, v in j['include'].items():
        assert '..' not in k
        get(v['url'], f'models/{name}/{k}')
    g = json.load(open(f'{d}/{name}.gltf'))
    buf = [np.fromfile(f'{d}/' + b['uri'], np.uint8) for b in g['buffers']]

    def acc(i):
        a = g['accessors'][i]
        v = g['bufferViews'][a['bufferView']]
        n = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[a['type']]
        t = {5126: '<f4', 5125: '<u4', 5123: '<u2', 5121: 'u1'}[a['componentType']]
        return np.frombuffer(buf[v['buffer']], t, a['count'] * n, v.get('byteOffset', 0) + a.get('byteOffset', 0)).reshape(-1, n)

    parts = []
    for n in g['nodes']:
        if 'mesh' not in n:
            continue
        x, y, z, w = n.get('rotation', [0, 0, 0, 1])
        r = np.array(
            [
                [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
            ]
        ) * np.array(n.get('scale', [1, 1, 1]))
        up = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float) @ r
        for p in g['meshes'][n['mesh']]['primitives']:
            a = p['attributes']
            uv = (
                acc(a[min(k for k in a if 'TEXCOORD' in k)]).astype(float)
                if any('TEXCOORD' in k for k in a)
                else np.zeros((len(acc(a['POSITION'])), 2))
            )
            N = acc(a['NORMAL']) @ up.T
            parts.append(
                (
                    n.get('name', ''),
                    g['materials'][p['material']]['name'],
                    acc(a['POSITION']) @ up.T,
                    N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9),
                    uv,
                    acc(p['indices']).reshape(-1, 3).astype(np.int64),
                )
            )
    pics = {}
    for m in g['materials']:

        def pic(t):
            return Image.open(f'{d}/' + urllib.request.unquote(g['images'][g['textures'][t['index']]['source']]['uri'])) if t else None

        c, n = pic(m['pbrMetallicRoughness'].get('baseColorTexture')), pic(m.get('normalTexture'))
        if c is None:
            continue
        stem = os.path.basename(c.filename).split('_diff')[0][len(name) :].strip('_')
        al = [k for k in files if k.lower() == (stem + '_alpha').strip('_')]
        solid = None
        if al:
            e = files[al[0]]['2k']
            e = e.get('png') or e.get('jpg')
            solid = Image.open(get(e['url'], f'models/{name}/{os.path.basename(e["url"])}')).convert('L').resize(c.size)
            if solid.getextrema()[1] > 255:
                solid = None
        c = c.convert('RGB')
        c.putalpha(solid if solid else Image.new('L', c.size, 255))
        pics[m['name']] = np.asarray(c), np.asarray((n.convert('RGB') if n else Image.new('RGB', c.size, (128, 128, 255))).resize(c.size))
    return parts, pics


def pieces(P, I):
    """Which connected piece each triangle belongs to."""
    q = np.unique(np.round(P * 2e4).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1)
    J = q[I]
    n = q.max() + 1
    c, l = connected_components(
        coo_matrix((np.ones(len(J) * 2, np.int8), (np.r_[J[:, 0], J[:, 1]], np.r_[J[:, 1], J[:, 2]])), shape=(n, n)), directed=False
    )
    return c, l[J[:, 0]]


def look(img, uv):
    h, w = img.shape[:2]
    return img[np.floor(uv[:, 1] % 1 * h).astype(int) % h, np.floor(uv[:, 0] % 1 * w).astype(int) % w]


def spread(rgb, solid):
    """Colour runs into the empty parts, so that the edges stay clean from afar."""
    a = np.clip((solid - 0.3) * 3, 0, 1).astype(np.float32)
    fill, w = rgb.astype(np.float32) * a[..., None], a.copy()
    done = np.where(a[..., None] > 0.5, rgb, 0).astype(np.float32)
    have = a > 0.5
    for k in (5, 15, 45, 151, 501):
        f2, w2 = cv2.blur(fill, (k, k)), cv2.blur(w, (k, k))
        need = ~have & (w2 > 1e-4)
        done[need] = (f2 / np.maximum(w2, 1e-9)[..., None])[need]
        have |= need
    return done


class Sheet:
    """The picture of one model."""

    def __init__(s, size):
        s.rgb, s.m = np.zeros((size, size, 3), np.uint8) + 90, np.zeros((size, size, 3), np.uint8) + np.array([128, 128, 255], np.uint8)
        s.n = size

    def put(s, x, y, w, h, rgba, nor, crop=(0, 0, 1, 1), clean=True):
        H, W = rgba.shape[:2]
        x0, y0, x1, y1 = (int(round(v)) for v in (crop[0] * W, crop[1] * H, crop[2] * W, crop[3] * H))
        c, n = (cv2.resize(a[y0:y1, x0:x1], (w, h), interpolation=cv2.INTER_AREA) for a in (rgba, nor))
        s.rgb[y : y + h, x : x + w] = np.clip(spread(c[..., :3], c[..., 3] / 255) if clean and c[..., 3].min() < 200 else c[..., :3], 0, 255)
        s.m[y : y + h, x : x + w] = np.dstack([n[..., 0], n[..., 1], c[..., 3]])

    def save(s, name, q=84):
        Image.fromarray(s.rgb).save(f'{out}/models/{name}.jpg', quality=q, optimize=True)
        Image.fromarray(s.m).save(f'{out}/models/{name}_m.jpg', quality=80, optimize=True, subsampling=0)


def paint(q, frame, half, size, up=3, thin=1.25):
    """Picture of a cloud of points {pos, normal, colour, solid} seen along the third axis of frame, half: half its size in both directions."""
    P, N, C = q
    a = P @ frame.T
    w, h = size
    x, y = ((a[:, 0] / half[0] * 0.5 + 0.5) * w * up).astype(int), ((0.5 - a[:, 1] / half[1] * 0.5) * h * up).astype(int)
    ok = (x >= 0) & (x < w * up) & (y >= 0) & (y < h * up)
    x, y, a, N, C = x[ok], y[ok], a[ok], N[ok] @ frame.T, C[ok]
    N = N * np.where(N[:, 2:] < 0, -1, 1)
    o = np.argsort(a[:, 2])
    big, nb, al = np.zeros((h * up, w * up, 3), np.float32), np.zeros((h * up, w * up, 3), np.float32), np.zeros((h * up, w * up), np.float32)
    big[y[o], x[o]], nb[y[o], x[o]], al[y[o], x[o]] = C[o], N[o], 1
    al = cv2.morphologyEx(al, cv2.MORPH_CLOSE, np.ones((3, 3)))
    hit = (big.sum(2) > 0).astype(np.float32)
    c, n, k = (cv2.resize(cv2.blur(v, (3, 3)), (w, h), interpolation=cv2.INTER_AREA) for v in (big, nb, hit))
    a_ = np.clip(cv2.resize(al, (w, h), interpolation=cv2.INTER_AREA) * thin, 0, 1)
    c, n = c / np.maximum(k, 1e-3)[..., None], n / np.maximum(k, 1e-3)[..., None]
    n = n / np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-3)
    return np.dstack([np.clip(c, 0, 255), a_ * 255]).astype(np.uint8), (np.clip(n * 0.5 + 0.5, 0, 1) * 255).astype(np.uint8)


def simplify(P, N, U, I, want, prune=True):
    """Fewer triangles; returns the triangles."""
    I = I.astype(np.uint32).reshape(-1)
    if len(I) <= want * 3:
        return I.reshape(-1, 3)
    dst, best = np.zeros(len(I), np.uint32), None
    pos, att = np.ascontiguousarray(P, np.float32), np.concatenate([N * 0.5, U], 1).astype(np.float32)
    for weight, options in ((0.5, 0), (0.2, 32), (0.05, 40 if prune else 32), (0, 40)):
        n = meshoptimizer.simplify_with_attributes(
            dst, I, pos, att, np.array([1, 1, 1, 1, 1], np.float32) * weight, target_index_count=want * 3, target_error=1.0, options=options
        )
        off = abs(math.log(max(n, 3) / (want * 3)))
        if best is None or off < best[0]:
            best = off, dst[:n].copy()
        if off < 0.15:
            break
    return best[1].reshape(-1, 3).astype(np.int64)


class Mesh:
    def __init__(s):
        s.v, s.i, s.n = [], [], 0  # position, normal, uv, {light, sway}, leaf

    def add(s, P, N, uv, I, ao, sway, leaf):
        s.v.append(
            np.concatenate(
                [
                    P,
                    N,
                    uv,
                    np.broadcast_to(np.asarray(ao, float).reshape(-1, 1), (len(P), 1)),
                    np.broadcast_to(np.asarray(sway, float).reshape(-1, 1), (len(P), 1)),
                    np.full((len(P), 1), float(leaf)),
                ],
                1,
            )
        )
        s.i.append(I + s.n)
        s.n += len(P)

    def done(s):
        V, I = np.concatenate(s.v), np.concatenate(s.i)
        used, J = np.unique(I, return_inverse=True)
        return V[used], J.reshape(-1, 3)


models = []


def quads(m, c, x, y, n, rect, ao, sway):
    """One quad for each centre c with half axes x and y; rect: u0 v0 u1 v1, v0 is the upper edge."""
    k = len(c)
    P = np.stack([c - x - y, c + x - y, c + x + y, c - x + y], 1).reshape(-1, 3)
    r = np.broadcast_to(rect, (k, 4))
    uv = np.stack([r[:, [0, 3]], r[:, [2, 3]], r[:, [2, 1]], r[:, [0, 1]]], 1).reshape(-1, 2)
    I = (np.arange(k)[:, None] * 4 + np.array([0, 1, 2, 0, 2, 3])).reshape(-1, 3)
    m.add(P, np.repeat(n, 4, 0), uv, I, np.repeat(ao, 4), np.repeat(sway, 4), 1)


def ease(a, b, v):
    v = np.clip((v - a) / (b - a), 0, 1)
    return v * v * (3 - 2 * v)


def tree(kind, variant, name, sub, R, H, trunk, base, crown, leaves, clumps, bark=None, sheet=None):
    """R, H: usual crown radius and height in the game. trunk: its radius at the foot and where the crown begins (base, share of the height), as in the
    collision shapes. crown: lowest leaves there, share of the height. leaves: how many near; clumps: how many of them farther away."""
    parts, pics = scan(name)
    parts = [p for p in parts if sub in p[0]]
    green = [p for p in parts if 'lea' in p[1] and 'dead' not in p[1] or p[1].endswith('twig') or p[1] == 'fir_sapling_medium_twigs']
    wood = [p for p in parts if not any(p is g for g in green)]
    low = min(p[2][:, 2].min() for p in wood)
    top = max(np.percentile(p[2][:, 2], 99.9) for p in green)
    # the trunk: the largest piece of wood
    pick = max(wood, key=lambda p: np.ptp(p[2][:, 2]) + (100 if 'trunk' in p[1] or p[1] == name else 0))
    c, l = pieces(pick[2], pick[5])
    main = np.argmax(np.bincount(l))
    T = pick[2][np.unique(pick[5][l == main])]
    leafz = np.concatenate([p[2][:, 2] for p in green])
    zc, S = np.percentile(leafz, 1.5), top - low
    # Middle line and thickness of the trunk below its fork, both by height.
    zf = low + S * base
    zs = np.linspace(low + 0.02 * S, zf, 14)
    mid, rad, last = [], [], None
    for z in zs:
        q = T[np.abs(T[:, 2] - z) < S * 0.02, :2]
        if last is not None:
            q = q[np.linalg.norm(q - last, axis=1) < S * 0.12]
        if len(q) < 6:
            mid.append(mid[-1]), rad.append(rad[-1])
            continue
        o = (q.max(0) + q.min(0)) / 2
        mid.append(o), rad.append(np.median(np.linalg.norm(q - o, axis=1)))
        last = o
    mid, rad = np.array(mid), np.convolve(np.pad(rad, 2, 'edge'), np.ones(5) / 5, 'valid')
    L = np.concatenate([p[2] for p in green])
    far = np.percentile(np.linalg.norm(L[:, :2] - np.median(L[:, :2], 0), axis=1), 95)
    heart = np.median(L[:, :2], 0) - mid[-1]

    def warp(P):  # straight trunk of the right thickness in the middle, the crown as wide and high as in the game
        z = (P[:, 2] - low) / S
        o = np.stack([np.interp(P[:, 2], zs, mid[:, k]) for k in (0, 1)], 1) + heart * ease(base, base + 0.3, z)[:, None]
        q = P[:, :2] - o
        r = np.linalg.norm(q, axis=1)
        t = np.interp(P[:, 2], zs, rad)
        want = trunk[0] + (trunk[1] - trunk[0]) * np.clip(z / base, 0, 1)
        k = want / np.maximum(t, 1e-3) + (R / far - want / np.maximum(t, 1e-3)) * np.maximum(
            ease(base * 0.85, base + 0.16, z), ease(1.6, 4, r / np.maximum(t, 1e-3))
        )
        z1 = np.where(P[:, 2] < zc, crown * (P[:, 2] - low) / max(zc - low, 1e-6), crown + (1 - crown) * (P[:, 2] - zc) / (top - zc))
        return np.concatenate([q * k[:, None], z1[:, None] * H], 1)

    grow = min(R / far, H * (1 - crown) / (top - zc)) * 0.5 + 0.5 * (R / far)  # leaves keep their shape
    tex, w2 = {}, 1024
    s = Sheet(2048)
    # ---- leaves: a plane for every one
    G = []
    for p in green:
        c, l = pieces(p[2], p[5])
        vl = np.zeros(len(p[2]), int)
        vl[p[5].reshape(-1)] = np.repeat(l, 3)
        u = np.concatenate([p[4], np.ones((len(p[4]), 1))], 1)
        A, B = np.zeros((c, 3, 3)), np.zeros((c, 3, 3))
        for i in range(3):
            for j in range(3):
                A[:, i, j], B[:, i, j] = np.bincount(vl, u[:, i] * u[:, j], c), np.bincount(vl, u[:, i] * p[2][:, j], c)
        X = np.linalg.solve(A + np.eye(3) * 1e-7, B)  # position = {u, v, 1} times X
        lo, hi = np.full((c, 2), 9e9), np.full((c, 2), -9e9)
        for k in (0, 1):
            np.minimum.at(lo[:, k], vl, p[4][:, k]), np.maximum.at(hi[:, k], vl, p[4][:, k])
        mu = (lo + hi) / 2
        cen = np.einsum('ni,nij->nj', np.concatenate([mu, np.ones((c, 1))], 1), X)
        G.append((cen, X[:, 0] * ((hi - lo)[:, :1] / 2), X[:, 1] * ((hi - lo)[:, 1:] / 2), lo, hi, p[1]))
    kind_of = G[0][5]
    cen, ax, ay, lo, hi = (np.concatenate([g[k] for g in G]) for k in range(5))
    size = np.maximum(np.linalg.norm(ax, axis=1), np.linalg.norm(ay, axis=1))
    ok = (size < np.median(size) * 6) & (size > np.median(size) * 0.15)
    cen, ax, ay, lo, hi = cen[ok], ax[ok], ay[ok], lo[ok], hi[ok]
    shift = np.floor(lo + 1e-4)
    lo, hi = lo - shift, np.minimum(hi - shift, 1)
    crop = (*np.maximum(lo.min(0) - 0.004, 0), *np.minimum(hi.max(0) + 0.004, 1))
    rgba, nor = pics[kind_of]
    if rgba[..., 3].min() > 250:  # no picture of what is solid: the shape of the leaves themselves
        solid = np.zeros(rgba.shape[:2], np.uint8)
        for p in green:
            t = p[4][p[5][rng.choice(len(p[5]), min(len(p[5]), 40000), replace=False)]] % 1 * [solid.shape[1], solid.shape[0]]
            for q in t.astype(np.int32):
                cv2.fillConvexPoly(solid, q, 255)
        rgba = np.dstack([rgba[..., :3], solid])
    s.put(0, 0, w2, w2, rgba, nor, crop)
    k = np.array([w2 / 2048 / (crop[2] - crop[0]), w2 / 2048 / (crop[3] - crop[1])])
    rect = np.concatenate([(lo - crop[:2]) * k, (hi - crop[:2]) * k], 1)
    mean = rgba[rgba[..., 3] > 128][:, :3].astype(float)
    mean = (mean / 255) ** 2.2
    mean = mean.mean(0)
    C = warp(cen)
    # How much of the sky each spot in the crown sees.
    ng = 26
    grid = np.zeros((ng, ng, ng))
    span = np.array([2.6 * R, 2.6 * R, 1.3 * H])
    at = lambda P: np.clip(((P + [1.3 * R, 1.3 * R, 0.1 * H]) / span * ng).astype(int), 0, ng - 1)
    np.add.at(grid, tuple(at(C).T), 1)
    grid = cv2.GaussianBlur(grid, (0, 0), 0.7)
    grid /= np.percentile(grid[grid > 0.01], 75)

    def sky(P):
        o = np.zeros(len(P))
        for i in range(20):
            z, a = 1 - 1.5 * (i + 0.5) / 20, i * 2.39996
            d = np.array([math.sqrt(max(0, 1 - z * z)) * math.cos(a), math.sqrt(max(0, 1 - z * z)) * math.sin(a), z])
            t = sum(grid[tuple(at(P + d * (0.35 + 0.32 * R * j)).T)] for j in range(1, 6))
            o += np.exp(-0.55 * t) / 20
        return np.clip(0.10 + 1.15 * o, 0, 1)

    ao = sky(C)
    heartz = H * (crown + (1 - crown) * 0.42)

    def outward(P):  # round shading of the whole crown
        q = (P - [0, 0, heartz]) / [R, R, H * (1 - crown) * 0.6]
        return q / np.maximum(np.linalg.norm(q, axis=1, keepdims=True), 1e-6)

    lods = [Mesh() for _ in range(3)]
    keep = rng.permutation(len(C))[:leaves]
    big = grow * min(1.5, math.sqrt(len(C) / len(keep)))
    nn = np.cross(ax[keep], ay[keep])
    nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9)
    og = outward(C[keep])
    nn *= np.where((nn * og).sum(1, keepdims=True) < 0, -1, 1)
    N = nn * 0.5 + og * 0.6
    N /= np.linalg.norm(N, axis=1, keepdims=True)
    quads(
        lods[0], C[keep], ax[keep] * big, -ay[keep] * big, N, rect[keep], ao[keep], 0.4 + 0.6 * np.clip(np.linalg.norm(C[keep, :2], axis=1) / R, 0, 1)
    )
    # ---- wood
    spots = {}
    if len(wood) and pick[1] in pics:
        s.put(1024, 0, 1024, 1024, *pics[pick[1]]), spots.setdefault(pick[1], (1024, 0, 1024, 1024))
        if bark is not None:
            a = s.rgb[:1024, 1024:].astype(float)
            g = a.mean(2, keepdims=True)
            s.rgb[:1024, 1024:] = np.clip((g / g.mean()) ** 0.8 * bark, 0, 255)
    other = [p for p in wood if p[1] in pics and p[1] != pick[1]]
    if other:
        b = max(other, key=lambda p: len(p[5]))[1]
        s.put(0, 1024, 512, 1024, *pics[b])
        for p in other:
            spots[p[1]] = (0, 1024, 512, 1024)
    for j, budget in enumerate(((14000, 5000), (2600, 900), (500, 260))):
        for g in (0, 1):
            P, N, U, I, M, o = [], [], [], [], [], 0
            for p in wood:
                if p[1] not in spots or (p[1] == pick[1]) != (g == 1):
                    continue
                I.append(p[5] + o), P.append(p[2]), N.append(p[3]), U.append(p[4]), M.append(np.full(len(p[2]), list(spots).index(p[1])))
                o += len(p[2])
            if not P:
                continue
            P, N, U, I, M = (np.concatenate(v) for v in (P, N, U, I, M))
            W = warp(P)
            if j and g == 0:  # only the thick branches from afar
                c, l = pieces(P, I)
                e = np.zeros(c)
                np.maximum.at(e, l, np.linalg.norm(W[I[:, 0]] - W[I[:, 1]], axis=1) + 0)
                a = np.bincount(l, np.linalg.norm(np.cross(W[I[:, 1]] - W[I[:, 0]], W[I[:, 2]] - W[I[:, 0]]), axis=1), c)
                I = I[a[l] >= np.sort(a)[-min(c, 260 if j == 1 else 40)]]
            J = simplify(W, N, U * 0.3, I, budget[g])
            t = U[J]
            t = t - np.floor(t.min(1, keepdims=True) + 1e-4)
            t = t / np.maximum(np.ceil(t.max(1, keepdims=True) - 1e-3), 1)
            r = np.array([spots[k] for k in spots])[M[J[:, 0]]]
            uv = (r[:, None, :2] + 3 + t * (r[:, None, 2:] - 6)) / 2048
            flat = J.reshape(-1)
            Q = W[flat]
            z = Q[:, 2] / H
            lods[j].add(
                Q, N[flat], uv.reshape(-1, 2), np.arange(len(flat)).reshape(-1, 3), np.where(z < crown, 0.75, sky(Q)), 0.25 * ease(crown, 1, z), 0
            )
    # ---- points all over the tree, for the pictures of its clumps and of the whole
    tri = []  # triangles of the whole tree: corners in the scan, their part, centre in the game
    for q, p in enumerate(parts):
        if p[1] in pics:
            a, b, c = (p[2][p[5][:, i]] for i in range(3))
            tri.append((np.full(len(a), q), np.arange(len(a)), warp((a + b + c) / 3), np.linalg.norm(np.cross(b - a, c - a), axis=1)))
    tq, ti, tc, ta = (np.concatenate([t[k] for t in tri]) for k in range(4))
    thick = np.array([p[1] == pick[1] and not any(p is g for g in green) for p in parts])

    def points(which, n):
        """Position, normal and colour of so many points on these triangles."""
        w = ta[which]
        t = which[np.searchsorted(np.cumsum(w), rng.random(n) * w.sum()).clip(0, len(which) - 1)]
        res = []
        for q in np.unique(tq[t]):
            p, u = parts[q], ti[t[tq[t] == q]]
            r1, r2 = np.sqrt(rng.random(len(u))), rng.random(len(u))
            k = np.stack([1 - r1, r1 * (1 - r2), r1 * r2], 1)
            X, V, uv = (sum(p[k2][p[5][u, i]] * k[:, i : i + 1] for i in range(3)) for k2 in (2, 3, 4))
            leaf = any(p is g for g in green)
            px = look(rgba if leaf else pics[p[1]][0], uv)
            o = px[:, 3] > 128
            col = px[o, :3].astype(np.float32)
            if bark is not None and p[1] == pick[1] and len(col):
                g = col.mean(1, keepdims=True)
                col = np.clip(g / g.mean() * bark, 0, 255).astype(np.float32)
            res.append((warp(X[o]), V[o], col))
        return [np.concatenate([r[k] for r in res]) for k in range(3)]

    def groups(k, seed):
        q = C[rng.permutation(len(C))[:12000]]
        centre, _ = kmeans2(q, k, iter=12, minit='++', seed=seed)
        d = np.concatenate([np.argmin(((C[i : i + 4000, None] - centre[None]) ** 2).sum(2), 1) for i in range(0, len(C), 4000)])
        res = []
        for i in range(k):
            m = C[d == i]
            if len(m) < 12:
                continue
            o = m.mean(0)
            w, v = np.linalg.eigh(np.cov((m - o).T))
            e = v[:, ::-1].T  # longest axis first
            out_ = o - [0, 0, heartz]
            e[0] *= 1 if e[0] @ out_ > 0 else -1
            e[2] *= 1 if e[2] @ (out_ + [0, 0, R * 0.6]) > 0 else -1
            e[1] = np.cross(e[2], e[0])
            s_ = np.percentile(np.abs((m - o) @ e.T), 96, axis=0) + big * np.median(size) * 0.8
            res.append((o, e, s_))
        return res

    for j, k in ((1, clumps), (2, max(40, clumps // 5))):
        g = groups(k, 3 + j)
        # Clumps that are typical in size and stand free are photographed.
        area = np.array([a[2][0] * a[2][1] for a in g])
        order = np.argsort(np.abs(np.log(area / np.median(area))))
        reps, cells = [], [(512 + 512 * (i % 3), 1024 + 512 * (i // 3)) for i in range(6)]
        cells = cells[:3] if j == 1 else cells[3:]
        fill = []
        for i in order[:14]:
            o, e, s_ = g[i]
            t = np.flatnonzero((np.abs((tc - o) @ e.T) < s_ * 1.05).all(1) & ~thick[tq])  # the thick branches are there as shapes
            if len(t) < 50:
                continue
            P_, N_, C_ = points(t, 600000)
            qq = (P_ - o) @ e.T / s_
            keep_ = (qq**4).sum(1) < rng.uniform(0.75, 1.3, len(qq))  # no hard edge
            im = paint((P_[keep_] - o, N_[keep_] * 0.5 + e[2] * 0.5, C_[keep_]), e, s_[:2], (512, 512), 2)
            fill.append(((im[0][..., 3] > 128).mean(), i, im))
        fill.sort(key=lambda f: -f[0])
        for (f, i, im), (x, y) in zip(fill, cells):
            im[0][:3, :, 3] = im[0][-3:, :, 3] = im[0][:, :3, 3] = im[0][:, -3:, 3] = 0
            s.put(x, y, 512, 512, *im)
            reps.append((x, y))
        o, e, s_ = (np.array([a[i] for a in g]) for i in range(3))
        a = sky(o)
        w = rng.integers(0, len(reps), len(g))
        r = np.array([(x / 2048, y / 2048, (x + 512) / 2048, (y + 512) / 2048) for x, y in reps])[w]
        turn = rng.random(len(g)) < 0.5
        r2 = np.where(turn[:, None], r[:, [0, 3, 2, 1]], r)
        og = outward(o)
        sw = 0.4 + 0.6 * np.clip(np.linalg.norm(o[:, :2], axis=1) / R, 0, 1)
        fat = 1.12 if j == 1 else 1.2
        for q, (u, v, t) in enumerate(((0, 1, 2), (0, 2, 1))):
            nn = e[:, t] * np.where((e[:, t] * og).sum(1, keepdims=True) < 0, -1, 1)
            N = nn * 0.3 + og * 0.8
            N /= np.linalg.norm(N, axis=1, keepdims=True)
            quads(
                lods[j],
                o,
                e[:, u] * s_[:, u : u + 1] * fat,
                e[:, v] * np.maximum(s_[:, v : v + 1], 0.45 * s_[:, u : u + 1]) * fat,
                N,
                r2 if q == 0 else r,
                a,
                sw,
            )
        print(f'   clumps {len(g)}, half size {s_.mean(0).round(2)}, pictures filled {[round(f[0], 2) for f in fill[:3]]}')
    # ---- the whole tree from eight sides
    XP, XN, XC = points(np.arange(len(ta)), 2500000)
    row = len([m for m in models if m['far']])
    half = (R * 1.3, H * 0.53)
    for i in range(8):
        a = i * math.pi / 4
        f = np.array([[-math.sin(a), math.cos(a), 0], [0, 0, 1], [math.cos(a), math.sin(a), 0]])  # right, up, towards the eye
        im = paint((XP - [0, 0, H * 0.5], XN * 0.4 + outward(XP) * 0.8, XC * 0.9), f, half, (256, 256), 3, 1.0)
        im[0][:3, :, 3] = im[0][:, :3, 3] = im[0][:, -3:, 3] = 0
        far_sheet.put(i * 256, row * 256, 256, 256, *im)
    done = [m.done() for m in lods]
    print(
        f'{kind}{variant} {name}{sub}: {[len(i) for _, i in done]} triangles of {sum(len(p[5]) for p in parts)}, leaves {len(keep)} of {len(C)} x{big / grow:.2f}, trunk r {rad[0]:.2f} -> {trunk}, colour {mean.round(3)}',
        flush=True,
    )
    s.save(f'{kind}{variant}')
    models.append(dict(kind=kind, variant=variant, R=R, H=H, mean=mean, lods=done, far=True, pic=f'{kind}{variant}'))


def small(cells, sheet, kind, name, takes, budgets, size=512, tint=1.0):
    """Plants and stones that lie on the ground. takes: names of parts, each becomes a variant; sizes stay as they were scanned."""
    parts, pics = scan(name)
    mats = sorted({p[1] for p in parts if p[1] in pics})
    x, y = cells.pop(0)
    c, n = pics[mats[0]]
    if tint != 1:
        c = np.dstack([np.clip(c[..., :3] * tint, 0, 255).astype(np.uint8), c[..., 3]])
    if c[..., 3].min() > 250 and c[..., :3].max(2).min() < 8 and kind in '01234567':
        c = np.dstack([c[..., :3], ((c[..., :3].max(2) > 26) * 255).astype(np.uint8)])
    sheet.put(x, y, size, size, c, n)
    a = c[c[..., 3] > 128][:, :3] / 255
    names = sorted({p[0] for p in parts})
    for v, t in enumerate(takes if takes else range(min(4, len(names)))):
        q = [p for p in parts if p[0] == names[t % len(names)] and p[1] == mats[0]]
        P, N, U = (np.concatenate([p[k] for p in q]) for k in (2, 3, 4))
        o = np.cumsum([0] + [len(p[2]) for p in q])
        I = np.concatenate([p[5] + b for p, b in zip(q, o)])
        P = P - [*((P.max(0) + P.min(0)) / 2)[:2], P[:, 2].min()]
        _, one, back = np.unique(np.round(np.concatenate([P, N, U], 1) * 2e3).astype(np.int64), axis=0, return_index=True, return_inverse=True)
        P, N, U, I = P[one], N[one], U[one], back.reshape(-1)[I]
        I = I[(I[:, 0] != I[:, 1]) & (I[:, 1] != I[:, 2]) & (I[:, 0] != I[:, 2])]
        lods = []
        for b in budgets:
            J = simplify(P, N, U, I, b)
            f = J.reshape(-1)
            t3 = U[J]
            t3 = t3 - np.floor(t3.min(1, keepdims=True) + 1e-4)
            t3 = t3 / np.maximum(np.ceil(t3.max(1, keepdims=True) - 1e-3), 1)
            m = Mesh()
            leaf = kind in '01234567'
            h = np.clip(P[f, 2] / max(np.ptp(P[:, 2]), 1e-3), 0, 1)
            m.add(
                P[f],
                N[f] * (0.4 if leaf else 1) + ([0, 0, 0.6] if leaf else 0),
                ((np.array([x, y]) + 2 + t3.reshape(-1, 2) * (size - 4)) / sheet.n),
                np.arange(len(f)).reshape(-1, 3),
                0.45 + 0.55 * h,
                h if leaf else 0,
                leaf,
            )
            lods.append(m.done())
        e = np.ptp(P, 0)
        print(f'{kind}{v} {name} {names[t % len(names)]}: {[len(i) for _, i in lods]} of {len(I)}, size {e.round(2)}', flush=True)
        models.append(dict(kind=kind, variant=v, R=float(max(e[:2]) / 2), H=float(e[2]), mean=(a**2.2).mean(0), lods=lods, far=False, pic='small'))


far_sheet = Sheet(2048)
only = sys.argv[3:]


def want(k):
    return not only or k in only


# As in core/scenery.cpp: radius and height of the usual one, trunk at the foot and at the fork, where the crown begins.
if want('o'):
    tree('o', 0, 'island_tree_01', '', 2.6, 6.0, (0.31, 0.22), 0.36, 0.36, 24000, 700)
    tree('o', 1, 'island_tree_02', '', 2.6, 6.0, (0.31, 0.22), 0.36, 0.36, 22000, 700)
if want('b'):
    tree('b', 0, 'tree_small_02', '', 1.4, 7.4, (0.13, 0.08), 0.52, 0.42, 14000, 520, bark=np.array([176, 172, 162]))
if want('p'):
    for v, q in enumerate('abc'):
        tree('p', v, 'fir_sapling_medium', f'_{q}_', 2.1, 10.5, (0.22, 0.17), 0.15, 0.10, 34000 if v == 0 else 28000, 800)
if want('u'):
    tree('u', 0, 'searsia_burchellii', '_medium', 0.95, 1.05, (0.03, 0.03), 0.05, 0.02, 12000, 150)
    tree('u', 1, 'searsia_burchellii', '_small', 0.95, 1.05, (0.03, 0.03), 0.05, 0.02, 6800, 110)
far_sheet.save('far')
if want('s'):
    sh, cells = Sheet(2048), [(512 * (i % 4), 512 * (i // 4)) for i in range(16)]
    # The digits are the kinds of plant() in render/things.cpp.
    small(cells, sh, '0', 'shrub_02', None, (2600, 500))
    small(cells, sh, '1', 'nettle_plant', None, (1400, 300))
    small(cells, sh, '3', 'weed_plant_02', None, (1100, 240))
    small(cells, sh, '4', 'grass_medium_02', None, (1600, 320))
    small(cells, sh, '5', 'fern_02', None, (1500, 320))
    small(cells, sh, '6', 'dandelion_01', None, (1000, 220))
    small(cells, sh, '7', 'shrub_04', None, (2400, 420))
    small(cells, sh, '2', 'grass_medium_01', None, (1600, 320))
    small(cells, sh, 'r', 'rock_moss_set_01', None, (900, 160))
    small(cells, sh, 'r', 'namaqualand_rocks_01', None, (400, 80))
    small(cells, sh, 't', 'dry_branches_medium_01', None, (700, 160))
    small(cells, sh, 't', 'tree_stump_01', None, (900, 200))
    sh.save('small')
with open(f'{out}/models/models.bin', 'wb') as f:
    f.write(struct.pack('<4sI', b'HDM1', len(models)))
    for m in models:
        f.write(struct.pack('<cBB8s5f', m['kind'].encode(), m['variant'], len(m['lods']), m['pic'].encode(), m['R'], m['H'], *m['mean']))
        for V, I in m['lods']:
            unit = np.abs(V[:, :3]).max() / 32700
            n = V[:, 3:6] / np.maximum(np.linalg.norm(V[:, 3:6], axis=1, keepdims=True), 1e-9)
            f.write(struct.pack('<IIf', len(V), len(I) * 3, unit))
            f.write(np.round(V[:, :3] / unit).astype('<i2').tobytes())
            f.write(np.concatenate([np.round(n * 127), V[:, 10:11] * 127], 1).astype('i1').tobytes())
            f.write(np.round(np.clip(V[:, 6:8], 0, 1) * 65535).astype('<u2').tobytes())
            f.write(np.round(np.clip(V[:, 8:10], 0, 1) * 255).astype('u1').tobytes())
            f.write(I.astype('<u4').tobytes())
print('%.1f MB' % (sum(os.path.getsize(f'{out}/models/{f}') for f in os.listdir(out + '/models')) / 1e6))
