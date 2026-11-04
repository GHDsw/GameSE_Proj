#pragma once

#include <cstdint>
#include <map>
#include <tuple>
#include "WorldSeed.h"

namespace world
{
constexpr std::uint32_t kEnvironmentVersion = 1;

struct EnvironmentParameters
{
    std::int64_t continentalScale = 32768;
    std::int64_t reliefScale = 2048;
    std::int64_t drainageSpacing = 512;
    float baseHeight = 65.0f;
    float continentalRelief = 240.0f;
    float hillRelief = 95.0f;
    float detailRelief = 3.0f;
    float seaLevel = 0.0f;
    float channelDepth = 6.0f;
    float waterDepth = 2.0f;
    float channelRunoff = 2.3f;
    int runoffDepth = 4;
};
struct EnvironmentSample
{
    float height = 0, waterHeight = 0, slope = 0;
    float temperature = 0, rainfall = 0, moisture = 0;
    float rock = 0, soil = 0, grass = 0, shrubs = 0;
    float waterCoverage = 0, riverInfluence = 0;
};
struct GroundProfile
{
    float minimumHeight = 0, maximumHeight = 0, maximumSlope = 0;
    float waterFraction = 0;
};
struct DrainageNode
{
    GridCoordinate cell;
    WorldPosition position;
    float height = 0, rainfall = 0;
    GridCoordinate downstream;
    bool drains = false;
};

// No OpenGL or camera inputs. Caches only memoize global deterministic queries.
// Each asynchronous worker owns its own sampler; instances are not shared across threads.
class EnvironmentGenerator
{
public:
    explicit EnvironmentGenerator(std::uint64_t seed = kWorldSeed, EnvironmentParameters parameters = {});
    EnvironmentSample Sample(WorldPosition position) const;
    float HeightAt(WorldPosition position) const;
    float BaseHeightAt(WorldPosition position) const;
    bool TryProfile(WorldPosition center, std::int64_t halfWidth, std::int64_t halfDepth, GroundProfile& output) const;
    bool TryDrainageNode(GridCoordinate cell, DrainageNode& output) const;
    float Runoff(GridCoordinate cell, int depth) const;
    std::uint64_t Seed() const { return seed_; }
    const EnvironmentParameters& Parameters() const { return parameters_; }
    void ClearCache() const;

private:
    struct Surface { float height, waterHeight, influence, waterCoverage; };
    float Noise(WorldPosition position, std::int64_t scale, std::uint64_t domain) const;
    float RainfallAt(WorldPosition position) const;
    Surface SurfaceAt(WorldPosition position) const;
    bool TryNodeBase(GridCoordinate cell, DrainageNode& output) const;
    std::uint64_t seed_;
    EnvironmentParameters parameters_;
    mutable std::map<std::pair<std::int64_t, std::int64_t>, DrainageNode> nodes_;
    mutable std::map<std::tuple<std::int64_t, std::int64_t, int>, float> runoff_;
};
}
