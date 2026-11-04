#pragma once
#include <array>
#include <algorithm>
#include <initializer_list>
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
        float valleyRise = 0;
        if (height > 5 && fields.peaksAndValleys < -0.1f)
            for (const auto direction : { WorldPosition{ -1024, 0 }, WorldPosition{ 1024, 0 },
                WorldPosition{ 0, -1024 }, WorldPosition{ 0, 1024 } })
            {
                const WorldPosition neighbour = { p.x + direction.x, p.z + direction.z };
                valleyRise = (std::max)(valleyRise, terrain.ElevationAt(neighbour) - terrain.WaterLevel() - height);
            }
        const bool continental = terrain.Version() >= kContinentalTerrainVersion;
        const bool eligible[] = { height > 5 && (continental ? fields.mountainZone < 0.01f : fields.erosion > 0.7f),
            height > 180 && (!continental || fields.mountainZone > 0.2f),
            height > 5 && fields.peaksAndValleys < -0.1f && valleyRise > 40, std::fabs(height) < 30, height < -40 };
        const float scores[] = { fields.erosion, height, valleyRise, -std::fabs(height), -height };
        for (std::size_t i = 0; i < result.size(); ++i)
            if (eligible[i] && scores[i] > result[i].score) result[i] = { p, true, scores[i] };
    }
    return result;
}
}
