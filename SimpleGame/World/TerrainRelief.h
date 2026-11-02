#pragma once
#include <cmath>

namespace world
{
// A camera reference translates the surface without changing its shape or scale.
constexpr float kTerrainHeightScale = 1.0f;
inline float TerrainReliefHeight(float elevation, float reference)
{ return (elevation - reference) * kTerrainHeightScale; }

inline int TerrainReliefRadius(float viewportMeters, float maximumDisplacement, float tileMeters)
{ return static_cast<int>(std::ceil((viewportMeters * 0.8f + maximumDisplacement) / tileMeters)) + 3; }

inline float TerrainReliefDepthRange(int radius, float tileMeters, float maximumDisplacement)
{ return 4.0f * (radius + 1) * tileMeters + maximumDisplacement + 1.0f; }
inline float TerrainSlopeLight(float dx, float dz)
{
    const float light = (0.5f * dx + 0.4f * dz + 0.7681146f) / std::sqrt(dx * dx + dz * dz + 1.0f);
    return 0.45f + 0.55f * (light > 0.0f ? light : 0.0f);
}

// Orthogonal to the fixed screen axes: larger values are farther away.
inline float TerrainProjectionDepth(float x, float z, float displayedHeight, float range)
{ return (x + z - displayedHeight) / range; }
}
