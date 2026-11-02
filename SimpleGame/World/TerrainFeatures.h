#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <vector>
#include "Terrain.h"

namespace world
{
constexpr std::int64_t kTerrainFeatureCellMeters = 32;
constexpr float kTerrainFeatureContourMeters = 24.0f;
constexpr std::uint32_t kTerrainFeatureVersion = 1;

struct TerrainFeaturePoint
{
    WorldPosition origin;
    float x = 0.0f, z = 0.0f, elevation = 0.0f; // Local offset, never a large-world float.
};
struct TerrainCliffEdge
{
    std::uint64_t id = 0;
    TerrainFeaturePoint a, b;
};
struct TerrainRampCandidate
{
    std::uint64_t id = 0;
    std::vector<TerrainFeaturePoint> path;
};
struct TerrainFeatures
{
    std::vector<TerrainCliffEdge> cliffs;
    std::vector<TerrainRampCandidate> ramps;
};
using TerrainFeatureSource = std::function<TerrainSample(WorldPosition)>;

// Camera-independent, fixed 32m triangulation. Bounds are half-open and at
// most 64x64 cells. Failure publishes nothing. Ramps describe existing gentle
// terrain beside steep terrain; this never carves or guarantees a global route.
inline bool TryExtractTerrainFeatures(const TerrainFeatureSource& source, WorldPosition minimum,
    WorldPosition maximum, std::uint64_t seed, std::uint32_t terrainVersion, TerrainFeatures& output)
{
    if (!source || minimum.x >= maximum.x || minimum.z >= maximum.z) return false;
    const auto first = GridAt(minimum, kTerrainFeatureCellMeters);
    const auto last = GridAt({ maximum.x - 1, maximum.z - 1 }, kTerrainFeatureCellMeters);
    if (last.x - first.x >= 64 || last.z - first.z >= 64) return false;
    std::map<std::pair<std::int64_t, std::int64_t>, TerrainSample> samples;
    const auto read = [&](WorldPosition p, TerrainSample& sample)
    {
        const auto key = std::make_pair(p.x, p.z);
        auto found = samples.find(key);
        if (found == samples.end()) found = samples.emplace(key, source(p)).first;
        sample = found->second;
        return std::isfinite(sample.elevationMeters) && std::fabs(sample.elevationMeters) < 1000000.0f;
    };
    TerrainFeatures result;
    const auto stable = [&](GridCoordinate cell, std::uint64_t domain)
    { return StableId(Mix64(seed ^ terrainVersion), SeedCategory::Terrain, cell, domain, kTerrainFeatureVersion); };
    for (auto z = first.z; z <= last.z; ++z) for (auto x = first.x; x <= last.x; ++x)
    {
        WorldPosition p{ x * kTerrainFeatureCellMeters, z * kTerrainFeatureCellMeters };
        const int offsets[4][2] = { { 0, 0 }, { 32, 0 }, { 32, 32 }, { 0, 32 } };
        TerrainSample values[4];
        bool water = false;
        for (int i = 0; i < 4; ++i)
        {
            WorldPosition point;
            if (!TryMove(p, offsets[i][0], offsets[i][1], point) || !read(point, values[i])) return false;
            water |= values[i].ocean || values[i].river;
        }
        if (water) continue;
        const int triangles[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
        for (int t = 0; t < 2; ++t)
        {
            const float dx = t == 0 ? values[1].elevationMeters - values[0].elevationMeters
                : values[2].elevationMeters - values[3].elevationMeters;
            const float dz = t == 0 ? values[2].elevationMeters - values[1].elevationMeters
                : values[3].elevationMeters - values[0].elevationMeters;
            if (std::hypot(dx, dz) / kTerrainFeatureCellMeters < 0.65f) continue;
            const auto& tri = triangles[t];
            const float low = (std::min)({ values[tri[0]].elevationMeters, values[tri[1]].elevationMeters, values[tri[2]].elevationMeters });
            const float high = (std::max)({ values[tri[0]].elevationMeters, values[tri[1]].elevationMeters, values[tri[2]].elevationMeters });
            const auto firstLevel = static_cast<int>(std::floor(low / kTerrainFeatureContourMeters)) + 1;
            const auto lastLevel = static_cast<int>(std::floor(high / kTerrainFeatureContourMeters));
            if (lastLevel - firstLevel >= 64) return false;
            for (int band = firstLevel; band <= lastLevel; ++band)
            {
                const float level = band * kTerrainFeatureContourMeters;
                std::vector<TerrainFeaturePoint> hits;
                for (int edge = 0; edge < 3; ++edge)
                {
                    const int a = tri[edge], b = tri[(edge + 1) % 3];
                    const float ha = values[a].elevationMeters, hb = values[b].elevationMeters;
                    if ((ha < level) == (hb < level)) continue;
                    const float ratio = (level - ha) / (hb - ha);
                    hits.push_back({ p, offsets[a][0] + ratio * (offsets[b][0] - offsets[a][0]),
                        offsets[a][1] + ratio * (offsets[b][1] - offsets[a][1]), level });
                }
                if (hits.size() != 2 || std::hypot(hits[0].x - hits[1].x, hits[0].z - hits[1].z) < 0.001f) continue;
                result.cliffs.push_back({ stable({ x, z }, Mix64(static_cast<std::uint64_t>(band)) ^ (70 + t)), hits[0], hits[1] });
            }
        }
        // World-aligned 128m candidate anchors are independent of query size.
        if (FloorMod(x, 4) != 0 || FloorMod(z, 4) != 0) continue;
        TerrainSample axis[4];
        const int probes[4][2] = { { -16, 0 }, { 16, 0 }, { 0, -16 }, { 0, 16 } };
        for (int i = 0; i < 4; ++i)
        {
            WorldPosition point;
            if (!TryMove(p, probes[i][0], probes[i][1], point) || !read(point, axis[i])) return false;
        }
        const float gx = axis[1].elevationMeters - axis[0].elevationMeters;
        const float gz = axis[3].elevationMeters - axis[2].elevationMeters;
        if (std::hypot(gx, gz) < 0.001f) continue;
        const bool alongX = std::fabs(gx) >= std::fabs(gz);
        const int sign = (alongX ? gx : gz) >= 0.0f ? 1 : -1;
        TerrainRampCandidate ramp;
        ramp.id = stable({ x, z }, 80);
        bool gentle = true;
        float previous = 0.0f;
        for (int step = -3; step <= 3; ++step)
        {
            const int ox = alongX ? step * 16 * sign : 0, oz = alongX ? 0 : step * 16 * sign;
            WorldPosition point;
            TerrainSample value;
            if (!TryMove(p, ox, oz, point) || !read(point, value)) return false;
            gentle &= !value.ocean && !value.river;
            if (step > -3) gentle &= value.elevationMeters >= previous - 0.001f
                && value.elevationMeters - previous <= 4.0f;
            previous = value.elevationMeters;
            ramp.path.push_back({ p, static_cast<float>(ox), static_cast<float>(oz), value.elevationMeters });
        }
        if (!gentle || ramp.path.back().elevation - ramp.path.front().elevation < 4.0f
            || std::floor(ramp.path.back().elevation / kTerrainFeatureContourMeters)
                == std::floor(ramp.path.front().elevation / kTerrainFeatureContourMeters)) continue;
        bool nearbyCliff = false;
        for (const auto& probe : probes)
        {
            WorldPosition a, b;
            TerrainSample va, vb;
            if (!TryMove(p, probe[0] * 4, probe[1] * 4, a)
                || !TryMove(a, alongX ? 16 : 0, alongX ? 0 : 16, b) || !read(a, va) || !read(b, vb)) return false;
            nearbyCliff |= !va.ocean && !va.river && !vb.ocean && !vb.river
                && std::fabs(vb.elevationMeters - va.elevationMeters) / 16.0f >= 0.65f;
        }
        if (nearbyCliff) result.ramps.push_back(std::move(ramp));
    }
    const auto byId = [](const auto& a, const auto& b) { return a.id < b.id; };
    std::sort(result.cliffs.begin(), result.cliffs.end(), byId);
    std::sort(result.ramps.begin(), result.ramps.end(), byId);
    output = std::move(result);
    return true;
}
}
