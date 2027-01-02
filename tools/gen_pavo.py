#!/usr/bin/env python3
"""Writes src/render/pavo_plates.h: the flat and moulded parts of the BETAFPV Pavo20 Pro II. Needs shapely, mapbox_earcut, numpy.
The points were read off the dimension drawing on betafpv.com (Pavo20_Pro_II_Brushless_Whoop_Frame_dimensions.jpg, 1600 x 900):
seen from above 4.262 pixels are 1 mm, from the side 10.67. All sizes printed in the drawing fit within 0.2 mm."""
import math, os, numpy as np, mapbox_earcut as earcut
from shapely.geometry import Polygon, Point, LineString, box
from shapely.ops import unary_union
def soft(q, r): return q.buffer(r).buffer(-2 * r).buffer(r)
# carbon plate: pixels of the drawing enlarged four times, centre at (823, 782), nose up. x forward, y left.
T = lambda p: [((782 - y) / 17.05, (823 - x) / 17.05) for x, y in p]
mir = lambda q: Polygon([(x, -y) for x, y in q.exterior.coords])
half = [(823,318),(600,318),(565,328),(545,350),(510,402),(484,415),(465,405),(388,310),(374,262),(380,210),(372,182),(310,110),(260,88),(215,103),(150,157),(129,212),
        (135,240),(160,275),(168,310),(168,1254),(160,1289),(135,1324),(129,1358),(150,1407),(215,1461),(260,1475),(310,1454),(372,1382),(380,1352),(376,1305),(392,1252),
        (480,1145),(505,1133),(528,1150),(565,1240),(585,1270),(610,1278),(823,1278)]
q = Polygon(T(half)); plate = unary_union([q, mir(q)])
big = [(220,365),(228,338),(255,330),(300,345),(345,380),(470,525),(485,570),(485,610),(478,632),(420,700),(408,735),(408,830),(420,862),(478,930),(485,955),(485,990),
       (470,1035),(340,1190),(300,1220),(255,1234),(228,1222),(220,1195)]
tri = [(555,612),(569,606),(582,612),(630,675),(630,690),(585,738),(490,738),(478,722),(482,705)]
slit = [(618,408),(650,432),(770,432),(779,447),(655,572),(640,572),(595,520),(595,508),(635,455),(606,416)]
back = [(620,1046),(655,1075),(677,1060),(677,1030),(690,1013),(705,1016),(779,1090),(779,1110),(760,1128),(685,1128),(608,1056)]
cut = []
for p in (big, tri, [(x, 1564 - y) for x, y in tri], slit, back): a = Polygon(T(p)); cut += [a, mir(a)]
cut.append(Polygon(T([(797,520),(849,520),(965,640),(965,655),(915,720),(895,731),(750,731),(730,720),(682,655),(682,640)])))
cut.append(Polygon(T([(750,833),(897,833),(915,844),(958,900),(958,918),(835,1045),(810,1045),(688,918),(688,900),(732,844)])))
cut = [soft(c, .35) for c in cut]
for s in (-1, 1):
    cut += [Point(22.9, s * 13).buffer(1.5), Point(-14.8, s * 13).buffer(1.5), Point(33.2, s * 33.2).buffer(2), Point(-33.2, s * 33.2).buffer(2)]
    cut.append(Polygon(T([(823 + s * x, y) for x, y in ((118,1172),(136,1168),(143,1205),(125,1211))])))
