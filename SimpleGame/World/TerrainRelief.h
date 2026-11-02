#pragma once
#include <cmath>

namespace world
{
// Visual-only compression bounds both height displacement and sampling padding.
constexpr float kTerrainReliefLimit = 180.0f;
inline float TerrainReliefHeight(float elevation, float reference)
{ return kTerrainReliefLimit * std::tanh((elevation - reference) / kTerrainReliefLimit); }
inline float TerrainSlopeLight(float dx, float dz)
{
    const float light = (0.5f * dx + 0.4f * dz + 0.7681146f) / std::sqrt(dx * dx + dz * dz + 1.0f);
    return 0.45f + 0.55f * (light > 0.0f ? light : 0.0f);
}

// Orthogonal to the fixed screen axes: larger values are farther away.
inline float TerrainProjectionDepth(float x, float z, float displayedHeight, float range)
{ return (x + z - displayedHeight) / range; }
}
