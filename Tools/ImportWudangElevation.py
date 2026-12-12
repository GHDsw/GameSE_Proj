"""Bake a Wudang or regional Jianghu map from the local Copernicus archive."""
import argparse
import json
from pathlib import Path
import struct

import numpy as np
from PIL import Image

SIDE = 257
GAME_SPACING = 16
SOURCE_SPACING = 72
LATITUDE, LONGITUDE = 32.455, 111.066
SAMPLES_PER_DEGREE = 3600
SOURCE_ROOT = "https://copernicus-dem-30m.s3.eu-central-1.amazonaws.com"
LANDMARK_SOURCE = "https://whc.unesco.org/en/list/705/maps/"


def crop(archive, destination, jianghu=False):
    latitude = np.deg2rad(LATITUDE)
    eccentricity_squared = 0.00669437999014
    denominator = np.sqrt(1 - eccentricity_squared * np.sin(latitude) ** 2)
    metres_lon = np.pi / 180 * 6378137 / denominator * np.cos(latitude)
    metres_lat = np.pi / 180 * 6378137 * (1 - eccentricity_squared) / denominator ** 3
    offsets = (np.arange(SIDE) - (SIDE - 1) / 2) * SOURCE_SPACING
    longitudes = LONGITUDE + offsets / metres_lon
    latitudes = LATITUDE - offsets / metres_lat
    spacing = SAMPLES_PER_DEGREE
    root = SOURCE_ROOT
    if jianghu:
        longitudes = np.linspace(110.5, 118.5, SIDE)
        latitudes = np.linspace(35.25, 29.25, SIDE)
        spacing = 1200
        root = SOURCE_ROOT.replace("30m", "90m")
    x = longitudes * spacing
    y = latitudes * spacing
    ix, iy = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = x - ix, (y - iy)[:, None]
    tiles = {}

    def sample_nodes(columns, rows):
        # AWS Copernicus tiles retain the west and north sample nodes.
        west_degrees = columns // spacing
        south_degrees = (rows - 1) // spacing
        result = np.empty((rows.size, columns.size))
        for south in np.unique(south_degrees):
            for west in np.unique(west_degrees):
                arc_seconds = 30 if jianghu else 10
                name = f"Copernicus_DSM_COG_{arc_seconds}_N{south:02d}_00_E{west:03d}_00_DEM"
                if name not in tiles:
                    with Image.open(archive / f"{name}.tif") as raster:
                        tiepoint = raster.tag_v2.get(33922)
                        scale = raster.tag_v2.get(33550)
                        if (raster.size != (spacing, spacing) or not tiepoint or not scale
                                or tiepoint[:5] != (0, 0, 0, west, south + 1)
                                or not np.allclose(scale[:2], 1 / spacing, rtol=0, atol=1e-12)):
                            raise ValueError(f"Unexpected Copernicus grid for {name}")
                        nodata = raster.tag_v2.get(42113)
                        tiles[name] = np.asarray(raster), float(nodata) if nodata is not None else None
                heights, nodata = tiles[name]
                row_mask = south_degrees == south
                column_mask = west_degrees == west
                row = (south + 1) * spacing - rows[row_mask]
                column = columns[column_mask] - west * spacing
                values = heights[np.ix_(row, column)]
                if (not np.isfinite(values).all() or (values < -500).any() or (values > 9000).any()
                        or (nodata is not None and (values == nodata).any())):
                    raise ValueError(f"Missing or invalid elevation in {name}")
                result[np.ix_(row_mask, column_mask)] = values
        return result

    low = (1 - fx) * sample_nodes(ix, iy) + fx * sample_nodes(ix + 1, iy)
    high = (1 - fx) * sample_nodes(ix, iy + 1) + fx * sample_nodes(ix + 1, iy + 1)
    encoded = np.rint((1 - fy) * low + fy * high).astype("<i2")
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(struct.pack("<4sHH", b"WUY1", SIDE, GAME_SPACING) + encoded.tobytes())
    metadata = {
        "id": "wudang-glo30",
        "binaryFormat": "WUY1, little-endian signed 16-bit metres",
        "samples": [SIDE, SIDE],
        "sampleSpacingSourceMeters": SOURCE_SPACING,
        "sampleSpacingGameMeters": GAME_SPACING,
        "centerLatitude": LATITUDE,
        "centerLongitude": LONGITUDE,
        "bounds": {
            "south": float(latitudes[-1]), "north": float(latitudes[0]),
            "west": float(longitudes[0]), "east": float(longitudes[-1])
        },
        "minimumMeters": int(encoded.min()),
        "maximumMeters": int(encoded.max()),
        "sources": [f"{root}/{name}/{name}.tif" for name in sorted(tiles)],
        "horizontalReference": "WGS 84 (EPSG:4326)",
        "verticalReference": "EGM2008 (EPSG:3855), metres",
        "rows": "north to south",
        "landmarkReference": LANDMARK_SOURCE,
        "attribution": "WudangElevation.txt"
    }
    if jianghu:
        metadata.update({
            "id": "jianghu-glo90",
            "centerLatitude": 32.25,
            "centerLongitude": 114.5,
            "sampleSpacingDegrees": [8 / 256, 6 / 256],
            "landmarkReference": [LANDMARK_SOURCE, "https://whc.unesco.org/en/list/1305/maps/",
                                  "https://whc.unesco.org/en/list/1002/maps/"],
            "attribution": "JianghuElevation.txt"
        })
        del metadata["sampleSpacingSourceMeters"]
    destination.with_suffix(".json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
    print(f"{SIDE} x {SIDE}, {len(tiles)} source tiles, {encoded.min()}..{encoded.max()} m, {destination}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--jianghu", action="store_true", help="Use the GLO-90 archive for the regional overland map")
    args = parser.parse_args()
    crop(args.archive, args.destination, args.jianghu)
