#pragma once
#include <algorithm>
#include <cmath>
#include "ViewProjection.h"

namespace world
{
inline float TerrainHeight(float elevation, float reference) { return elevation - reference; }
inline float TerrainQuadHeight(float a, float b, float c, float d, float u, float v)
{
    return u >= v ? a + u * (b - a) + v * (c - b)
        : a + v * (d - a) + u * (c - d);
}
inline float TerrainLight(float dx, float dz)
{
    const float diffuse = (0.5f * dx + 0.4f * dz + 0.7681146f) / std::sqrt(dx * dx + dz * dz + 1.0f);
    return 0.38f + 0.62f * (std::max)(0.0f, diffuse);
}
inline bool TerrainQuadVisible(const ScreenPoint (&points)[4], float viewport)
{
    float xmin = points[0].x, xmax = xmin, ymin = points[0].y, ymax = ymin;
    for (const auto& point : points)
    {
        xmin = (std::min)(xmin, point.x); xmax = (std::max)(xmax, point.x);
        ymin = (std::min)(ymin, point.y); ymax = (std::max)(ymax, point.y);
    }
    return xmax >= -viewport / 2 && xmin <= viewport / 2 && ymax >= -viewport / 2 && ymin <= viewport / 2;
}
inline float TerrainDepth(float x, float z, float height, float range) { return (x + z - height) / range; }
}
