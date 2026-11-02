#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include "../SimpleGame/World/TerrainFeatures.h"

namespace
{
int failures = 0;
void Check(bool value, const char* message)
{ if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }
}

int main()
{
    world::TerrainFeatures flat, steep, larger;
    const auto flatSource = [](world::WorldPosition) { return world::TerrainSample{}; };
    const auto steepSource = [](world::WorldPosition p)
    { world::TerrainSample s; s.elevationMeters = 0.9f * static_cast<float>(p.x); return s; };
    Check(world::TryExtractTerrainFeatures(flatSource, { -64, -64 }, { 64, 64 }, 100, 2, flat)
        && flat.cliffs.empty() && flat.ramps.empty(), "flat land creates no false cliff or ramp");
    Check(world::TryExtractTerrainFeatures(steepSource, { -64, -64 }, { 64, 64 }, 100, 2, steep)
        && !steep.cliffs.empty() && steep.ramps.empty(), "steep plane creates contours but no gentle route");
    Check(world::TryExtractTerrainFeatures(steepSource, { -128, -128 }, { 128, 128 }, 100, 2, larger),
        "larger window generates the same canonical features");
    std::set<std::uint64_t> ids;
    for (const auto& edge : steep.cliffs)
    {
        Check(ids.insert(edge.id).second && edge.id != 0, "cliff IDs are unique and nonzero");
        Check(edge.a.elevation == edge.b.elevation && std::fmod(edge.a.elevation, 24.0f) == 0.0f,
            "cliff endpoints lie on a fixed world elevation contour");
        Check(std::fabs(edge.a.elevation - 0.9f * (edge.a.origin.x + edge.a.x)) < 0.0001f,
            "interpolated contour endpoint matches the source height");
        const auto found = std::find_if(larger.cliffs.begin(), larger.cliffs.end(),
            [&](const auto& candidate) { return candidate.id == edge.id; });
        Check(found != larger.cliffs.end() && found->a.x == edge.a.x && found->a.z == edge.a.z
            && found->a.origin.x == edge.a.origin.x && found->a.origin.z == edge.a.origin.z,
            "overlapping queries cannot relocate a cliff");
    }
    const auto rampSource = [](world::WorldPosition p)
    {
        world::TerrainSample s;
        s.elevationMeters = 20.0f + 0.1f * static_cast<float>(p.x)
            + (p.x > 64 ? static_cast<float>(p.x - 64) : 0.0f);
        return s;
    };
    world::TerrainFeatures ramp;
    Check(world::TryExtractTerrainFeatures(rampSource, { 0, 0 }, { 32, 32 }, 100, 2, ramp)
        && ramp.ramps.size() == 1 && ramp.ramps.front().path.size() == 7,
        "existing gentle ascent beside a scarp is a local ramp candidate");
    if (!ramp.ramps.empty())
        for (std::size_t i = 1; i < ramp.ramps.front().path.size(); ++i)
        {
            const auto& path = ramp.ramps.front().path;
            Check(path[i].elevation >= path[i - 1].elevation && path[i].elevation - path[i - 1].elevation <= 4.0f,
                "candidate slope is checked at every 16m interval");
        }
    world::TerrainFeatures water;
    const auto wetSource = [&](world::WorldPosition p) { auto s = steepSource(p); s.river = true; return s; };
    Check(world::TryExtractTerrainFeatures(wetSource, { -64, -64 }, { 64, 64 }, 100, 2, water)
        && water.cliffs.empty() && water.ramps.empty(), "water does not become a land cliff or ramp");
    world::TerrainFeatures sentinel;
    sentinel.ramps.push_back({ 123, {} });
    const auto badSource = [](world::WorldPosition)
    { world::TerrainSample s; s.elevationMeters = std::numeric_limits<float>::quiet_NaN(); return s; };
    Check(!world::TryExtractTerrainFeatures(badSource, { 0, 0 }, { 32, 32 }, 100, 2, sentinel)
        && sentinel.ramps.front().id == 123, "failed samples do not publish partial features");
    Check(!world::TryExtractTerrainFeatures(flatSource, { 0, 0 }, { 4096, 4096 }, 100, 2, sentinel)
        && sentinel.ramps.front().id == 123, "oversized queries are bounded and atomic");
    const world::TerrainGenerator terrain;
    world::TerrainFeatures real;
    Check(world::TryExtractTerrainFeatures([&](world::WorldPosition p) { return terrain.SampleShowcase(p); },
        { 3328, -256 }, { 3840, 256 }, terrain.Seed(), terrain.Version(), real), "profile showcase supports canonical feature extraction");
    std::cout << "Showcase feature counts: cliffs " << real.cliffs.size() << ", ramps " << real.ramps.size() << '\n';
    if (!failures) std::cout << "Terrain feature tests passed.\n";
    return failures ? 1 : 0;
}
