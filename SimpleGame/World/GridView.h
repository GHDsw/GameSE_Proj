#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include "WorldCoordinates.h"
#include "ViewProjection.h"

namespace world
{
struct CameraView
{
    WorldPosition position;
    GroundOffset offset;
    float pixelsPerMeter = 4.0f;
    int width = 800, height = 800;
    GroundOffset travelVelocity; // World meters per second.
};
struct GridViewBounds
{
    std::int64_t spacing = kChunkSize;
    int minimumX = 0, maximumX = 0, minimumZ = 0, maximumZ = 0;
};
inline bool IntersectsView(const ScreenPoint (&points)[4], const CameraView& camera)
{
    float left = points[0].x, right = left, bottom = points[0].y, top = bottom;
    for (const auto point : points)
    {
        left = (std::min)(left, point.x); right = (std::max)(right, point.x);
        bottom = (std::min)(bottom, point.y); top = (std::max)(top, point.y);
    }
    return right >= -camera.width * 0.5f && left <= camera.width * 0.5f
        && top >= -camera.height * 0.5f && bottom <= camera.height * 0.5f;
}
inline GridViewBounds VisibleGrid(const CameraView& camera)
{
    GridViewBounds bounds;
    // LOD changes only the diagnostic grid, never authoritative world coordinates.
    while (bounds.spacing < kMacroRegionSize && bounds.spacing * camera.pixelsPerMeter < 24.0f)
        bounds.spacing *= 2;
    const float offsetX = static_cast<float>(FloorMod(camera.position.x, bounds.spacing)) + camera.offset.x;
    const float offsetZ = static_cast<float>(FloorMod(camera.position.z, bounds.spacing)) + camera.offset.z;
    float minimumX = 0, maximumX = 0, minimumZ = 0, maximumZ = 0;
    bool first = true;
    for (const int y : { -1, 1 }) for (const int x : { -1, 1 })
    {
        const auto corner = UnprojectGround({ x * camera.width * 0.5f, y * camera.height * 0.5f }, camera.pixelsPerMeter);
        const float cx = corner.x + offsetX, cz = corner.z + offsetZ;
        if (first) { minimumX = maximumX = cx; minimumZ = maximumZ = cz; first = false; }
        minimumX = (std::min)(minimumX, cx); maximumX = (std::max)(maximumX, cx);
        minimumZ = (std::min)(minimumZ, cz); maximumZ = (std::max)(maximumZ, cz);
    }
    bounds.minimumX = static_cast<int>(std::floor(minimumX / bounds.spacing));
    bounds.maximumX = static_cast<int>(std::floor(maximumX / bounds.spacing));
    bounds.minimumZ = static_cast<int>(std::floor(minimumZ / bounds.spacing));
    bounds.maximumZ = static_cast<int>(std::floor(maximumZ / bounds.spacing));
    return bounds;
}
}
