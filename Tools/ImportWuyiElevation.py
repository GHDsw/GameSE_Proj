"""Create the prototype's metre-grid asset from the public N27 E117 GLO-30 tile."""

import argparse
import json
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


def convert(source, destination, regional=False, center_latitude=None, center_longitude=None, terrain_id=None):
    with Image.open(source) as raster:
        tiepoint = raster.tag_v2.get(33922)
        scale = raster.tag_v2.get(33550)
        if not tiepoint or not scale or tiepoint[:3] != (0, 0, 0) or min(raster.size) < 2:
            raise ValueError("Expected a north-up Copernicus GeoTIFF")
        west, north_edge = tiepoint[3:5]
        pixel_width, pixel_height = scale[:2]
        tile_name = source.stem
        if not tile_name.startswith("Copernicus_DSM_COG_10_"):
            tile_name = TILE_NAME if west == 117 and north_edge == 28 else None
        if tile_name is None:
            raise ValueError("Keep the original Copernicus tile filename to preserve its source URL")
        tile_url = f"https://copernicus-dem-30m.s3.eu-central-1.amazonaws.com/{tile_name}/{tile_name}.tif"
        nodata_tag = raster.tag_v2.get(42113)
        nodata = float(nodata_tag) if nodata_tag is not None else None
        elevation = np.asarray(raster, dtype=np.float64)

    # WGS84 local east/north metre scales around the centre of this crop.
    latitude_center = 27.5 if regional else LATITUDE
    longitude_center = 117.5 if regional else LONGITUDE
    if center_latitude is not None:
        latitude_center = center_latitude
    if center_longitude is not None:
        longitude_center = center_longitude
    source_spacing = 360 if regional else SOURCE_SPACING
    latitude = np.deg2rad(latitude_center)
    eccentricity_squared = 0.00669437999014
    denominator = np.sqrt(1 - eccentricity_squared * np.sin(latitude) ** 2)
    metres_lon = np.pi / 180 * 6378137 / denominator * np.cos(latitude)
    metres_lat = np.pi / 180 * 6378137 * (1 - eccentricity_squared) / denominator ** 3
    offsets = (np.arange(SIDE) - (SIDE - 1) / 2) * source_spacing
    east = ((longitude_center + offsets / metres_lon) - west) / pixel_width
    north = (north_edge - (latitude_center - offsets / metres_lat)) / pixel_height
    x, z = np.floor(east).astype(int), np.floor(north).astype(int)
    if x.min() < 0 or z.min() < 0 or x.max() + 1 >= elevation.shape[1] or z.max() + 1 >= elevation.shape[0]:
        raise ValueError("Crop lies outside the source tile")
    fx, fz = east - x, (north - z)[:, None]
    corners = [elevation[z[:, None] + dy, x + dx] for dy, dx in ((0, 0), (0, 1), (1, 0), (1, 1))]
    for values in corners:
        if (not np.isfinite(values).all() or (values < -500).any() or (values > 9000).any()
                or (nodata is not None and (values == nodata).any())):
            raise ValueError("Crop contains missing or invalid samples; select a complete source crop")
    top = (1 - fx) * corners[0] + fx * corners[1]
    bottom = (1 - fx) * corners[2] + fx * corners[3]
    heights = (1 - fz) * top + fz * bottom
    if not np.isfinite(heights).all() or (heights < -500).any() or (heights > 9000).any():
        raise ValueError("Crop contains invalid elevation samples")

    encoded = np.rint(heights).astype("<i2")
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(struct.pack("<4sHH", b"WUY1", SIDE, GAME_SPACING) + encoded.tobytes())
    metadata = {
        "id": terrain_id or ("wuyi-region-glo30" if regional else "wuyi-glo30"),
        "conversionVersion": 2,
        "binaryFormat": "WUY1, little-endian signed 16-bit metres",
        "width": SIDE,
        "height": SIDE,
        "sampleSpacingGameMeters": GAME_SPACING,
        "sampleSpacingSourceMeters": source_spacing,
        "minimumMeters": int(encoded.min()),
        "maximumMeters": int(encoded.max()),
        "centerLatitude": latitude_center,
        "centerLongitude": longitude_center,
        "source": f"Copernicus GLO-30 Public, {tile_name}",
        "sourceUrl": tile_url,
        "horizontalReference": "WGS 84 (EPSG:4326)",
        "verticalReference": "EGM2008 (EPSG:3855), metres",
        "rows": "north to south",
        "noDataPolicy": "reject a crop if any contributing source sample is missing or invalid",
        "attribution": "WuyiElevation.txt",
    }
    destination.with_suffix(".json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
    print(f"{SIDE} x {SIDE} | {encoded.min()} to {encoded.max()} m | {destination}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--regional", action="store_true", help="Extract a 92.16km regional template")
    parser.add_argument("--center-latitude", type=float)
    parser.add_argument("--center-longitude", type=float)
    parser.add_argument("--id", dest="terrain_id")
    args = parser.parse_args()
    convert(args.source, args.destination, args.regional, args.center_latitude, args.center_longitude, args.terrain_id)
