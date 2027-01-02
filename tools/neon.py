#!/usr/bin/env python3
"""Signs, shop windows and the night sky of the map "neon". usage: neon.py CACHE   needs Pillow, numpy and opencv-python-headless
Every name and word is made up. Fonts: Google Fonts under the OFL. Clouds and the rooms behind the glass: panoramas from polyhaven.com (CC0).
Writes data/neon/signs.jpg, signs.txt (place and mean light of each cell, in the order of enum Cell in core/world.h), sky.jpg and
CACHE/sky_neon.pfm for the baker."""
import os, sys, urllib.request
import cv2, numpy as np
from PIL import Image, ImageDraw, ImageFont
cache, out = sys.argv[1], 'data/neon'
os.makedirs(cache + '/fonts', exist_ok=True), os.makedirs(out, exist_ok=True)
def get(url, name):
    f = os.path.join(cache, name)
    if not os.path.exists(f):
        r = urllib.request.Request(url, headers={'User-Agent': 'texture-fetch'})
        open(f, 'wb').write(urllib.request.urlopen(r, timeout=90).read())
    return f
def font(n, s):
    return ImageFont.truetype(get(f'https://raw.githubusercontent.com/google/fonts/main/ofl/{n.split("-")[0].lower()}/{n}.ttf', f'fonts/{n}.ttf'), int(s))
DELA, RAMP, DOT, REG, MOCHI, ROCK, ZEN = 'DelaGothicOne-Regular', 'RampartOne-Regular', 'DotGothic16-Regular', 'ReggaeOne-Regular', 'MochiyPopOne-Regular', 'RocknRollOne-Regular', 'ZenAntique-Regular'
W, H, Q = 2048, 1024, 2
atlas = np.zeros((H, W, 3), np.float64)  # 0..1, as the eye sees it
cells = []
PINK, CYAN, ORANGE, GREEN, RED, WHITE, YEL, VIO, BLUE = (1, .12, .55), (.10, .85, 1), (1, .42, .06), (.15, 1, .35), (1, .08, .06), (1, .96, .90), (1, .80, .12), (.55, .20, 1), (.12, .30, 1)
def cell(x, y, w, h, img):
    img = np.clip(img, 0, 1)
    if img.shape[:2] != (h, w):
        img = cv2.resize(img, (w, h), interpolation=cv2.INTER_AREA)
    atlas[y:y + h, x:x + w] = img
    lin = (img ** 2.2).mean((0, 1))
    cells.append((x, y, w, h, *lin))
def mask(w, h, draw):
    m = Image.new('L', (w, h))
    draw(ImageDraw.Draw(m))
    return np.asarray(m).astype(np.float64) / 255
def tube(m, col, r, core=.75):
    """A glass tube: white inside, its colour around it, a glow on the panel behind."""
    col = np.array(col)
    edge = np.clip(cv2.dilate(m, np.ones((3, 3))) - cv2.erode(m, np.ones((int(r), int(r)))), 0, 1)
    g = cv2.GaussianBlur(edge, (0, 0), r * 1.0) * 1.5 + cv2.GaussianBlur(edge, (0, 0), r * 4) * .9
    thin = cv2.GaussianBlur(edge, (0, 0), max(r * .22, .6))
    return g[..., None] * col * .85 + (thin ** 1.5)[..., None] * (np.array((1, 1, 1)) * core + col * (1 - core))
def column(text, face, w, h, pad=.10, fill=.80):
    """Letters one below the other."""
    n = len(text)
    s = min(w * fill, h * (1 - 2 * pad) / n)
    f = font(face, s)
    def d(c):
        y0 = h / 2 - s * n / 2
        for i, t in enumerate(text):
            if t == 'ー':  # the long vowel stands upright in columns
                c.line([(w / 2, y0 + s * (i + .15)), (w / 2, y0 + s * (i + .85))], fill=255, width=int(s * .13))
            else:
                c.text((w / 2, y0 + s * (i + .5)), t, font=f, fill=255, anchor='mm')
    return mask(w, h, d)
def line(text, face, w, h, fill=.66, dy=0, dx=0):
    f = font(face, h * fill)
    f = font(face, h * fill * min(1, w * .88 / f.getlength(text)))
    return mask(w, h, lambda c: c.text((w * (.5 + dx), h * (.5 + dy)), text, font=f, fill=255, anchor='mm'))