Plate = soft(plate, .3).difference(unary_union(cut))
# moulded web between two rings; the model turns it round the centre four times
motors = [Point(33.2, b * 33.2) for b in (-1, 1)]
web = box(15, -14, 54.4, 14).difference(unary_union([Polygon([(51.7, -5.6), (51.7, 5.6), (41, 0)]).buffer(-.5).buffer(.5), box(27.4, -1.5, 32.4, 1.5).buffer(.5)]))
Web = soft(web.difference(unary_union([m.buffer(29.8, 64) for m in motors])), .5)
Tray = box(-10.5, -11, 10.5, 11).union(box(-15.5, -4, 15.5, 4)).union(box(-3, -15.5, 3, 15.5)).difference(unary_union([box(-4.6, -8.6, 4.6, 8.6)]))
# camera cheek from the side: x forward, y up
S = lambda p: [((748 - x) / 10.67, (364.5 - y) / 10.67) for x, y in p]
cheek = Polygon(S([(450,138),(215,102),(197,104),(183,114),(150,180),(125,250),(115,300),(122,335),(150,360),(250,415),(280,425),(415,425),(440,412),(450,395)]))
Cheek = soft(cheek, .5).difference(unary_union([LineString(S([(325,160),(360,185),(380,230)])).buffer(1.2), LineString(S([(255,350),(300,348),(340,330)])).buffer(1.1), Point(S([(278,254)])[0]).buffer(1.3)]))
Window = LineString(S([(240,162),(190,303)])).buffer(2.3)
# frame on top of the video unit, seen from above
def both(p): a = Polygon(p + [(x, -y) for x, y in p[::-1]]); return a
deck = both([(27.2,9),(21,18.6),(9.5,18.6),(7.5,15.6),(-11.5,15.6),(-13.5,18.6),(-21,18.6),(-25.6,12)])
Deck = soft(deck, .4).difference(unary_union([soft(both([(24.2,6.5),(19.5,13.5),(12.2,13.5),(10.6,10)]), .5), soft(both([(7.2,8.4),(-10.4,8.4)]), .5), soft(both([(-13.6,10),(-16,13.5),(-19.5,13.5),(-22.6,9)]), .5)] +
    [soft(Polygon([(7.2, s * 10.6), (7.2, s * 13.6), (-10.4, s * 13.6), (-10.4, s * 10.6)]), .3) for s in (-1, 1)]))
# hood: a roof with a window and two slopes with slots, each in its own plane (origin b, first axis to e, second towards a)
A, B, C, E = (45.5, 6.2, 30.1), (51.2, 13.4, 24.6), (25, 8, 25.2), (27.4, 13.9, 21.2)
def face(b, e, a):
    b, e, a = map(np.array, (b, e, a)); u = (e - b) / np.linalg.norm(e - b); v = a - b - u * np.dot(a - b, u); v /= np.linalg.norm(v)
    return lambda p: (float(np.dot(np.array(p) - b, u)), float(np.dot(np.array(p) - b, v)))
m = lambda p: (p[0], -p[1], p[2])
f = face(A, C, m(A)); roof = Polygon([f(A), f(C), f(m(C)), f(m(A))]); c = roof.centroid
Roof = roof.difference(soft(Polygon([(c.x + x, c.y + y) for x, y in ((-7.4,-2.6),(-7.4,2.6),(-4,4.3),(4.6,4.3),(6.6,2),(6.6,-2),(4.6,-4.3),(-4,-4.3))]), .5))
f = face(B, E, A); slope = Polygon([f(B), f(E), f(C), f(A)]); c = slope.centroid
Slope = slope.difference(unary_union([LineString([(c.x + k * 3.1 - 1.2, c.y - 1.2), (c.x + k * 3.1 + 1.2, c.y + 1.5)]).buffer(.75) for k in (-1, 0, 1)]))
def mesh(q, tol=.04):
    rings = []
    for r in [q.exterior] + list(q.interiors):
        c = np.array(Polygon(r).simplify(tol).exterior.coords)[:-1]
        a = sum(c[i-1][0] * c[i][1] - c[i][0] * c[i-1][1] for i in range(len(c)))
        rings.append(c if (a > 0) == (len(rings) == 0) else c[::-1])
    v = np.concatenate(rings); ends = np.cumsum([len(r) for r in rings]).astype(np.uint32)
    return v, ends, earcut.triangulate_float64(v, ends)
out = ['// Generated by tools/gen_pavo.py from the drawing of the maker. Units: 0.01 mm.', '#pragma once', '#include "source_one.h"', 'namespace fpv {']
for n, q in dict(Plate=Plate, Web=Web, Tray=Tray, Cheek=Cheek, Window=Window, Deck=Deck, Roof=Roof, Slope=Slope).items():
    assert q.geom_type == 'Polygon', (n, q.geom_type)
    v, e, t = mesh(q)
    out.append(f'static const int16_t kPavo{n}V[][2] = {{' + ','.join('{%d,%d}' % (round(a * 100), round(b * 100)) for a, b in v) + '};')
    out.append(f'static const uint16_t kPavo{n}E[] = {{' + ','.join(map(str, e)) + f'}}, kPavo{n}T[] = {{' + ','.join(map(str, t)) + '};')
    out.append(f'static const PlateShape kPavo{n}{{kPavo{n}V, kPavo{n}E, kPavo{n}T, {len(e)}, {len(t) // 3}}};')
    print(n, len(v), 'points', len(e) - 1, 'holes', len(t) // 3, 'triangles', np.round(q.bounds, 1))
out.append('}  // namespace fpv')
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../src/render/pavo_plates.h'), 'w').write('\n'.join(out) + '\n')
