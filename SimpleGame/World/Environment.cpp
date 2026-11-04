#include "Environment.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace world
{
namespace
{
float Clamp(float value) { return (std::max)(0.0f, (std::min)(1.0f, value)); }
float Smooth(float value) { value = Clamp(value); return value * value * (3 - 2 * value); }
float Fade(float value) { return value * value * value * (value * (value * 6 - 15) + 10); }
float Lerp(float a, float b, float t) { return a + (b - a) * t; }
bool Scale(std::int64_t value, std::int64_t spacing, std::int64_t& result)
{
    if (value < (std::numeric_limits<std::int64_t>::min)() / spacing
        || value > (std::numeric_limits<std::int64_t>::max)() / spacing) return false;
    result = value * spacing; return true;
}
}
EnvironmentGenerator::EnvironmentGenerator(std::uint64_t seed, EnvironmentParameters parameters)
    : seed_(seed), parameters_(parameters)
{
    if (parameters.continentalScale < 1024 || parameters.reliefScale < 64
        || parameters.drainageSpacing < 64 || parameters.drainageSpacing > 4096
        || parameters.runoffDepth < 0 || parameters.runoffDepth > 5
        || !std::isfinite(parameters.baseHeight) || !std::isfinite(parameters.seaLevel)
        || !std::isfinite(parameters.continentalRelief) || parameters.continentalRelief < 0
        || !std::isfinite(parameters.hillRelief) || parameters.hillRelief < 0
        || !std::isfinite(parameters.detailRelief) || parameters.detailRelief < 0
        || !std::isfinite(parameters.channelDepth) || parameters.channelDepth <= 0
        || !std::isfinite(parameters.waterDepth) || parameters.waterDepth <= 0
        || parameters.waterDepth >= parameters.channelDepth
        || !std::isfinite(parameters.channelRunoff) || parameters.channelRunoff <= 0)
        throw std::invalid_argument("Invalid environment parameters");
}
void EnvironmentGenerator::ClearCache() const { nodes_.clear(); runoff_.clear(); }

float EnvironmentGenerator::Noise(WorldPosition position, std::int64_t scale, std::uint64_t domain) const
{
    // Equal X/Z scales; independent gradients and phases avoid stretched axis-aligned ridges.
    auto gx = FloorDiv(position.x, scale), gz = FloorDiv(position.z, scale);
    const auto phase = Mix64(seed_ ^ domain);
    float x = static_cast<float>(FloorMod(position.x, scale)) / scale
        + static_cast<float>(phase & 0xFFFF) / 65536.0f;
    float z = static_cast<float>(FloorMod(position.z, scale)) / scale
        + static_cast<float>((phase >> 16) & 0xFFFF) / 65536.0f;
    if (x >= 1) { x -= 1; ++gx; }
    if (z >= 1) { z -= 1; ++gz; }
    const auto dot = [&](int dx, int dz)
    {
        constexpr float diagonal = 0.70710678f;
        constexpr float gradients[8][2] = {
            { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 },
            { diagonal, diagonal }, { -diagonal, diagonal }, { diagonal, -diagonal }, { -diagonal, -diagonal }
        };
        const auto index = StableId(seed_, SeedCategory::Terrain, { gx + dx, gz + dz }, domain, kEnvironmentVersion) & 7;
        return gradients[index][0] * (x - dx) + gradients[index][1] * (z - dz);
    };
    return Lerp(Lerp(dot(0, 0), dot(1, 0), Fade(x)), Lerp(dot(0, 1), dot(1, 1), Fade(x)), Fade(z)) * 1.4f;
}
float EnvironmentGenerator::BaseHeightAt(WorldPosition position) const
{
    const float regional = Noise(position, parameters_.continentalScale, 101);
    const float roughness = Smooth(0.5f + Noise(position, 8192, 102));
    // Warp with an isotropic field; coordinates remain global and integral.
    WorldPosition warped = position;
    TryMove(position, static_cast<std::int64_t>(Noise(position, 4096, 103) * 350),
        static_cast<std::int64_t>(Noise(position, 4096, 104) * 350), warped);
    const float hills = 0.68f * Noise(warped, parameters_.reliefScale, 105)
        + 0.23f * Noise(warped, parameters_.reliefScale / 2, 106)
        + 0.09f * Noise(warped, parameters_.reliefScale / 4, 107);
    return parameters_.baseHeight + parameters_.continentalRelief * regional
        + parameters_.hillRelief * (0.12f + 0.88f * roughness) * hills
        + parameters_.detailRelief * Noise(warped, 128, 108);
}
float EnvironmentGenerator::RainfallAt(WorldPosition position) const
{
    return Clamp(0.5f + 0.38f * Noise(position, 16384, 201)
        + 0.12f * Noise(position, 4096, 202));
}
bool EnvironmentGenerator::TryNodeBase(GridCoordinate cell, DrainageNode& output) const
{
    WorldPosition position;
    if (!Scale(cell.x, parameters_.drainageSpacing, position.x)
        || !Scale(cell.z, parameters_.drainageSpacing, position.z)) return false;
    output.cell = cell; output.position = position;
    output.height = BaseHeightAt(position); output.rainfall = RainfallAt(position);
    return true;
}
bool EnvironmentGenerator::TryDrainageNode(GridCoordinate cell, DrainageNode& output) const
{
    const auto key = std::make_pair(cell.x, cell.z);
    const auto cached = nodes_.find(key);
    if (cached != nodes_.end()) { output = cached->second; return true; }
    DrainageNode node;
    if (!TryNodeBase(cell, node)) return false;
    float bestGradient = 0;
    for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x)
    {
        if (x == 0 && z == 0) continue;
        GridCoordinate neighbor;
        if (!TryAdd(cell.x, x, neighbor.x) || !TryAdd(cell.z, z, neighbor.z)) continue;
        DrainageNode candidate;
        if (!TryNodeBase(neighbor, candidate)) continue;
        const float gradient = (node.height - candidate.height) / ((x != 0 && z != 0) ? 1.41421356f : 1);
        if (gradient > bestGradient)
        { bestGradient = gradient; node.downstream = neighbor; node.drains = true; }
    }
    if (nodes_.size() >= 32768) nodes_.clear();
    nodes_.emplace(key, node); output = node; return true;
}
float EnvironmentGenerator::Runoff(GridCoordinate cell, int depth) const
{
    depth = (std::max)(0, (std::min)(depth, parameters_.runoffDepth));
    const auto key = std::make_tuple(cell.x, cell.z, depth);
    const auto cached = runoff_.find(key);
    if (cached != runoff_.end()) return cached->second;
    DrainageNode node;
    if (!TryDrainageNode(cell, node)) return 0;
    float result = node.rainfall;
    if (depth > 0)
        for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x)
        {
            if (x == 0 && z == 0) continue;
            GridCoordinate neighbor;
            if (!TryAdd(cell.x, x, neighbor.x) || !TryAdd(cell.z, z, neighbor.z)) continue;
            DrainageNode upstream;
            if (TryDrainageNode(neighbor, upstream) && upstream.drains
                && upstream.downstream.x == cell.x && upstream.downstream.z == cell.z)
                result += Runoff(neighbor, depth - 1);
        }
    if (runoff_.size() >= 32768) runoff_.clear();
    runoff_.emplace(key, result); return result;
}
EnvironmentGenerator::Surface EnvironmentGenerator::SurfaceAt(WorldPosition position) const
{
    const float base = BaseHeightAt(position);
    Surface result{ base, parameters_.seaLevel, 0, 0 };
    const auto center = GridAt(position, parameters_.drainageSpacing);
    // Any segment influencing this point has a source in this fixed neighborhood.
    for (int z = -1; z <= 2; ++z) for (int x = -1; x <= 2; ++x)
    {
        GridCoordinate cell;
        if (!TryAdd(center.x, x, cell.x) || !TryAdd(center.z, z, cell.z)) continue;
        DrainageNode a;
        if (!TryDrainageNode(cell, a)) continue;
        const float runoff = Runoff(cell, parameters_.runoffDepth);
        if (runoff < parameters_.channelRunoff) continue;
        const float width = 8 + 16 * Smooth((runoff - parameters_.channelRunoff) / 8);
        const double ax = static_cast<double>(x * parameters_.drainageSpacing - FloorMod(position.x, parameters_.drainageSpacing));
        const double az = static_cast<double>(z * parameters_.drainageSpacing - FloorMod(position.z, parameters_.drainageSpacing));
        float distance = static_cast<float>(std::hypot(ax, az));
        float channelHeight = a.height;
        if (a.drains)
        {
            DrainageNode b;
            if (!TryDrainageNode(a.downstream, b)) continue;
            const double dx = static_cast<double>(a.downstream.x - a.cell.x) * parameters_.drainageSpacing;
            const double dz = static_cast<double>(a.downstream.z - a.cell.z) * parameters_.drainageSpacing;
            const auto bendSeed = StableId(seed_, SeedCategory::Terrain, cell, 302, kEnvironmentVersion);
            const double bend = (static_cast<double>(bendSeed & 0xFFFF) / 65535 - 0.5)
                * parameters_.drainageSpacing * 0.36;
            const double length = std::hypot(dx, dz);
            const double mx = ax + dx * 0.5 - dz / length * bend;
            const double mz = az + dz * 0.5 + dx / length * bend;
            distance = (std::numeric_limits<float>::max)();
            for (int half = 0; half < 2; ++half)
            {
                const double sx = half == 0 ? ax : mx, sz = half == 0 ? az : mz;
                const double ex = half == 0 ? mx : ax + dx, ez = half == 0 ? mz : az + dz;
                const double vx = ex - sx, vz = ez - sz;
                const double t = (std::max)(0.0, (std::min)(1.0, -(sx * vx + sz * vz) / (vx * vx + vz * vz)));
                const float candidateDistance = static_cast<float>(std::hypot(sx + t * vx, sz + t * vz));
                if (candidateDistance < distance)
                {
                    distance = candidateDistance;
                    channelHeight = Lerp(a.height, b.height, static_cast<float>((half + t) * 0.5));
                }
            }
        }
        // Sinks become local pools, not arbitrary uphill connections.
        // Compact influence makes omitted distant segments contribute exactly zero.
        const float influence = 1 - Smooth(distance / (width + 120));
        result.influence = (std::max)(result.influence, influence);
        if (distance > width * 3) continue;
        const float bed = channelHeight - parameters_.channelDepth
            + parameters_.waterDepth * (distance / width) * (distance / width);
        const float bankBlend = 1 - Smooth((distance / width - 1) / 2);
        result.height = Lerp(result.height, (std::min)(result.height, bed), bankBlend);
        const float level = channelHeight - parameters_.channelDepth + parameters_.waterDepth;
        if (distance < width && level > result.height)
            result.waterHeight = (std::max)(result.waterHeight, level);
    }
    result.waterHeight = (std::max)(result.waterHeight, parameters_.seaLevel);
    result.waterCoverage = Smooth((result.waterHeight - result.height) / 0.6f);
    return result;
}
float EnvironmentGenerator::HeightAt(WorldPosition position) const { return SurfaceAt(position).height; }
EnvironmentSample EnvironmentGenerator::Sample(WorldPosition position) const
{
    const auto surface = SurfaceAt(position);
    EnvironmentSample sample;
    sample.height = surface.height; sample.waterHeight = surface.waterHeight;
    sample.waterCoverage = surface.waterCoverage; sample.riverInfluence = surface.influence;
    WorldPosition left, right, back, front;
    if (TryMove(position, -8, 0, left) && TryMove(position, 8, 0, right)
        && TryMove(position, 0, -8, back) && TryMove(position, 0, 8, front))
        sample.slope = std::hypot((HeightAt(right) - HeightAt(left)) / 16, (HeightAt(front) - HeightAt(back)) / 16);
    sample.rainfall = RainfallAt(position);
    sample.temperature = Clamp(0.58f + 0.27f * Noise(position, 32768, 203)
        - (std::max)(0.0f, sample.height) * 0.0007f);
    const float seaInfluence = 1 - Smooth(std::fabs(sample.height - parameters_.seaLevel) / 25);
    sample.moisture = Clamp(0.16f + sample.rainfall * 0.56f + surface.influence * 0.32f
        + seaInfluence * 0.12f - Smooth(sample.slope / 0.65f) * 0.18f);
    sample.rock = Smooth((sample.slope - 0.12f) / 0.65f);
    const float fertility = Smooth((sample.moisture - 0.2f) / 0.5f)
        * Smooth((sample.temperature + 0.05f) / 0.45f);
    sample.grass = (1 - sample.rock) * fertility;
    sample.soil = (1 - sample.rock) * (1 - fertility);
    sample.shrubs = (1 - sample.rock) * (1 - sample.waterCoverage)
        * Smooth(sample.moisture / 0.6f) * (0.4f + 0.6f * sample.grass);
    return sample;
}
bool EnvironmentGenerator::TryProfile(WorldPosition center, std::int64_t halfWidth,
    std::int64_t halfDepth, GroundProfile& output) const
{
    if (halfWidth < 0 || halfDepth < 0 || halfWidth > 4096 || halfDepth > 4096) return false;
    GroundProfile profile;
    bool first = true;
    for (int z = -2; z <= 2; ++z) for (int x = -2; x <= 2; ++x)
    {
        WorldPosition point;
        if (!TryMove(center, x * halfWidth / 2, z * halfDepth / 2, point)) return false;
        const auto sample = Sample(point);
        if (first) { profile.minimumHeight = profile.maximumHeight = sample.height; first = false; }
        profile.minimumHeight = (std::min)(profile.minimumHeight, sample.height);
        profile.maximumHeight = (std::max)(profile.maximumHeight, sample.height);
        profile.maximumSlope = (std::max)(profile.maximumSlope, sample.slope);
        profile.waterFraction += sample.waterCoverage / 25;
    }
    profile.waterFraction = Clamp(profile.waterFraction);
    output = profile; return true;
}
}