def frame(w, h, a, t):
    return mask(w, h, lambda c: c.rounded_rectangle([a, a, w - a - 1, h - a - 1], radius=a * 2, outline=255, width=int(t)))
def worn(w, h, seed, much=.10):
    r = np.random.default_rng(seed)
    n = cv2.resize(r.random((max(2, h // 40), max(2, w // 40))), (w, h), interpolation=cv2.INTER_CUBIC) * .6 + cv2.resize(r.random((max(2, h // 9), max(2, w // 9))), (w, h), interpolation=cv2.INTER_CUBIC) * .4
    return (1 - much + much * 2 * (n - .5))[..., None]
def box(w, h, m, back, ink, seed):
    """A lit box: fluorescent tubes behind printed plastic, seams, dirt that gathers at the rim and runs down with the rain."""
    yy, xx = np.mgrid[0:h, 0:w]
    r = np.random.default_rng(seed)
    long_ = max(w, h); tubes = .5 + .5 * np.cos((xx if h > w else yy) / min(w, h) * 2 * np.pi * 2)
    lamp = .86 + .10 * tubes
    c = (xx if w > h else yy) % (long_ / 4)
    lamp = lamp * (1 - .30 * np.exp(-(np.minimum(c, long_ / 4 - c) / 2.5) ** 2))  # where two sheets meet
    img = np.array(back) * (1 - m[..., None]) + np.array(ink) * m[..., None]
    run = cv2.GaussianBlur(cv2.resize(r.random((max(2, h // 90), w // 3)), (w, h), interpolation=cv2.INTER_CUBIC), (0, 0), 1.2)
    run = np.clip((run - .62) * 2.2, 0, 1) * np.clip(1.2 - yy / h, .2, 1)
    e = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / min(w, h)
    dirt = np.clip(1 - e / .10, 0, 1) ** 2 * .45
    img = img * (lamp * (1 - .10 * run) * (1 - dirt))[..., None] * worn(w, h, seed, .025)
    t = int(min(w, h) * .035)
    f = np.ones((h, w)); f[:t] = f[-t:] = 0; f[:, :t] = f[:, -t:] = 0
    return img * f[..., None] + np.array((.10, .10, .115)) * (1 - f[..., None])
def dark(w, h, tint=(.03, .03, .05)):
    return np.ones((h, w, 3)) * np.array(tint)
VW, VH = 128 * Q, 512 * Q
def vneon(text, face, col, rim, r=5):
    return dark(VW, VH) + tube(column(text, face, VW, VH), col, r) + tube(frame(VW, VH, 14, 6), rim, 5)
ver = [vneon('ラーメン', DELA, ORANGE, YEL), box(VW, VH, column('居酒屋', REG, VW, VH), RED, WHITE, 1), vneon('カラオケ', ROCK, PINK, CYAN), box(VW, VH, column('薬', DELA, VW, VH * 1)[:, :] * 0 + column('くすり薬局', MOCHI, VW, VH), WHITE, (.02, .55, .22), 2),
       vneon('無人機', DELA, CYAN, PINK), box(VW, VH, column('喫茶夜空', ZEN, VW, VH), (.10, .16, .55), YEL, 3), vneon('ゲーム', DOT, GREEN, VIO, 4), box(VW, VH, column('電脳部品', DELA, VW, VH), YEL, (.06, .05, .05), 4),
       vneon('ホテル龍', REG, VIO, PINK), box(VW, VH, column('寿司', ZEN, VW, VH, .2), (.93, .90, .80), (.75, .04, .04), 5)]
for i, v in enumerate(ver):
    cell(i * 128, 0, 128, 512, v)
HW, HH = 512 * Q, 128 * Q
def hneon(text, face, col, rim, small=None, scol=WHITE):
    img = dark(HW, HH) + tube(line(text, face, HW, HH, .62, -.08 if small else 0), col, 5) + tube(frame(HW, HH, 12, 6), rim, 5)
    if small:
        img += line(small, DOT, HW, HH, .15, .32)[..., None] * np.array(scol) * .9
    return img
cell(1536, 0, 512, 128, hneon('新東区電脳街', DELA, CYAN, PINK))
cell(1536, 128, 512, 128, box(HW, HH, line('麺屋 夜空', REG, HW, HH), (.85, .07, .04), (1, .93, .75), 6))
cell(1536, 256, 512, 128, hneon('NEON DISTRICT', MOCHI, PINK, VIO, '二十四時間 飛行自由', CYAN))
cell(1536, 384, 512, 128, box(HW, HH, line('部品 ドローン 修理', ROCK, HW, HH), (.04, .42, .85), WHITE, 7))
# Large screens: pictures made of light points.
def led(img, n=6):
    h, w = img.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    return img * (.80 + .20 * ((yy % n > 0) & (xx % n > 0)))[..., None]
def screen0():
    w, h = 512 * Q, 256 * Q
    yy, xx = np.mgrid[0:h, 0:w] / h
    sky = np.stack([.75 - .5 * yy, .10 + .25 * yy, .60 + .25 * yy], -1)
    d = np.hypot(xx - 1.42, yy - .52)
    sun = np.clip((.36 - d) * 60, 0, 1) * (1 - (yy > .52) * ((yy * 22) % 1 < (yy - .45) * 1.1))
    img = sky * (1 - sun[..., None]) + np.stack([np.ones_like(yy), .85 - .75 * yy, .25 + .2 * yy], -1) * sun[..., None]
    g = (yy > .80) * np.clip(1 - np.minimum(np.abs(((yy - .8) * 14) % 1 - .5), np.abs(((xx - 1.) / (yy - .62 + 1e-6) * .9) % 1 - .5)) * 14, 0, 1)
    img = np.where((yy > .80)[..., None], np.array((.06, .01, .14)), img) + g[..., None] * np.array(CYAN)
    def quad(c):  # a racing drone in front of the sun
        X, Y, s = w * .70, h * .47, h * .20
        for a, b in ((-1, -.34), (1, -.34), (-1.25, .22), (1.25, .22)):
            c.line([(X, Y), (X + a * s, Y + b * s)], fill=255, width=int(s * .13))
            c.ellipse([X + (a - .52) * s, Y + (b - .15) * s, X + (a + .52) * s, Y + (b - .03) * s], fill=255)
            c.rectangle([X + (a - .08) * s, Y + (b - .12) * s, X + (a + .08) * s, Y + (b + .08) * s], fill=255)
        c.rounded_rectangle([X - .34 * s, Y - .26 * s, X + .34 * s, Y + .22 * s], radius=int(s * .1), fill=255)
    m = mask(w, h, quad)[..., None]
    img = img * (1 - m) + np.array((.03, .01, .06)) * m
    t = line('ARKIZA', DELA, w // 2, h // 2, .50)
    big = np.zeros((h, w)); big[h // 12:h // 12 + h // 2, :w // 2] = t
    img += tube(big, CYAN, 5)
    t = line('夜間飛行', REG, w // 2, h // 4, .8)
    big = np.zeros((h, w)); big[h * 6 // 11:h * 6 // 11 + h // 4, :w // 2] = t
    return led(img * (1 - big[..., None]) + big[..., None])
def screen1():
    w, h = 512 * Q, 256 * Q
    yy, xx = np.mgrid[0:h, 0:w] / h
    img = np.stack([.02 + .1 * yy, .25 + .30 * (1 - yy), .45 + .3 * yy], -1)
    r = np.random.default_rng(8)
    for k in range(5):  # a koi made of waves
        ph = r.random() * 6
        y = .5 + .22 * np.sin(xx * 3 + ph) + .08 * np.sin(xx * 7 + ph * 2)
        img += (np.exp(-((yy - y) * 16) ** 2))[..., None] * np.array([PINK, ORANGE, CYAN, YEL, WHITE][k]) * .55
    m = line('未来は速い', DELA, w, h, .30, -.05)
    img = img * (1 - .6 * cv2.GaussianBlur(m, (0, 0), 14)[..., None]) + m[..., None]
    img += line('FLY LOW  FLY FAST', DOT, w, h, .11, .30)[..., None] * np.array(YEL)
    return led(img)
cell(0, 512, 512, 256, screen0()), cell(0, 768, 512, 256, screen1())
# What one sees through shop windows and into rooms: photographed interiors (panoramas from polyhaven.com, CC0), seen from the street.
SW, SH = 512 * Q, 256 * Q
def c8(c, k=1):
    return tuple(int(min(255, 255 * v * k)) for v in c)
panos = {}
def inside(name, at, fov, w, h, up=0, light=1, tint=(1, 1, 1), pale=0):
    """A view into a panorama. at: where it looks, 0 to 1 from the left edge; fov: degrees across; light: of the middle tone."""
    if name not in panos:
        panos[name] = cv2.imread(get(f'https://dl.polyhaven.org/file/ph-assets/HDRIs/hdr/2k/{name}_2k.hdr', f'{name}_2k.hdr'), -1)[..., 2::-1].astype(np.float32)
    P = panos[name]
    f = .5 / np.tan(np.radians(fov / 2))
    x, y = np.meshgrid((np.arange(w) + .5) / w - .5, (.5 - (np.arange(h) + .5) / h) * h / w)
    t = np.radians(up)
    fy, uy = f * np.cos(t) - y * np.sin(t), f * np.sin(t) + y * np.cos(t)
    u = (at + np.arctan2(x, fy) / (2 * np.pi)) % 1
    v = .5 - np.arctan2(uy, np.hypot(x, fy)) / np.pi
    img = cv2.remap(np.hstack([P, P[:, :8]]), (u * P.shape[1]).astype(np.float32), (v * P.shape[0]).astype(np.float32), cv2.INTER_LINEAR).astype(np.float64)
    l = img.mean(2)
    img = img / np.median(l) * .20 * light * np.array(tint)
    g = img.mean(2, keepdims=True)
    img = g * pale + img * (1 - pale)
    img = img * (1 + img / 9) / (1 + img)  # lamps do not burn out
    return np.clip(img, 0, 1) ** (1 / 2.2)
def wipe(img, x0, y0, x1, y1):
    """Names of real firms go."""
    m = np.zeros(img.shape[:2], np.uint8); m[y0 * Q:y1 * Q, x0 * Q:x1 * Q] = 255
    return cv2.inpaint((np.clip(img, 0, 1) * 255).astype(np.uint8), m, 9, cv2.INPAINT_TELEA).astype(np.float64) / 255
def glass(img, panes, sill=.05, seed=1, bar=.012):
    """Frames, a little dirt and what the street throws back from the pane."""
    h, w = img.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w] / [[[h]], [[w]]]
    img = img * (.72 + .28 * np.clip(np.minimum(xx, 1 - xx) * 9, 0, 1))[..., None] * (.80 + .20 * np.clip((1 - yy) * 5, 0, 1))[..., None]
    img = img + (np.clip(.5 - np.abs((xx * 1.7 + yy * .5) % 1.1 - .5) * 2.4, 0, 1) * .05)[..., None] * np.array((.7, .8, 1))
    img = img * worn(w, h, seed, .05)
    f = np.ones((h, w)); t = max(3, int(w * bar))
    f[:t] = f[-int(h * sill):] = 0; f[:, :t] = f[:, -t:] = 0
    for i in range(1, panes):
        x = w * i // panes
        f[:, x - t // 2 - 1:x + t // 2 + 1] = 0
    lit = cv2.GaussianBlur(f, (0, 0), t * .5)
    edge = np.array((.13, .135, .15)) * (.6 + .8 * (cv2.GaussianBlur(f, (0, 0), t * .8)[..., None] * .6))
    return img * (f * (.55 + .45 * lit))[..., None] + edge * (1 - f[..., None])
def cloth(img, col, text, face, y1, seed, ink=(.95, .90, .80)):
    """Noren: a curtain in pieces over the door, with folds and the light of the room behind it."""
    h, w = img.shape[:2]
    n = len(text); r = np.random.default_rng(seed)
    m = Image.new('L', (w, h)); d = ImageDraw.Draw(m); k = Image.new('L', (w, h)); e = ImageDraw.Draw(k)
    for i, t in enumerate(text):
        a, b, y = i * w // n + 5, (i + 1) * w // n - 5, h * (y1 + r.uniform(-.012, .012))
        d.polygon([(a, 0), (b, 0), (b - r.uniform(0, 9), y), (a + r.uniform(0, 9), y + r.uniform(-7, 7))], fill=255)
        e.text(((a + b) / 2, h * y1 * .50), t, font=font(face, min(h * y1 * .72, (b - a) * .78)), fill=225, anchor='mm')
    m, k = (cv2.GaussianBlur(np.asarray(q).astype(np.float64) / 255, (0, 0), 1)[..., None] for q in (m, k))
    yy, xx = np.mgrid[0:h, 0:w]
    fold = .80 + .16 * np.sin(xx / w * n * 2 * np.pi * 2.5 + np.sin(xx / 37.) * 1.3 + yy / h * .8) + .10 * np.sin(xx / 11. + yy / 90.)
    c = (np.array(col) * (1 - k) + np.array(ink) * k) * fold[..., None] * (.62 + .5 * yy[..., None] / (h * y1)) * (.9 + .1 * r.random((h, w, 1)))
    return img * (1 - m) + c * m
def ramen():
    img = inside('warm_bar', .655, 78, SW, SH, -4, 1.5, (1, .80, .62))
    img = wipe(img, 168, 166, 298, 208)
    return glass(cloth(img, (.52, .05, .035), 'ラーメン夜空', REG, .30, 1), 4, .05, 1)
def konbini():
    img = inside('witsand_woolshop', .735, 76, SW, SH, 2, 2.6, (.88, 1.0, 1.06))
    img = wipe(img, 200, 50, 260, 90)
    img[:int(SH * .13)] = np.array((.96, .98, 1)) * .97  # its strip of colours over the window
    for i, c in enumerate(((.05, .45, .30), (.92, .92, .90), (.85, .25, .10))):
        img[int(SH * (.02 + .034 * i)):int(SH * (.054 + .034 * i))] = c
    return glass(img, 4, .05, 2)
def arcade():
    img = inside('billiard_hall', .62, 92, SW, SH, -6, .55, (.95, .42, 1.25))
    yy, xx = np.mgrid[0:SH, 0:SW] / SH
    for x, c in ((.25, PINK), (1.0, VIO), (1.75, CYAN)):
        img = img * (1 + np.exp(-((xx - x) ** 2 + (yy - .3) ** 2) * 5)[..., None] * np.array(c) * 1.4)
    m = line('GAME', MOCHI, SW // 2, SH // 3, .62)
    t = tube(m, CYAN, 6)
    y, x = int(SH * .05), SW // 4
    img[y:y + t.shape[0], x:x + t.shape[1]] = img[y:y + t.shape[0], x:x + t.shape[1]] * (1 - m[..., None] * .85) + t * 1.2
    return glass(np.clip(img, 0, 1), 4, .05, 3)
def izakaya():
    img = inside('warm_restaurant_night', .17, 80, SW, SH, -2, 1.35, (1, .78, .58))
    return glass(cloth(img, (.05, .08, .22), '居酒屋夜空', ZEN, .27, 4), 4, .05, 4)
for i, f in enumerate((ramen, konbini, arcade, izakaya)):
    cell(512 + 512 * (i // 2), 512 + 256 * (i % 2), 512, 256, f())
# Windows of flats and offices, 128 x 128: twelve with light, four dark.
def curtain(img, col, a, b, seed, thin=0):
    n = img.shape[0]; yy, xx = np.mgrid[0:n, 0:n] / n
    fold = .62 + .22 * np.sin(xx * 95 + np.sin(xx * 31 + seed) * 1.6) + .10 * np.sin(xx * 210 + seed)
    m = ((xx > a) & (xx < b))[..., None] * (1 - thin)
    return img * (1 - m) + np.array(col) * fold[..., None] * (1.05 - .3 * yy[..., None]) * m
def window(k):
    n = 128 * Q
    warm, cool, sheer = (1.0, .76, .50), (.86, .97, 1.08), (.98, .80, .56)
    rooms = [('cabin', .45, 62, -6, 1.6, warm), ('lythwood_room', .27, 62, 0, 1.3, warm), ('hotel_room', .83, 70, -4, 1.7, (1, .82, .60)), ('relax_inn_seaview_suite', .80, 62, 0, 1.5, (1, .84, .66)),
             ('reading_room', .93, 66, 0, 1.5, warm), ('small_empty_house', .07, 62, 0, 1.5, (.95, .98, .92)), ('decor_shop', .74, 60, 0, 1.5, cool), ('gear_store', .58, 62, 0, 1.6, cool),
             ('comfy_cafe', .22, 66, 0, 1.6, (1, .86, .70)), ('newman_cafeteria', .12, 62, 4, 1.4, cool)]
    if k < 10:
        name, at, fov, up, light, tint = rooms[k]
        img = inside(name, at, fov, n, n, up, light, tint)
        if k in (0, 3, 8): img = curtain(curtain(img, (.50, .33, .20), 0, .17, k), (.50, .33, .20), .80, 1, k + 5)
        if k in (1, 4): img = curtain(img, sheer, 0, .46, k, .22)
        if k == 2: img = curtain(img, (.30, .33, .40), .70, 1, 4)
        if k in (6, 7):  # blinds, half way down
            yy = np.mgrid[0:n, 0:n][0]; m = ((yy < n * (.38 if k == 6 else .22)) & (yy % 11 < 9))[..., None]
            img = img * (1 - m) + np.array((.62, .68, .70)) * (.75 + .25 * (yy % 11 / 11.))[..., None] * m
    elif k < 12:  # drawn curtains, light comes through the cloth
        yy, xx = np.mgrid[0:n, 0:n] / n
        glow = (.50 + .60 * np.exp(-((xx - .6) ** 2 * 5 + (yy - .25) ** 2 * 4)))[..., None]
        img = curtain(np.zeros((n, n, 3)), [(1.0, .70, .38), (.92, .50, .46)][k - 10], 0, 1, k) * glow
    else:  # nobody at home: a trace of the room behind a mirror of the night
        name, at, fov, up, light, tint = rooms[(k * 3) % 10]
        yy, xx = np.mgrid[0:n, 0:n] / n
        sky = np.array((.17, .21, .34)) * (1 - yy[..., None]) + np.array((.10, .09, .15)) * yy[..., None]
        roofs = .62 + .10 * np.sin(np.floor(xx * 7 + k) * 2.3) + .05 * np.sin(np.floor(xx * 17) * 5.1)
        sky = np.where((yy > roofs)[..., None], np.array((.035, .04, .065)), sky)
        r = np.random.default_rng(k)
        for _ in range(7):
            x, y = int(r.uniform(.05, .95) * n), int(r.uniform(.78, .95) * n)
            sky[y:y + 4, x:x + int(r.uniform(3, 12))] = [(.8, .5, .2), (.8, .2, .5), (.2, .6, .8)][r.integers(3)]
        sky = cv2.GaussianBlur(sky, (0, 0), 2.0)
        img = sky + inside(name, at, fov, n, n, up, .18, (.8, .9, 1.1), .6) * .30
        if k == 13: img = curtain(img, (.15, .16, .20), 0, .5, 3, .15)
    return glass(np.clip(img, 0, 1), 2, .035, 60 + k, .028)
for k in range(16):
    cell(1536 + 128 * (k % 4), 512 + 128 * (k // 4), 128, 128, window(k))
def vending(k):
    w, h = 128 * Q, 256 * Q
    c = np.array([(.10, .30, .85), (.85, .10, .10)][k])
    im = Image.new('RGB', (w, h), c8(c, .9)); d = ImageDraw.Draw(im); r = np.random.default_rng(90 + k)
    d.rectangle([16, 20, w - 16, 300], fill=(245, 250, 255))
    for j in range(4):
        for i in range(7):
            q = c8(np.clip(r.random(3) ** .7, .1, 1)); x, y = 26 + i * 30, 36 + j * 66
            d.rounded_rectangle([x, y, x + 20, y + 46], radius=5, fill=q), d.rectangle([x, y + 16, x + 20, y + 28], fill=(250, 250, 250)), d.rectangle([x + 3, y + 51, x + 17, y + 57], fill=(40, 190, 90))
    a = np.asarray(im).astype(np.float64)
    for j in range(4):
        for i in range(7):
            x, y = 26 + i * 30, 36 + j * 66
            t = np.linspace(-1, 1, 21)
            a[y:y + 47, x:x + 21] = a[y:y + 47, x:x + 21] * (.42 + .62 * np.sqrt(1 - t * t * .9))[None, :, None] + (np.exp(-((t + .35) / .16) ** 2) * 90)[None, :, None]
        a[y + 47:y + 51, 16:w - 16] = (150, 158, 165)
    a[20:300, 16:w - 16] *= (.78 + .22 * np.cos(np.linspace(-1.2, 1.2, w - 32)))[None, :, None]
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im)
    d.text((w / 2, 352), ['冷たい飲料', '熱い缶珈琲'][k], font=font(MOCHI, 40), fill=(255, 255, 255), anchor='mm')
    d.rectangle([30, 420, w - 30, 470], fill=(20, 20, 26)), d.rectangle([w - 60, 384, w - 30, 404], fill=(60, 255, 120))
    return np.asarray(im).astype(np.float64) / 255
cell(1280, 0, 128, 256, vending(0)), cell(1408, 0, 128, 256, vending(1))
def lantern(col, text, ink):
    n = 128 * Q
    yy, xx = np.mgrid[0:n, 0:n] / n
    img = np.array(col) * (.55 + .5 * np.cos((xx - .5) * 2.6) * np.cos((yy - .5) * 1.6))[..., None] * (.86 + .14 * np.cos(yy * 2 * np.pi * 12))[..., None]
    m = column(text, REG, n, n, .12, .6)[..., None]
    img = img * (1 - m) + np.array(ink) * m
    img[:int(n * .06)] = .03; img[-int(n * .06):] = .03
    return img
cell(1280, 256, 128, 128, lantern((1, .16, .08), '酒場', (.10, .01, .01))), cell(1408, 256, 128, 128, lantern((1, .78, .46), '祭', (.55, .05, .03)))
cell(1280, 384, 128, 128, np.ones((8, 8, 3)) * .97)
def poster():
    n = 128 * Q
    img = np.ones((n, n, 3)) * np.array((.95, .75, .10))
    yy, xx = np.mgrid[0:n, 0:n] / n
    img[((xx + yy) * 9 % 1) < .5] = (.95, .30, .12)
    m = line('速', DELA, n, n, .74)
    return img * (1 - m[..., None]) + m[..., None] * np.array((.06, .03, .10))
cell(1408, 384, 128, 128, poster())
Image.fromarray((np.clip(atlas, 0, 1) * 255 + .5).astype(np.uint8)).save(f'{out}/signs.jpg', quality=84, optimize=True, subsampling=0)
with open(f'{out}/signs.txt', 'w') as f:
    for c in cells:
        f.write('%d %d %d %d %.4f %.4f %.4f\n' % c)
# --- the sky
hdr = cv2.imread(get('https://dl.polyhaven.org/file/ph-assets/HDRIs/hdr/4k/kloppenheim_07_puresky_4k.hdr', 'kloppenheim_07_puresky_4k.hdr'), -1)[..., 2::-1].astype(np.float64)
h, w = hdr.shape[:2]
l = hdr @ np.array([.2126, .7152, .0722])
l = l / np.median(l[:h // 2])
l = 1.6 * l / (1 + .42 * l)  # its moon is blown out, ours is not there yet
yy, xx = np.mgrid[0:h, 0:w]
el, az = 90 - 180 * (yy + .5) / h, 360 * (xx + .5) / w
MOON = (40., 221.)  # elevation, azimuth in the picture
def away(e, a):
    e0, e1, da = np.radians(e), np.radians(el), np.radians(az - a)
    return np.degrees(np.arccos(np.clip(np.sin(e0) * np.sin(e1) + np.cos(e0) * np.cos(e1) * np.cos(da), -1, 1)))
d = away(*MOON)
t = np.clip((l - .55) / 2.2, 0, 1)[..., None]
sky = (np.array((.020, .040, .125)) * (1 - t) + np.array((.20, .34, .72)) * t) * (.55 + .55 * np.clip(l, 0, 2.2))[..., None]
low = np.exp(-np.clip(el, 0, 90) / 11.)[..., None]  # the city lights the haze from below
mix = .5 + .5 * np.sin(np.radians(az * 2 + 40))[..., None] * .9
sky += low * (np.array((.42, .10, .34)) * mix + np.array((.05, .26, .42)) * (1 - mix)) * (.75 + .25 * np.clip(l, 0, 2))[..., None]
halo = np.exp(-d / 9.) * .55 + np.exp(-d / 28.) * .16
sky += halo[..., None] * np.array((.55, .75, 1.25)) * (.6 + .4 * np.clip(l, 0, 2))[..., None]
R = 4.6  # degrees: larger than life, as in films
rng = np.random.default_rng(5)
n = 768
v, u = (np.mgrid[0:n, 0:n] + .5) / n * 2 - 1
z = np.sqrt(np.clip(1 - u * u - v * v, 0, 1))
face = np.zeros((n, n))
for o in range(6):
    k = 3 * 2 ** o
    face += cv2.resize(rng.random((k + 1, k + 1)), (n, n), interpolation=cv2.INTER_CUBIC) / 1.7 ** o
face = (face - face.min()) / np.ptp(face)
tone = .62 + .38 * np.clip((face - .36) / .22, 0, 1) + .12 * (face - .5)
for _ in range(170):  # craters with bright rims
    a, b = rng.uniform(-.95, .95, 2); r = .010 + .07 * rng.random() ** 5
    q = np.hypot(u - a, v - b) / r
    tone += .16 * np.exp(-((q - 1) * 4) ** 2) - .09 * (q < 1)
moon = tone * (.35 + .65 * np.clip(u * -.35 + v * -.30 + z * .88, 0, 1) ** .6)
da = (az - MOON[1]) * np.cos(np.radians(el)); de = el - MOON[0]
mx, my = ((da / R + 1) / 2 * n).astype(np.float32), ((1 - de / R) / 2 * n).astype(np.float32)
img = cv2.remap(moon.astype(np.float32), mx, my, cv2.INTER_LINEAR, borderValue=0)
edge = np.clip((R - d) * 9, 0, 1)[..., None]
thin = .80 + .20 * np.clip(1.4 - .5 * l, 0, 1)[..., None]
sky = sky * (1 - edge) + edge * (img[..., None] * np.array((2.5, 2.75, 3.1)) * thin)
# The far rim of the city: three rows of roofs, each paler than the one before.
for row, (hi, seed) in enumerate(((7.5, 1), (5.2, 2), (3.4, 3))):
    r = np.random.default_rng(seed); x = 0
    while x < w:
        bw = int(r.uniform(14, 60)); top = hi * r.uniform(.35, 1) ** 1.3
        y0 = int((90 - top) / 180 * h); y1 = int(91.5 / 180 * h)
        c = np.array((.055, .075, .16)) * (1.5 - .35 * row) + np.array((.05, .02, .06)) * (2 - row)
        sky[y0:y1, x:x + bw] = c
        for yy_ in range(y0 + 3, y1 - 2, 4):
            on = r.random(max(1, bw // 4)) < .30
            for i, o in enumerate(on):
                if o and i * 4 + 3 < bw:
                    sky[yy_:yy_ + 2, x + i * 4 + 1:x + i * 4 + 3] = np.array([(1.2, .75, .35), (.55, .85, 1.3), (1.2, .30, .75), (1.1, 1, .8)][r.choice(4, p=(.42, .33, .10, .15))]) * r.uniform(.25, .9)
        if r.random() < .22:
            sky[y0 - 3:y0, x + bw // 2:x + bw // 2 + 3] = (2.4, .15, .12)
        x += bw + int(r.uniform(0, 5))
sky[int(91.5 / 180 * h):] = (.03, .035, .07)
bake = sky.copy()
bake[d < R + .5] = np.array((.35, .5, .9))  # the moon itself is the "sun" of the map
bake = cv2.resize(np.minimum(bake, 4).astype(np.float32), (512, 256), interpolation=cv2.INTER_AREA)
with open(os.path.join(cache, 'sky_neon.pfm'), 'wb') as f:
    f.write(b'PF\n512 256\n-1.0\n' + bake[::-1].astype('<f4').tobytes())
Image.fromarray((np.sqrt(np.clip(sky[:h * 9 // 16] / 4, 0, 1)) * 255 + .5).astype(np.uint8)).save(f'{out}/sky.jpg', quality=84, optimize=True)
print('moon: elevation %.1f, azimuth in the picture %.1f' % MOON, ' mean sky', bake[:128].mean((0, 1)))
for n_ in ('signs.jpg', 'sky.jpg'):
    print(n_, os.path.getsize(f'{out}/{n_}'))
