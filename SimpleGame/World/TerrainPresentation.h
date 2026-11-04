#pragma once

#include <array>
#include <cmath>
#include "Environment.h"

namespace world
{
// Presentation contract, separate from continuous terrain/environment generation.
constexpr std::int64_t kTerraceCellMeters = 16;
constexpr float kTerraceRiseMeters = 4.0f;
inline WorldPosition TerraceCellCenter(WorldPosition position)
{
    WorldPosition center = position;
    TryMove(position, kTerraceCellMeters / 2 - FloorMod(position.x, kTerraceCellMeters),
        kTerraceCellMeters / 2 - FloorMod(position.z, kTerraceCellMeters), center);
    return center;
}
inline float TerraceHeight(float height, float seaLevel = 0)
{
    return seaLevel + std::floor((height - seaLevel) / kTerraceRiseMeters) * kTerraceRiseMeters;
}
inline float PresentedGroundHeight(const EnvironmentGenerator& terrain, WorldPosition position)
{
    return TerraceHeight(terrain.HeightAt(TerraceCellCenter(position)), terrain.Parameters().seaLevel);
}
inline EnvironmentSample PresentedGroundSample(const EnvironmentGenerator& terrain, WorldPosition position)
{
    auto sample = terrain.Sample(TerraceCellCenter(position));
    sample.height = TerraceHeight(sample.height, terrain.Parameters().seaLevel);
    const float wet = (std::max)(0.0f, (std::min)(1.0f, (sample.waterHeight - sample.height) / 0.6f));
    sample.waterCoverage = wet * wet * (3 - 2 * wet);
    return sample;
}
struct TerraceVertex { float x, z, height; };
inline std::array<TerraceVertex, 4> TerraceWall(float x0, float z0, float x1, float z1,
    float lower, float upper)
{
    return { TerraceVertex{ x0, z0, lower }, { x1, z1, lower }, { x1, z1, upper }, { x0, z0, upper } };
}
inline float TerrainViewDepth(float x, float z, float height) { return x + z - height; }
}
