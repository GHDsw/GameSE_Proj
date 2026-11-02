#pragma once
#include <array>
#include <cmath>
#include <limits>
#include "Terrain.h"

namespace world
{
enum class TerrainLandmarkKind { Plain, Mountain, Valley, Coast, Ocean };
struct TerrainLandmark
{
    WorldPosition position{};
    bool found = false;
    float score = -(std::numeric_limits<float>::max)();
};

// Bounded startup/debug survey of actual world samples, never a synthetic map.
inline std::array<TerrainLandmark, 5> SurveyTerrain(const TerrainGenerator& terrain)
{
    std::array<TerrainLandmark, 5> result{};
    for (int z = -16; z <= 16; ++z) for (int x = -16; x <= 16; ++x)
    {
        const WorldPosition p = { x * 16384LL + 233, z * 16384LL + 547 };
        const auto fields = terrain.SampleShapeFields(p);
        const float height = terrain.ElevationAt(p) - terrain.WaterLevel();
        const bool eligible[] = { height > 5 && fields.erosion > 0.7f, height > 180,
            height > 5 && fields.peaksAndValleys < -0.25f, std::fabs(height) < 30, height < -40 };
        const float scores[] = { fields.erosion, height, -fields.peaksAndValleys, -std::fabs(height), -height };
        for (std::size_t i = 0; i < result.size(); ++i)
            if (eligible[i] && scores[i] > result[i].score) result[i] = { p, true, scores[i] };
    }
    return result;
}
}
