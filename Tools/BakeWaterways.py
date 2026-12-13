"""Project Natural Earth river centerlines onto the continuous world grid."""

import argparse
import json
import struct
from pathlib import Path

from BakeContinuousWorld import cell_at, grid_line


def bake(source, destination):
    entries = json.loads(source.read_text(encoding='utf-8'))['features']
    cells = set()
    for feature in entries:
        geometry = feature.get('geometry') or {}
        coordinates = geometry.get('coordinates', [])
        lines = [coordinates] if geometry.get('type') == 'LineString' else coordinates
        for line in lines:
            for (lon_a, lat_a, *_), (lon_b, lat_b, *_) in zip(line, line[1:]):
                if max(lat_a, lat_b) < 17 or min(lat_a, lat_b) > 55 or max(lon_a, lon_b) < 72 or min(lon_a, lon_b) > 136:
                    continue
                start, end = cell_at(lat_a, lon_a), cell_at(lat_b, lon_b)
                cells.update(grid_line(start, end))
    with destination.open('wb') as output:
        output.write(struct.pack('<4sI', b'RIV1', len(cells)))
        for x, y in sorted(cells):
            output.write(struct.pack('<hh', x, y))
    print(f'{len(cells)} waterway cells')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    bake(args.source, args.destination)
