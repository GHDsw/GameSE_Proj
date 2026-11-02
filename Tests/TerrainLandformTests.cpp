#include <algorithm>
#include <cmath>
#include <future>
#include <iostream>
#include <limits>
#include "../SimpleGame/World/Terrain.h"

namespace
{
int failures = 0;
void Check(bool value, const char* message)
{ if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }
}

int main()
{
    world::TerrainGenerator terrain;
    const world::TerrainGenerator legacy(world::kWorldSeed, 1);
    Check(terrain.Version() == 2 && legacy.Version() == 1, "terrain revision is independent of other generator versions");
    Check(terrain.Sample({ 0, 0 }).elevationMeters != legacy.Sample({ 0, 0 }).elevationMeters,
        "new landforms intentionally change the world rather than just its renderer");
    float ranges[world::kLandformCount]{};
    for (std::size_t type = 0; type < world::kLandformCount; ++type)
    {
        float minimum = 10000.0f, maximum = -10000.0f;
        for (int i = -100; i <= 100; ++i)
        {
            const float h = world::EvaluateLandformHeight(static_cast<world::LandformType>(type), i / 100.0f, 0.0f);
            Check(std::isfinite(h), "all profile heights are finite");
            minimum = (std::min)(minimum, h); maximum = (std::max)(maximum, h);
        }
        ranges[type] = maximum - minimum;
    }
    Check(ranges[0] <= 6.01f && ranges[1] > 60.0f && ranges[2] > 150.0f && ranges[3] > 90.0f && ranges[4] > 75.0f,
        "identical shape inputs yield distinct profile relief ranges");
    Check(world::EvaluateLandformHeight(world::LandformType::Plateau, 0.5f, 0.0f)
        == world::EvaluateLandformHeight(world::LandformType::Plateau, 1.0f, 0.0f), "plateau has a flat upper shelf");
    Check(world::EvaluateLandformHeight(world::LandformType::Basin, 0.0f, 0.0f)
        < world::EvaluateLandformHeight(world::LandformType::Basin, 1.0f, 0.0f), "basin center lies below its rim");
    for (int z = -3; z <= 3; ++z) for (int x = -3; x <= 3; ++x)
    {
        const world::WorldPosition p = { x * 8192 - 1, z * 8192 + 31 };
        const auto a = terrain.Sample(p), repeated = terrain.Sample(p);
        Check(std::fabs(a.elevationMeters) < terrain.ElevationMagnitudeBound()
            && std::fabs(legacy.Sample(p).elevationMeters) < legacy.ElevationMagnitudeBound(),
            "render visibility envelope covers current and legacy heights");
        float sum = 0.0f;
        for (const auto weight : a.landformWeights)
        { Check(weight >= 0.0f && weight <= 1.0f, "world profile weights stay normalized"); sum += weight; }
        Check(std::fabs(sum - 1.0f) < 0.00001f, "all world cells have complete profile coverage");
        Check(a.elevationMeters == repeated.elevationMeters && a.landformWeights == repeated.landformWeights,
            "world sampling is deterministic regardless of a render grid");
        const auto otherSide = terrain.Sample({ p.x + 2, p.z });
        Check(std::fabs(otherSide.elevationMeters - a.elevationMeters) < 12.0f,
            "profile-region boundaries do not produce arbitrary height steps");
        world::TerrainSurfaceInfo info;
        Check(terrain.TryInspectSurface(p, info) && info.elevationMeters == a.elevationMeters
            && info.maximumSlope >= 0.0f && std::isfinite(info.maximumSlope), "surface probes use the same authoritative world height");
        Check(info.cliff == (info.maximumSlope >= 0.65f)
            && (!info.traversableCandidate || (!a.ocean && !a.river && info.maximumSlope <= 0.25f)),
            "cliff and traversal candidates follow fixed world-space rules");
    }
    for (int type = 0; type < static_cast<int>(world::kLandformCount); ++type)
    {
        const auto center = terrain.SampleShowcase({ 512 + type * 1024, 0 });
        Check(std::fabs(center.elevationMeters) < terrain.ElevationMagnitudeBound(true),
            "comparison heights fit their visibility envelope");
        Check(center.landform == static_cast<world::LandformType>(type) && !center.ocean && !center.river,
            "controlled comparison centers select the requested profile without world water masks");
        const auto left = terrain.SampleShowcase({ type * 1024 - 1, 79 });
        const auto right = terrain.SampleShowcase({ type * 1024, 79 });
        Check(std::fabs(left.elevationMeters - right.elevationMeters) < 4.0f,
            "comparison columns join smoothly, including negative coordinates");
    }
    const auto before = terrain.Sample({ 600, 200 });
    terrain.SampleShowcase({ 600, 200 });
    Check(terrain.Sample({ 600, 200 }).elevationMeters == before.elevationMeters,
        "comparison sampling cannot mutate the real world");
    world::TerrainSurfaceInfo sentinel;
    sentinel.elevationMeters = 1234.0f;
    Check(!terrain.TryInspectSurface({ (std::numeric_limits<std::int64_t>::max)(), 0 }, sentinel)
        && sentinel.elevationMeters == 1234.0f, "overflowing surface probes fail without publishing partial data");
    auto task = std::async(std::launch::async, [&terrain] { return terrain.Sample({ -12345, 67890 }).elevationMeters; });
    Check(task.get() == terrain.Sample({ -12345, 67890 }).elevationMeters, "profile sampling is thread-independent");
    if (!failures) std::cout << "Terrain landform tests passed.\n";
    return failures ? 1 : 0;
}
