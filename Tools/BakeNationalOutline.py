"""Bake a simplified atlas outline from Natural Earth's 1:50m countries GeoJSON."""

import argparse
import json
import math
from pathlib import Path


def signed_area(ring):
    return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(ring, ring[1:])) / 2


def simplify(path, tolerance):
    a, b = path[0], path[-1]
    dx, dy = b[0] - a[0], b[1] - a[1]
    length = dx * dx + dy * dy

    def distance(point):
        x, y = point[0] - a[0], point[1] - a[1]
        t = max(0, min(1, (x * dx + y * dy) / length)) if length else 0
        return math.hypot(x - t * dx, y - t * dy)

    distances = [(distance(p), i) for i, p in enumerate(path[1:-1], start=1)]
    deviation, split = max(distances, default=(0, 0))
    if deviation <= tolerance:
        return [a, b]
    return simplify(path[:split + 1], tolerance)[:-1] + simplify(path[split:], tolerance)


def bake(source, output):
    features = json.loads(source.read_text(encoding="utf-8"))["features"]
    geometry = next(item["geometry"] for item in features if item["properties"]["ADM0_A3"] == "CHN")
    polygons = geometry["coordinates"] if geometry["type"] == "MultiPolygon" else [geometry["coordinates"]]
    exterior = sorted((polygon[0] for polygon in polygons), key=lambda ring: abs(signed_area(ring)), reverse=True)
    lines = ["// Natural Earth 1:50m admin-0 countries v5.1.2, public domain.",
             "// Atlas reference outline. Regenerate with Tools/BakeNationalOutline.py."]
    for name, ring in zip(("mainlandOutline", "hainanOutline"), exterior[:2]):
        points = simplify(ring, 0.115)
        lines.append(f"inline constexpr AtlasGeoPoint {name}[]{{")
        for i in range(0, len(points), 4):
            lines.append("    " + ", ".join(f"{{{lon:.3f},{lat:.3f}}}" for lon, lat in points[i:i + 4]) + ",")
        lines.append("};")
    output.write_text("\n".join(lines) + "\n", encoding="utf-8")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("source", type=Path)
    cli.add_argument("output", type=Path)
    args = cli.parse_args()
    bake(args.source, args.output)
