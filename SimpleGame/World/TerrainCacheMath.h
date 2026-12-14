#pragma once
#include <cmath>
#include "GridView.h"
namespace world
{
inline float LocalDifference(std::int64_t a, std::int64_t b)
{
    const auto magnitude = a < b ? static_cast<std::uint64_t>(b) - static_cast<std::uint64_t>(a)
        : static_cast<std::uint64_t>(a) - static_cast<std::uint64_t>(b);
    return static_cast<float>(magnitude) * (a < b ? -1.0f : 1.0f);
}
inline bool TerrainWindowContains(WorldPosition center, std::int64_t extent,
    WorldPosition focus, std::int64_t requiredExtent)
{
    if (requiredExtent < 0 || extent < requiredExtent) return false;
    const auto margin = static_cast<std::uint64_t>(extent - requiredExtent);
    const auto distance = [](std::int64_t a, std::int64_t b)
    { return a < b ? static_cast<std::uint64_t>(b) - static_cast<std::uint64_t>(a)
        : static_cast<std::uint64_t>(a) - static_cast<std::uint64_t>(b); };
    return distance(center.x, focus.x) <= margin && distance(center.z, focus.z) <= margin;
}
struct TerrainViewTransform
{
    float scaleX, scaleY, offsetX, offsetY, depthScale, depthOffset;
    float materialOriginX = 0, materialOriginZ = 0;
};
inline TerrainViewTransform MakeTerrainViewTransform(WorldPosition anchor, const CameraView& camera,
    float cameraHeight, float depthRange)
{
    const float x = LocalDifference(anchor.x, camera.position.x) - camera.offset.x;
    const float z = LocalDifference(anchor.z, camera.position.z) - camera.offset.z;
    const auto offset = ProjectElevated(x, z, -cameraHeight, camera.pixelsPerMeter);
    return { camera.pixelsPerMeter * 2 / camera.width, camera.pixelsPerMeter * 2 / camera.height,
        offset.x * 2 / camera.width, offset.y * 2 / camera.height,
        1 / depthRange, 0.5f + (x + z + cameraHeight) / depthRange,
        static_cast<float>(anchor.x % 512), static_cast<float>(anchor.z % 512) };
}
}
