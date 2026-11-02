#pragma once
#include <cmath>

namespace world
{
// Visual-only compression bounds both height displacement and sampling padding.
constexpr float kTerrainReliefLimit = 180.0f;
constexpr float kTerrainTerraceMeters = 24.0f;
constexpr float kTerrainTerraceSlope = 0.3f;
constexpr int kTerrainRampSpacing = 512;
constexpr float kTerrainRampCenter = 256.0f;
constexpr float kTerrainRampHalfWidth = 24.0f;
constexpr float kTerrainRampTransition = 32.0f;

// World-aligned crossed corridors fade terraces into the original slope.
// These are visual ramp candidates, not navigation or walkability guarantees.
inline float TerrainTerraceBlend(float phaseX, float phaseZ)
{
    const float dx = std::fabs(phaseX - kTerrainRampCenter), dz = std::fabs(phaseZ - kTerrainRampCenter);
    const float distance = dx < dz ? dx : dz;
    float t = (distance - kTerrainRampHalfWidth) / kTerrainRampTransition;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

// One band per tile: vertices on the same band still match exactly, while
// adjacent bands have a deliberate gap filled by a cliff side, not a crack.
inline float TerrainTerraceHeight(float elevation, float centerElevation, bool water)
{
    if (water) return elevation;
    const float band = std::floor(centerElevation / kTerrainTerraceMeters) * kTerrainTerraceMeters;
    return band + kTerrainTerraceSlope * (elevation - band);
}

struct TerrainCliffSpan
{
    bool visible = false;
    float start = 0.0f, end = 1.0f;
};

// Clip a shared edge to the part where this tile is higher. This also handles
// shoreline/ramp edges that cross instead of emitting an inverted wall.
inline TerrainCliffSpan TerrainVisibleCliff(float upperA, float upperB, float lowerA, float lowerB)
{
    const float a = upperA - lowerA, b = upperB - lowerB;
    if (a <= 0.0f && b <= 0.0f) return {};
    TerrainCliffSpan result;
    result.visible = true;
    if (a < 0.0f) result.start = a / (a - b);
    if (b < 0.0f) result.end = a / (a - b);
    return result;
}
inline float TerrainReliefHeight(float elevation, float reference)
{ return kTerrainReliefLimit * std::tanh((elevation - reference) / kTerrainReliefLimit); }
inline float TerrainSlopeLight(float dx, float dz)
{
    const float light = (0.5f * dx + 0.4f * dz + 0.7681146f) / std::sqrt(dx * dx + dz * dz + 1.0f);
    return 0.45f + 0.55f * (light > 0.0f ? light : 0.0f);
}
}
