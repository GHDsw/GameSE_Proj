#include <cmath>
#include <iostream>
#include <limits>
#include <vector>
#include <stdexcept>
#include "../SimpleGame/World/Environment.h"
#include "../SimpleGame/World/EnvironmentInspection.h"

namespace
{
int failures = 0;
void Check(bool condition, const char* message)
{ if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }
bool Unit(float value) { return std::isfinite(value) && value >= 0 && value <= 1; }
void TestInspection()
{
    world::GroundProfile profile;
    Check(world::AssessSite(profile).Suitable(), "dry flat footprint is a candidate");
    profile.maximumSlope = 0.2f;
    Check(world::AssessSite(profile).slopeLimited && !world::AssessSite(profile).Suitable(), "slope constraint is reported");
    profile = {}; profile.maximumHeight = 4;
    Check(world::AssessSite(profile).reliefLimited, "footprint height difference is checked independently of point slope");
    profile = {}; profile.waterFraction = 1;
    Check(world::AssessSite(profile).waterLimited && world::AssessSite(profile).valid, "fully wet footprint is valid data but unsuitable");
    profile.maximumHeight = std::numeric_limits<float>::quiet_NaN();
    Check(!world::AssessSite(profile).valid, "invalid terrain is not a building candidate");
    world::EnvironmentSample sample;
    sample.slope = 0.12f;
    const float dry = world::PointSuitability(sample);
    sample.waterCoverage = 0.5f;
    Check(world::PointSuitability(sample) < dry, "point hint responds continuously to water");
    sample.waterCoverage = 1;
    Check(world::PointSuitability(sample) == 0, "submerged point is excluded");
    const auto cancel = std::make_shared<std::atomic_bool>(true);
    const auto canceled = world::SurveyEnvironment(42, {}, false, cancel);
    Check(canceled.canceled && canceled.samples == 0 && canceled.stops.empty(), "canceled survey does not publish invented stops");
    const auto running = std::make_shared<std::atomic_bool>(false);
    const auto footprint = world::SurveyEnvironment(42, {}, true, running);
    Check(footprint.profileOnly && footprint.profileValid && footprint.samples == 0 && footprint.stops.empty(),
        "footprint-only inspection does not launch a regional survey");
}
bool Same(const world::EnvironmentSample& a, const world::EnvironmentSample& b)
{
    return a.height == b.height && a.waterHeight == b.waterHeight && a.slope == b.slope
        && a.temperature == b.temperature && a.rainfall == b.rainfall && a.moisture == b.moisture
        && a.rock == b.rock && a.soil == b.soil && a.grass == b.grass && a.shrubs == b.shrubs
        && a.waterCoverage == b.waterCoverage && a.riverInfluence == b.riverInfluence;
}
void TestDeterminismAndEnvironment()
{
    for (const auto seed : { world::kWorldSeed, std::uint64_t{42}, std::uint64_t{987654321} })
    {
        const world::EnvironmentGenerator first(seed), second(seed);
        std::vector<world::WorldPosition> positions;
        std::vector<world::EnvironmentSample> samples;
        for (int z = -4; z <= 4; ++z) for (int x = -4; x <= 4; ++x)
        {
            const world::WorldPosition point{ x * 513LL - 1, z * 509LL + 1 };
            const auto sample = first.Sample(point);
            positions.push_back(point); samples.push_back(sample);
            Check(std::isfinite(sample.height) && std::isfinite(sample.waterHeight)
                && std::isfinite(sample.slope) && sample.slope >= 0, "height and slope stay finite");
            Check(Unit(sample.temperature) && Unit(sample.rainfall) && Unit(sample.moisture)
                && Unit(sample.rock) && Unit(sample.soil) && Unit(sample.grass)
                && Unit(sample.shrubs) && Unit(sample.waterCoverage) && Unit(sample.riverInfluence),
                "environment weights stay bounded");
            Check(std::fabs(sample.rock + sample.soil + sample.grass - 1) < 0.00001f,
                "surface materials form a normalized blend");
            Check(sample.waterCoverage < 0.01f || sample.waterHeight > sample.height,
                "visible water lies above the local bed");
            Check(sample.shrubs <= (1 - sample.waterCoverage) + 0.00001f,
                "vegetation respects local water coverage");
            Check(sample.height == first.HeightAt(point), "render and gameplay query the same surface");
        }
        for (std::size_t i = positions.size(); i-- > 0;)
            Check(Same(samples[i], second.Sample(positions[i])), "generation order does not change seams or environment");
        first.ClearCache();
        Check(Same(samples.front(), first.Sample(positions.front())), "cache eviction does not change generated data");
        for (int z = -8; z <= 8; ++z) for (int x = -8; x <= 8; ++x)
        {
            world::DrainageNode node;
            Check(first.TryDrainageNode({ x, z }, node), "drainage node is globally addressable");
            if (node.drains)
            {
                world::DrainageNode next;
                Check(first.TryDrainageNode(node.downstream, next) && next.height < node.height,
                    "every drainage edge descends; cycles and uphill rivers are excluded");
                Check(first.Runoff(node.downstream, 4) >= first.Runoff(node.cell, 3),
                    "downstream accumulation includes the upstream bounded contribution");
            }
        }
    }
}
void TestControlsAndProfiles()
{
    world::EnvironmentParameters parameters;
    parameters.continentalRelief = parameters.hillRelief = parameters.detailRelief = 0;
    const world::EnvironmentGenerator flat(world::kWorldSeed, parameters);
    const auto sample = flat.Sample({ -1, 512 });
    Check(sample.height == parameters.baseHeight && sample.slope == 0 && sample.rock == 0,
        "flat control remains flat instead of inventing height-dependent environments");
    parameters.baseHeight = -2;
    const world::EnvironmentGenerator ocean(world::kWorldSeed, parameters);
    Check(ocean.Sample({ -1, 512 }).waterCoverage == 1 && ocean.Sample({ -1, 512 }).shrubs == 0,
        "submerged control has water and excludes shrubs");
    world::GroundProfile profile;
    Check(flat.TryProfile({ -1, -1 }, 32, 48, profile) && profile.minimumHeight == profile.maximumHeight
        && profile.maximumSlope == 0 && profile.waterFraction == 0, "building footprint query shares the same source");
    const auto before = profile;
    Check(!flat.TryProfile({}, -1, 32, profile) && profile.minimumHeight == before.minimumHeight,
        "invalid footprint preserves prior output");
    Check(!flat.TryProfile({ (std::numeric_limits<std::int64_t>::max)(), 0 }, 8, 8, profile),
        "overflowing footprint fails explicitly");
    const world::EnvironmentGenerator a(42), b(43);
    Check(a.BaseHeightAt({ 1023, -1025 }) != b.BaseHeightAt({ 1023, -1025 }), "seed changes the terrain");
    bool rejected = false;
    try { parameters.waterDepth = parameters.channelDepth; world::EnvironmentGenerator invalid(42, parameters); }
    catch (const std::invalid_argument&) { rejected = true; }
    Check(rejected, "invalid channel geometry is rejected");
}
void TestDirectionAndBoundaries()
{
    const world::EnvironmentGenerator distant;
    for (const auto position : { world::WorldPosition{ 9000000000000LL, -9000000000000LL },
        world::WorldPosition{ (std::numeric_limits<std::int64_t>::min)(), 0 },
        world::WorldPosition{ (std::numeric_limits<std::int64_t>::max)(), -1 } })
        Check(std::isfinite(distant.HeightAt(position)), "large and extreme coordinates do not overflow terrain queries");
    double xEnergy = 0, zEnergy = 0;
    for (const std::uint64_t seed : { 42ULL, 987654321ULL, 92341ULL })
    {
        const world::EnvironmentGenerator generator(seed);
        for (int z = -32; z <= 32; ++z) for (int x = -32; x <= 32; ++x)
        {
            const world::WorldPosition point{ x * 2048LL + 233, z * 2048LL + 547 };
            const double dx = generator.BaseHeightAt({ point.x + 16, point.z }) - generator.BaseHeightAt({ point.x - 16, point.z });
            const double dz = generator.BaseHeightAt({ point.x, point.z + 16 }) - generator.BaseHeightAt({ point.x, point.z - 16 });
            xEnergy += dx * dx; zEnergy += dz * dz;
        }
        for (const std::int64_t boundary : { -32768, -512, 0, 512, 32768 })
        {
            const float left = generator.BaseHeightAt({ boundary - 1, 233 });
            const float center = generator.BaseHeightAt({ boundary, 233 });
            const float right = generator.BaseHeightAt({ boundary + 1, 233 });
            Check(std::fabs(right - left) < 3 && std::fabs(center - (left + right) * 0.5f) < 0.5f,
                "base terrain does not jump at global noise and chunk boundaries");
        }
    }
    const double ratio = xEnergy / zEnergy;
    std::cout << "Base terrain directional energy X/Z: " << ratio << '\n';
    Check(ratio > 0.4 && ratio < 2.5, "broad multi-seed sample has no former fixed eight-to-one stretch");
}
}
int main()
{
    TestInspection(); TestDeterminismAndEnvironment(); TestControlsAndProfiles(); TestDirectionAndBoundaries();
    if (failures == 0) std::cout << "Environment tests passed.\n";
    return failures != 0;
}
