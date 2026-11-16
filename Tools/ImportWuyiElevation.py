"""Create the prototype's metre-grid asset from the public N27 E117 GLO-30 tile."""

import argparse
from pathlib import Path
import struct

import numpy as np
from PIL import Image


SIDE = 257
GAME_SPACING = 16
SOURCE_SPACING = 24
LATITUDE = 27.648
LONGITUDE = 117.926
TILE_NAME = "Copernicus_DSM_COG_10_N27_00_E117_00_DEM"


def convert(source, destination):
    with Image.open(source) as raster:
        if raster.size != (3600, 3600) or raster.tag_v2.get(33922) != (0, 0, 0, 117, 28, 0):
            raise ValueError(f"Expected the original {TILE_NAME} GeoTIFF")
        elevation = np.asarray(raster, dtype=np.float64)

    # WGS84 local east/north metre scales around the centre of this crop.
    latitude = np.deg2rad(LATITUDE)
    eccentricity_squared = 0.00669437999014
    denominator = np.sqrt(1 - eccentricity_squared * np.sin(latitude) ** 2)
    metres_lon = np.pi / 180 * 6378137 / denominator * np.cos(latitude)
    metres_lat = np.pi / 180 * 6378137 * (1 - eccentricity_squared) / denominator ** 3
    offsets = (np.arange(SIDE) - (SIDE - 1) / 2) * SOURCE_SPACING
    east = ((LONGITUDE + offsets / metres_lon) - 117) * 3600
    north = (28 - (LATITUDE - offsets / metres_lat)) * 3600
    x, z = east.astype(int), north.astype(int)
    if x.min() < 0 or z.min() < 0 or x.max() + 1 >= 3600 or z.max() + 1 >= 3600:
        raise ValueError("Crop lies outside the source tile")
    fx, fz = east - x, (north - z)[:, None]
    top = (1 - fx) * elevation[z[:, None], x] + fx * elevation[z[:, None], x + 1]
    bottom = (1 - fx) * elevation[z[:, None] + 1, x] + fx * elevation[z[:, None] + 1, x + 1]
    heights = (1 - fz) * top + fz * bottom
    if not np.isfinite(heights).all() or (heights < -500).any() or (heights > 9000).any():
        raise ValueError("Crop contains invalid elevation samples")

    encoded = np.rint(heights).astype("<i2")
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(struct.pack("<4sHH", b"WUY1", SIDE, GAME_SPACING) + encoded.tobytes())
    print(f"{SIDE} x {SIDE} | {encoded.min()} to {encoded.max()} m | {destination}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    convert(args.source, args.destination)
