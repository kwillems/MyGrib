"""Build World.idx from Natural Earth 1:10m ZIPs. Requires pyshp and shapely 2.
Pass the directory of source ZIPs and the output filename. Source URLs:
https://naturalearth.s3.amazonaws.com/10m_physical/ne_10m_{land,lakes}.zip
https://naturalearth.s3.amazonaws.com/10m_cultural/ne_10m_{urban_areas,populated_places_simple}.zip
"""
import hashlib
import math
import struct
import sys
import zlib
from collections import defaultdict
from pathlib import Path

import shapefile
from shapely import STRtree, union_all
from shapely.geometry import shape, box

source = Path(sys.argv[1])
groups = defaultdict(bytearray)
sequence = 0
land = defaultdict(list)


def north(y):
    return math.degrees(math.asinh(math.tan(math.radians(y))))


def integer(buf, i):
    v = i * 2 if i >= 0 else -2 * i - 1
    while v >= 128:
        buf.append((v & 127) | 128)
        v >>= 7
    buf.append(v)


def feature(key, kind, rings, label=b''):
    global sequence
    sequence += 1
    buf = groups[key]
    for n in (kind, sequence, len(label)):
        integer(buf, n)
    buf.extend(label)
    buf.extend(bytes(32))  # reserved feature bounds in NLM1
    integer(buf, len(rings))
    for ring in rings:
        integer(buf, len(ring))
        x = y = 0
        for lon, lat in ring:
            u, v = round(lon * 1e7), round(lat * 1e7)
            assert abs(u - x) < 2**31 and abs(v - y) < 2**31
            integer(buf, u - x)
            integer(buf, v - y)
            x, y = u, v


def polygons(g):
    if g.is_empty:
        return
    if g.geom_type == "Polygon":
        yield g
    elif hasattr(g, "geoms"):
        for part in g.geoms:
            yield from polygons(part)


def cell(x):
    return math.floor(x / 10) * 10


for name, kind in [('land', 1), ('lakes', 0), ('urban_areas', 2), ('populated_places_simple', 20)]:
    if kind == 2:
        trees = {key: STRtree(parts) for key, parts in land.items()}
    path = source / f'ne_10m_{name}.zip'
    print(path, hashlib.sha256(path.read_bytes()).hexdigest(), flush=True)
    with shapefile.Reader(str(path)) as reader:
        for record in reader.iterShapeRecords():
            if kind == 20:
                x, y = record.shape.points[0]
                if abs(y) >= 89:
                    continue
                rank = record.record.scalerank
                for level in range(3):
                    if rank <= (4, 8, 20)[level]:
                        feature((level, cell(x), cell(y)), 20 + int(rank > 4) + int(rank > 7),
                                [[(x, y)]], record.record.name.encode())
                continue
            for poly in polygons(shape(record.shape.__geo_interface__)):
                x0, y0, x1, y1 = poly.bounds
                if not poly.is_valid:
                    poly = poly.buffer(0)
                for level, tol in enumerate((.025, .004, 0)):
                    if max(x1-x0, y1-y0) < tol or (not level and kind == 2):
                        continue
                    g = poly.simplify(tol) if tol else poly
                    for x in range(cell(x0), cell(x1)+1, 10):
                        for y in range(cell(y0), cell(y1)+1, 10):
                            clip = box(x, max(y, -89.9), x+10, min(y+10, 89.9))
                            part = g.intersection(clip)
                            key = (level, x, y)
                            if kind == 2:
                                tree = trees.get(key)
                                if tree is None:
                                    continue
                                candidates = tree.geometries.take(tree.query(part))
                                part = part.intersection(union_all(candidates))
                            for p in polygons(part):
                                if kind == 1:
                                    land[key].append(p)
                                feature((level, x, y), kind, [p.exterior.coords]+[r.coords for r in p.interiors])

header = bytearray(struct.pack('<4sI', b'NLM1', len(groups)))
payload = bytearray()
checks = bytearray()
for (level, x, y), buf in sorted(groups.items()):
    data = struct.pack('>I', len(buf)) + zlib.compress(buf, 6)
    header.extend(struct.pack('<4dqii', x, north(max(y,-89.9)), x+10, north(min(y+10,89.9)),
                              8+48*len(groups)+len(payload), len(data), level))
    payload.extend(data)
    checks.extend(hashlib.sha256(data).digest())
print(len(groups), len(header)+len(payload), hashlib.sha256(header+checks).hexdigest())
Path(sys.argv[2]).write_bytes(header+payload+checks)
