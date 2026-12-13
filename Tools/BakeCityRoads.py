"""Build a connected nationwide city graph and bake DEM strips for its playable roads."""

import argparse
import itertools
import math
import struct
from pathlib import Path

import numpy as np

from BakeFactionElevation import POSTS, RECIPE, ROOT, load_dem_tile


SIDE = 65
FIRST_ROW, LAST_ROW = 4, 60
FERRY = frozenset(("wuzhou", "qiongshan"))
HAINAN = {"qiongshan", "yazhou"}

# Waypoints guide the compressed strips through known geographic corridors.
VIA = {
    ("wuzhou", "qiongshan"): [(21.925, 110.869), (21.149, 110.281), (20.272, 110.171)],
    ("lijiang", "lhasa"): [(27.815, 99.705), (29.680, 98.600), (29.670, 97.830),
                          (30.050, 96.920), (29.860, 95.770), (29.650, 94.360)],
    ("shanhaiguan", "jinzhou"): [(40.330, 120.345), (40.620, 120.765)],
    ("guangzhou", "dapeng"): [(23.050, 113.780), (22.820, 114.150)],
}

TRUNKS = (
    "changan xianyang fengxiang tianshui lanzhou wuwei zhangye suzhou_gansu dunhuang hami turpan urumqi yining",
    "tianjin shanhaiguan jinzhou shenyang liaoyang",
    "xiangyang nanyang dengfeng luoyang zhengzhou kaifeng shangqiu xuzhou huaian yangzhou",
    "xiangyang jingzhou yueyang changsha hengyang",
    "lijiang lhasa shigatse gyantse",
    "guangzhou dapeng chaozhou zhangzhou quanzhou fuzhou ningbo",
    "wuzhou qiongshan yazhou",
)


def distance(a, b):
    lat0, lon0 = map(math.radians, a)
    lat1, lon1 = map(math.radians, b)
    haversine = math.sin((lat1 - lat0) / 2) ** 2 + math.cos(lat0) * math.cos(lat1) * math.sin((lon1 - lon0) / 2) ** 2
    return 12742 * math.asin(math.sqrt(haversine))


def road_graph(sites):
    parent = {name: name for name in sites}
    roads = {}

    def root(name):
        while name != parent[name]:
            name = parent[name]
        return name

    def connect(a, b):
        key = frozenset((a, b))
        roads.setdefault(key, (a, b))
        parent[root(a)] = root(b)

    for trunk in TRUNKS:
        names = trunk.split()
        for a, b in zip(names, names[1:]):
            connect(a, b)

    pairs = [(distance(sites[a], sites[b]), a, b) for a, b in itertools.combinations(sites, 2)
             if (a in HAINAN) == (b in HAINAN)]
    for length, a, b in sorted(pairs):
        if root(a) != root(b):
            connect(a, b)
        elif length <= 180 and not any(
            distance(sites[a], p) < length * .93 and distance(sites[b], p) < length * .93
            for name, p in sites.items() if name != a and name != b
        ):
            connect(a, b)
    if len({root(name) for name in sites}) != 1:
        raise ValueError("City road graph is disconnected")
    return list(roads.values())


