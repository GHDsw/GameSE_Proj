"""Pack the local GLO-90 archive and one graded road network in a common world grid."""

import argparse
import heapq
import math
import re
import struct
from collections import defaultdict

import numpy as np

from BakeCityRoads import VIA
from BakeFactionElevation import RECIPE, ROOT, load_dem_tile


POSTS = 64
CELLS = 128
WEST, SOUTH = 70, 15
FERRY_SHORES = ((20.272, 110.171), (20.015, 110.190))
DIRECTIONS = ((0, 1), (1, 0), (0, -1), (-1, 0))


def cell_at(latitude, longitude):
    return math.floor((longitude - WEST) * CELLS), math.floor((latitude - SOUTH) * CELLS)


def pack_tiles(archive):
    tiles = {}
    for path in sorted(archive.glob('Copernicus_DSM_COG_30_*_DEM.tif')):
        match = re.search(r'_N(\d+)_00_E(\d+)_00_DEM', path.name)
        if not match:
            continue
        south, west = map(int, match.groups())
        values = load_dem_tile(archive, west, south)[::-1]
        # Average each footprint instead of aliasing the source at one pixel per post.
        rows = np.arange(POSTS) * values.shape[0] // POSTS
        cols = np.arange(POSTS) * values.shape[1] // POSTS
        area = np.diff(np.append(rows, values.shape[0]))[:, None] * np.diff(np.append(cols, values.shape[1]))
        sums = np.add.reduceat(np.add.reduceat(values, rows, axis=0), cols, axis=1)
        tiles[(west - WEST, south - SOUTH)] = np.rint(sums / area).astype('<i2')
    if not tiles:
        raise ValueError('No GLO-90 files in the archive')
    return tiles


def heights(tiles, cell):
    x, y = ((axis + 0.5) * POSTS / CELLS - 0.5 for axis in cell)
    left, bottom = math.floor(x), math.floor(y)
    total = weight = 0.0
    for iy, wy in ((bottom, 1 - (y - bottom)), (bottom + 1, y - bottom)):
        for ix, wx in ((left, 1 - (x - left)), (left + 1, x - left)):
            tx, col = divmod(ix, POSTS)
            ty, row = divmod(iy, POSTS)
            tile = tiles.get((tx, ty))
            if tile is not None:
                total += int(tile[row, col]) * wx * wy
                weight += wx * wy
    return total / weight if weight else None


def grid_line(start, end):
    x, y = start
    dx, dy = end[0] - x, end[1] - y
    nx, ny = abs(dx), abs(dy)
    sx, sy = (1 if dx > 0 else -1), (1 if dy > 0 else -1)
    ix = iy = 0
    yield x, y
    while ix < nx or iy < ny:
        if iy == ny or (ix < nx and (2 * ix + 1) * ny <= (2 * iy + 1) * nx):
            x += sx
            ix += 1
        else:
            y += sy
            iy += 1
        yield x, y


def bake(archive, destination):
    tiles = pack_tiles(archive)
    world = ROOT / 'SimpleGame/World'
    city_text = (world / 'CitySites.inc').read_text(encoding='utf-8')
    cities = {}
    city_areas = []
    for line in city_text.splitlines():
        if not line.startswith('CITY('):
            continue
        name, lat, lon = RECIPE.match(line).groups()
        x, y = cities[name] = cell_at(float(lat), float(lon))
        width, depth = map(int, line.rstrip(')').rsplit(',', 2)[1:])
        city_areas.extend((ix, iy) for iy in range(y-depth, y+depth+1) for ix in range(x-width, x+width+1))

    roads = defaultdict(int)

    def connect(points):
        for start, end in zip(points, points[1:]):
            line = iter(grid_line(start, end))
            a = next(line)
            for b in line:
                d = DIRECTIONS.index((b[0] - a[0], b[1] - a[1]))
                roads[a] |= 1 << d
                roads[b] |= 1 << ((d + 2) % 4)
                a = b

    for a, b, kind in re.findall(r'^CITY_ROAD\((\w+), (\w+), \d+, (\w+)\)',
                                 (world / 'CityRoads.inc').read_text(encoding='utf-8'), re.M):
        via = VIA.get((a, b), ())
        if kind == 'Ferry':
            connect([cities[a], *(cell_at(*point) for point in via), cell_at(*FERRY_SHORES[0])])
            connect([cell_at(*FERRY_SHORES[1]), cities[b]])
        else:
            connect([cities[a], *(cell_at(*point) for point in via), cities[b]])

    main_network = tuple(roads)
    faction_areas = []
    for line in (world / 'FactionSites.inc').read_text(encoding='utf-8').splitlines():
        if not line.startswith('FACTION('):
            continue
        _, lat, lon = RECIPE.match(line).groups()
        x, y = center = cell_at(float(lat), float(lon))
        nearest = min(main_network, key=lambda p: (p[0]-x)**2 + (p[1]-y)**2)
        connect([nearest, center])
        faction_areas.extend((ix, iy) for iy in range(y-5, y+6) for ix in range(x-5, x+6))

    # Lower the road and settlement grades to the nearest sustainable climb.
    # A single graph solve handles junctions and prevents disagreements at tile boundaries.
    grades = {}
    for cell in set(roads).union(city_areas, faction_areas):
        elevation = heights(tiles, cell)
        if elevation is None and cell not in roads:
            continue
        grades[cell] = round((elevation or 0) / 30)
    queue = [(height, cell) for cell, height in grades.items()]
    heapq.heapify(queue)
    while queue:
        height, cell = heapq.heappop(queue)
        if height != grades[cell]:
            continue
        for dx, dy in DIRECTIONS:
            other = (cell[0] + dx, cell[1] + dy)
            if other in grades and grades[other] > height + 1:
                grades[other] = height + 1
                heapq.heappush(queue, (height + 1, other))

    destination.parent.mkdir(parents=True, exist_ok=True)
    with destination.open('wb') as output:
        output.write(struct.pack('<4sHHII', b'CWX1', POSTS, CELLS, len(tiles), len(grades)))
        for (x, y), elevations in tiles.items():
            output.write(struct.pack('<hh', x, y))
            output.write(elevations.tobytes())
        for (x, y), height in sorted(grades.items()):
            output.write(struct.pack('<hhhH', x, y, height, roads.get((x, y), 0)))
    print(f'{len(tiles)} DEM tiles, {len(cities)} cities, {len(roads)} road cells, {len(grades)} graded cells')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=type(ROOT))
    parser.add_argument('destination', type=type(ROOT))
    args = parser.parse_args()
    bake(args.archive, args.destination)
