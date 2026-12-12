"""Archive Copernicus GLO-90 tiles covering Natural Earth's China geometry."""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from http.client import IncompleteRead
import json
from math import floor
from pathlib import Path
import re
import time
from urllib.request import urlopen

BOUNDARY = ("https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/"
            "geojson/ne_50m_admin_0_countries.geojson")
BUCKET = "https://copernicus-dem-90m.s3.eu-central-1.amazonaws.com"
CATALOG = "https://copernicus-dem-90m.s3.amazonaws.com/tileList.txt"
TIFF_MAGIC = (b"II*\0", b"MM\0*")


def fetch(url, path, tile=False):
    if path.is_file() and path.stat().st_size:
        if not tile:
            return path.stat().st_size
        with path.open("rb") as file:
            if file.read(4) in TIFF_MAGIC:
                return path.stat().st_size
    temporary = path.with_suffix(path.suffix + ".part")
    for attempt in range(4):
        try:
            with urlopen(url, timeout=40) as response, temporary.open("wb") as file:
                expected = response.headers.get("Content-Length")
                header = response.read(4)
                if tile and header not in TIFF_MAGIC:
                    raise ValueError(f"Invalid GeoTIFF signature for {url}")
                file.write(header)
                while chunk := response.read(1024 * 1024):
                    file.write(chunk)
                size = file.tell()
                if size == 0 or (expected is not None and size != int(expected)):
                    raise IOError(f"Incomplete download for {url}")
            temporary.replace(path)
            return size
        except (OSError, ValueError, IncompleteRead) as error:
            temporary.unlink(missing_ok=True)
            if attempt == 3:
                raise RuntimeError(f"{path.name}: {error}") from error
            time.sleep(2 ** attempt)


def covering_cells(polygons):
    """Conservative coverage of each outer ring, plus all enclosed tile centers."""
    result = set()
    for polygon in polygons:
        ring = polygon[0]
        edges = list(zip(ring, ring[1:]))
        for ((ax, ay), (bx, by)) in edges:
            for y in range(floor(min(ay, by)), floor(max(ay, by)) + 1):
                for x in range(floor(min(ax, bx)), floor(max(ax, bx)) + 1):
                    result.add((y, x))
        for y in range(floor(min(p[1] for p in ring)), floor(max(p[1] for p in ring)) + 1):
            center = y + 0.5
            crossings = sorted(ax + (bx - ax) * (center - ay) / (by - ay)
                               for (ax, ay), (bx, by) in edges if (ay > center) != (by > center))
            for start, end in zip(crossings[::2], crossings[1::2]):
                for x in range(floor(start), floor(end) + 1):
                    result.add((y, x))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--workers", type=int, choices=range(1, 25), default=12)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    cache = args.output / "glo90"
    cache.mkdir(exist_ok=True)
    boundary = args.output / "countries-v5.1.2.geojson"
    catalog = args.output / "glo90-tileList.txt"
    fetch(BOUNDARY, boundary)
    fetch(CATALOG, catalog)
    china = next(f["geometry"] for f in json.loads(boundary.read_text(encoding="utf-8"))["features"]
                 if f["properties"]["ADM0_A3"] == "CHN")
    polygons = china["coordinates"] if china["type"] == "MultiPolygon" else [china["coordinates"]]
    names = set(re.findall(r"Copernicus_DSM_COG_30_[NS]\d{2}_00_[EW]\d{3}_00_DEM", catalog.read_text()))
    wanted = sorted(f"Copernicus_DSM_COG_30_N{y:02d}_00_E{x:03d}_00_DEM"
                    for y, x in covering_cells(polygons))
    tiles = [name for name in wanted if name in names]
    omitted = sorted(set(wanted) - names)
    if not tiles:
        raise ValueError("Tile list did not match the China coverage")
    manifest = {"boundary": BOUNDARY, "catalog": CATALOG, "bucket": BUCKET, "tiles": tiles,
                "cells_without_catalog_tiles": omitted}
    (args.output / "glo90-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"China GLO-90: {len(tiles)} tiles, {len(omitted)} cells absent from the catalog", flush=True)
    failures = []
    total = 0
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        jobs = [pool.submit(fetch, f"{BUCKET}/{name}/{name}.tif", cache / f"{name}.tif", True) for name in tiles]
        for completed, job in enumerate(as_completed(jobs), 1):
            try:
                total += job.result()
            except RuntimeError as error:
                failures.append(str(error))
                print(error, flush=True)
            if completed % 50 == 0:
                print(f"{completed}/{len(tiles)} finished, {total:,} bytes stored", flush=True)
    print(f"Verified {len(tiles) - len(failures)}/{len(tiles)} files, {total:,} bytes", flush=True)
    return bool(failures)


if __name__ == "__main__":
    raise SystemExit(main())