def sample_strip(archive, points):
    # Row 4 and row 60 align with the entrance/exit tiles. Corridors use a
    # distance-proportional strip up to 16 km wide, keeping actual DEM relief.
    marks = np.cumsum([0] + [distance(a, b) for a, b in zip(points, points[1:])])
    along = np.clip((np.arange(SIDE) - FIRST_ROW) / (LAST_ROW - FIRST_ROW), 0, 1) * marks[-1]
    latitude = np.interp(along, marks, [point[0] for point in points])
    longitude = np.interp(along, marks, [point[1] for point in points])
    scale = np.cos(np.radians(latitude))
    lat_delta = np.gradient(latitude)
    lon_delta = np.gradient(longitude) * scale
    span = np.hypot(lat_delta, lon_delta)
    valid = span > 0
    width = min(8.0, max(2.0, marks[-1] / 12)) / 111.195
    offset = np.linspace(-width, width, SIDE)
    side_north = np.interp(np.arange(SIDE), np.flatnonzero(valid), (lon_delta[valid] / span[valid]))
    side_east = np.interp(np.arange(SIDE), np.flatnonzero(valid), (-lat_delta[valid] / span[valid] / scale[valid]))
    y = latitude[:, None] + side_north[:, None] * offset[None, :]
    x = longitude[:, None] + side_east[:, None] * offset[None, :]
    south, west = np.floor(y).astype(int), np.floor(x).astype(int)
    elevations = np.full(y.shape, np.nan)
    for tile_south, tile_west in set(zip(south.flat, west.flat)):
        selected = (south == tile_south) & (west == tile_west)
        try:
            tile = load_dem_tile(archive, tile_west, tile_south)
        except FileNotFoundError:
            continue
        row = np.minimum((tile_south + 1 - y[selected]) * POSTS, POSTS - 1)
        column = np.minimum((x[selected] - tile_west) * tile.shape[1], tile.shape[1] - 1)
        ib, jb = np.floor(row).astype(int), np.floor(column).astype(int)
        fi, fj = row - ib, column - jb
        it, jt = np.minimum(ib + 1, POSTS - 1), np.minimum(jb + 1, tile.shape[1] - 1)
        elevations[selected] = (tile[ib, jb] * (1 - fj) + tile[ib, jt] * fj) * (1 - fi) + (
            tile[it, jb] * (1 - fj) + tile[it, jt] * fj) * fi
    # Small archive gaps are filled along the strip, with large gaps reported
    # rather than silently making up terrain for an entire connection.
    missing = np.count_nonzero(np.isnan(elevations))
    if missing > elevations.size * .15 or not np.isfinite(elevations[[FIRST_ROW, LAST_ROW], SIDE // 2]).all():
        raise ValueError(f"Missing {missing}/{elevations.size} DEM samples on a road strip")
    center = elevations[:, SIDE // 2].copy()
    center_rows = np.flatnonzero(np.isfinite(center))
    center = np.interp(np.arange(SIDE), center_rows, center[center_rows])
    for j in range(elevations.shape[1]):
        values = elevations[:, j]
        known = np.flatnonzero(np.isfinite(values))
        values[:] = np.interp(np.arange(SIDE), known, values[known]) if known.size else center
    return np.rint(elevations).astype("<i2"), missing


def bake_roads(archive, destination, manifest):
    text = (ROOT / "SimpleGame/World/CitySites.inc").read_text(encoding="utf-8")
    sites = {name: (float(lat), float(lon)) for name, lat, lon in
             [RECIPE.match(line).groups() for line in text.splitlines() if line.startswith("CITY(")]}
    roads = road_graph(sites)
    buffer = bytearray(struct.pack("<4sHH", b"RDE1", SIDE, len(roads)))
    entries = ["// Generated by Tools/BakeCityRoads.py. Binary record order follows this table."]
    for a, b in roads:
        ferry = frozenset((a, b)) == FERRY
        points = [sites[a], *VIA.get((a, b), [])]
        if not ferry:
            points.append(sites[b])
        try:
            strip, missing = sample_strip(archive, points)
        except ValueError as error:
            raise ValueError(f"{a} -> {b}: {error}") from error
        buffer.extend(strip.tobytes())
        km = round(sum(distance(p, q) for p, q in zip(points, points[1:])))
        entries.append(f"CITY_ROAD({a}, {b}, {km}, {'Ferry' if ferry else 'Land'})")
        if missing:
            print(f"{a}-{b}: {missing} samples interpolated within available DEM.")
    destination.write_bytes(buffer)
    manifest.write_text("\n".join(entries) + "\n", encoding="utf-8")
    print(f"{len(sites)} city anchors, {len(roads)} links, {len(buffer):,} bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("manifest", type=Path)
    args = parser.parse_args()
    bake_roads(args.archive, args.destination, args.manifest)
