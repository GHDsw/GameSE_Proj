"""Bake local faction crops from the project's downloaded Copernicus GLO-90 archive."""

import argparse
from functools import lru_cache
import math
from pathlib import Path
import re
import struct

import numpy as np
from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
SIDE = 257
POSTS = 1200
HALF_LATITUDE = 0.08
RECIPE = re.compile(r'^(?:FACTION|CITY)\((\w+), L"[^"]+", (\d+\.\d+), (\d+\.\d+),')


@lru_cache(maxsize=24)
def load_dem_tile(archive, west, south):
    name = f"Copernicus_DSM_COG_30_N{south:02d}_00_E{west:03d}_00_DEM"
    with Image.open(archive / (name + ".tif")) as tile:
        width, height = tile.size
        tiepoint = tile.tag_v2.get(33922)
        scale = tile.tag_v2.get(33550)
        if height != POSTS or not tiepoint or tiepoint[:5] != (0, 0, 0, west, south + 1):
            raise ValueError(f"Unexpected Copernicus Y grid: {name}")
        if not scale or not np.allclose(scale[:2], (1 / width, 1 / POSTS), rtol=0, atol=1e-12):
            raise ValueError(f"Unexpected Copernicus X grid: {name}")
        values = np.asarray(tile)
        nodata = tile.tag_v2.get(42113)
        if not np.isfinite(values).all() or (nodata is not None and (values == float(nodata)).any()):
            raise ValueError(f"Missing elevation in {name}")
        return values


def bake(archive, destination):
    def load(west, south):
        return load_dem_tile(archive, west, south)

    def row_samples(row_posts, longitude):
        west_tiles = np.floor(longitude).astype(int)
        south_tiles = (row_posts - 1) // POSTS
        result = np.empty((SIDE, SIDE))
        for south in np.unique(south_tiles):
            row_mask = south_tiles == south
            rows = (south + 1) * POSTS - row_posts[row_mask]
            for west in np.unique(west_tiles):
                tile = load(west, south)
                col_mask = west_tiles == west
                width = tile.shape[1]
                x = (longitude[col_mask] - west) * width
                columns = np.floor(x).astype(int)
                fraction = x - columns
                left = tile[np.ix_(rows, columns)]
                right = tile[np.ix_(rows, np.minimum(columns + 1, width - 1))]
                edge = columns + 1 == width
                if edge.any():
                    right[:, edge] = load(west + 1, south)[rows, 0][:, None]
                result[np.ix_(row_mask, col_mask)] = left * (1 - fraction) + right * fraction
        return result

    sources = [ROOT / "SimpleGame/World" / name for name in ("FactionSites.inc", "CitySites.inc")]
    sites = [RECIPE.match(line).groups() for source in sources for line in source.read_text(encoding="utf-8").splitlines()
             if line.startswith(("FACTION(", "CITY("))]
    destination.mkdir(parents=True, exist_ok=True)
    files = []
    for site, lat, lon in sites:
        latitude, longitude = float(lat), float(lon)
        half_longitude = HALF_LATITUDE / math.cos(math.radians(latitude))
        x = np.linspace(longitude - half_longitude, longitude + half_longitude, SIDE)
        y = POSTS * np.linspace(latitude + HALF_LATITUDE, latitude - HALF_LATITUDE, SIDE)
        rows = np.floor(y).astype(int)
        fraction = (y - rows)[:, None]
        heights = (1 - fraction) * row_samples(rows, x) + fraction * row_samples(rows + 1, x)
        if (heights < -500).any() or (heights > 9000).any():
            raise ValueError(f"Unexpected elevation range: {site}")
        data = struct.pack("<4sHH", b"WUY1", SIDE, 16) + np.rint(heights).astype("<i2").tobytes()
        files.append((destination / (site + ".bin"), data))
        print(f"{site}: {heights.min():.0f}..{heights.max():.0f} m")
    for path, data in files:
        path.write_bytes(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("destination", type=Path)
    arguments = parser.parse_args()
    bake(arguments.archive, arguments.destination)
