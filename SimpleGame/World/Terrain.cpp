#include "Terrain.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <initializer_list>

namespace world
{
namespace
{
constexpr std::int64_t kContinentalScale = 262144;
constexpr std::int64_t kMountainLength = 32768;
constexpr std::int64_t kMountainWidth = 4096;
constexpr std::int64_t kLatitudePeriod = 8388608;

float Clamp01(float value)
{
    return (std::max)(0.0f, (std::min)(1.0f, value));
}

float Smooth(float fraction)
{
    return fraction * fraction * (3.0f - 2.0f * fraction);
}

float Lerp(float a, float b, float fraction)
{
    return a + (b - a) * fraction;
}

bool TryScale(std::int64_t value, std::int64_t positiveScale, std::int64_t& result)
{
    if (value > (std::numeric_limits<std::int64_t>::max)() / positiveScale
        || value < (std::numeric_limits<std::int64_t>::min)() / positiveScale)
        return false;
    result = value * positiveScale;
    return true;
}

float HashValue(std::uint64_t seed)
{
    // Use a fixed 24-bit mantissa so the field does not depend on library RNGs.
    return static_cast<float>((seed >> 40) & 0xFFFFFFULL) / 8388607.5f - 1.0f;
}
}

float TerrainGenerator::Noise(WorldPosition position, std::int64_t scaleX,
    std::int64_t scaleZ, SeedCategory category, std::uint64_t domain) const
{
    const std::int64_t gridX = FloorDiv(position.x, scaleX);
    const std::int64_t gridZ = FloorDiv(position.z, scaleZ);
    const float fractionX = Smooth(static_cast<float>(FloorMod(position.x, scaleX))
        / static_cast<float>(scaleX));
    const float fractionZ = Smooth(static_cast<float>(FloorMod(position.z, scaleZ))
        / static_cast<float>(scaleZ));

    const auto corner = [&](std::int64_t dx, std::int64_t dz)
    {
        const GridCoordinate coordinate = { gridX + dx, gridZ + dz };
        return HashValue(StableId(worldSeed_, category,
            coordinate, domain, version_));
    };

    const float south = Lerp(corner(0, 0), corner(1, 0), fractionX);
    const float north = Lerp(corner(0, 1), corner(1, 1), fractionX);
    return Lerp(south, north, fractionZ);
}

float TerrainGenerator::Elevation(WorldPosition position, float continentalness,
    float& ridge) const
{
    const float ridgeNoise = Noise(position, kMountainLength, kMountainWidth,
        SeedCategory::Terrain, 4);
    const float mountainBelt = Clamp01(0.5f
        + 0.7f * Noise(position, 131072, 65536, SeedCategory::Terrain, 5));
    const float ridgeShape = 1.0f - std::fabs(ridgeNoise);
    ridge = ridgeShape * ridgeShape * ridgeShape
        * mountainBelt * Clamp01((continentalness + 0.1f) * 2.0f);

    if (version_ >= kProfiledTerrainVersion)
        return parameters_.continentalHeightMeters * continentalness + parameters_.landHeightOffsetMeters
            + parameters_.ridgeHeightMeters * ridge;
    const float localRelief = parameters_.largeReliefMeters * Noise(position, 4096, 4096,
        SeedCategory::Terrain, 6)
        + parameters_.smallReliefMeters * Noise(position, 512, 512,
            SeedCategory::Terrain, 7);
    return parameters_.continentalHeightMeters * continentalness
        + parameters_.landHeightOffsetMeters
        + parameters_.ridgeHeightMeters * ridge + localRelief;
}

float EvaluateLandformHeight(LandformType type, float shape, float detail)
{
    const auto p = LandformSettings(type);
    float form = shape;
    switch (type)
    {
    case LandformType::Mountains:
        form = 1.0f - std::fabs(shape); form = form * form * form; break;
    case LandformType::Plateau: form = Smooth(Clamp01((shape + 0.1f) / 0.2f)); break;
    case LandformType::Basin: form = -1.0f + Smooth(Clamp01((std::fabs(shape) - 0.1f) / 0.5f)); break;
    default: break;
    }
    return p.baseMeters + p.reliefMeters * form + p.detailMeters * detail;
}

float TerrainGenerator::ElevationMagnitudeBound(bool showcase) const
{
    float profileBound = 0.0f;
    for (std::size_t i = 0; i < kLandformCount; ++i)
    {
        const auto profile = LandformSettings(static_cast<LandformType>(i));
        profileBound = (std::max)(profileBound, std::fabs(profile.baseMeters)
            + std::fabs(profile.reliefMeters) + std::fabs(profile.detailMeters));
    }
    if (showcase) return 120.0f + profileBound + 1.0f;
    const float continentalBound = std::fabs(parameters_.continentalPrimaryWeight)
        + std::fabs(parameters_.continentalSecondaryWeight) + std::fabs(parameters_.continentalDetailWeight);
    const float localBound = version_ >= kProfiledTerrainVersion ? profileBound
        : std::fabs(parameters_.largeReliefMeters) + std::fabs(parameters_.smallReliefMeters);
    // Value noise is in [-1,1], ridge/inland factors and profile weights in [0,1].
    return std::fabs(parameters_.continentalHeightMeters) * continentalBound
        + std::fabs(parameters_.landHeightOffsetMeters) + std::fabs(parameters_.ridgeHeightMeters)
        + localBound + 1.0f;
}

float TerrainGenerator::LandformElevation(WorldPosition position, LandformType type) const
{
    const auto p = LandformSettings(type);
    return EvaluateLandformHeight(type, Noise(position, p.featureMeters, p.featureMeters, SeedCategory::Terrain, 50),
        Noise(position, 64, 64, SeedCategory::Terrain, 51));
}

std::array<float, kLandformCount> TerrainGenerator::LandformWeights(WorldPosition position) const
{
    constexpr std::int64_t regionMeters = kLandformRegionMeters;
    const auto region = GridAt(position, regionMeters);
    const float u = Smooth(static_cast<float>(FloorMod(position.x, regionMeters)) / regionMeters);
    const float v = Smooth(static_cast<float>(FloorMod(position.z, regionMeters)) / regionMeters);
    std::array<float, kLandformCount> result{};
    for (int z = 0; z < 2; ++z) for (int x = 0; x < 2; ++x)
    {
        const auto type = StableId(worldSeed_, SeedCategory::Terrain,
            { region.x + x, region.z + z }, 52, version_) % kLandformCount;
        result[type] += (x ? u : 1.0f - u) * (z ? v : 1.0f - v);
    }
    return result;
}

TerrainSample TerrainGenerator::SampleShowcase(WorldPosition position) const
{
    // Five 1024m columns with a 128m transition at their right edge. Height
    // comes from the same profile functions as the world, not a render effect.
    const auto column = FloorDiv(position.x, kTerrainShowcaseMeters);
    const auto type = static_cast<std::size_t>(FloorMod(column, static_cast<std::int64_t>(kLandformCount)));
    const float blend = Smooth(Clamp01((static_cast<float>(FloorMod(position.x, kTerrainShowcaseMeters))
        - (kTerrainShowcaseMeters - kTerrainShowcaseBlendMeters)) / kTerrainShowcaseBlendMeters));
    TerrainSample result;
    result.landformWeights[type] = 1.0f - blend;
    result.landformWeights[(type + 1) % kLandformCount] = blend;
    result.landform = static_cast<LandformType>(blend < 0.5f ? type : (type + 1) % kLandformCount);
    result.elevationMeters = 120.0f;
    constexpr double tau = 6.283185307179586;
    const float shape = static_cast<float>(std::sin(tau * FloorMod(position.x, kTerrainShowcaseMeters) / kTerrainShowcaseMeters)
        * std::cos(tau * FloorMod(position.z, kTerrainShowcaseMeters) / kTerrainShowcaseMeters));
    const float detail = Noise(position, 64, 64, SeedCategory::Terrain, 51);
    for (std::size_t i = 0; i < kLandformCount; ++i)
        if (result.landformWeights[i] > 0.0f)
            result.elevationMeters += result.landformWeights[i] * EvaluateLandformHeight(static_cast<LandformType>(i), shape, detail);
    result.moisture = result.temperature = 0.5f;
    return result;
}

bool TerrainGenerator::TryInspectSurface(WorldPosition position, TerrainSurfaceInfo& output) const
{
    constexpr std::int64_t probeMeters = kTerrainSurfaceProbeMeters;
    TerrainSurfaceInfo result;
    const auto center = Sample(position);
    result.elevationMeters = center.elevationMeters;
    if (!std::isfinite(result.elevationMeters)) return false;
    for (const auto direction : { WorldPosition{ -1, 0 }, WorldPosition{ 1, 0 }, WorldPosition{ 0, -1 }, WorldPosition{ 0, 1 } })
    {
        WorldPosition next;
        if (!TryMove(position, direction.x * probeMeters, direction.z * probeMeters, next)) return false;
        const float elevation = Sample(next).elevationMeters;
        if (!std::isfinite(elevation)) return false;
        result.maximumSlope = (std::max)(result.maximumSlope, std::fabs(elevation - result.elevationMeters) / probeMeters);
    }
    result.cliff = result.maximumSlope >= 0.65f;
    result.traversableCandidate = !center.ocean && !center.river && result.maximumSlope <= 0.25f;
    output = result;
    return true;
}

TerrainSample TerrainGenerator::Sample(WorldPosition position) const
{
    TerrainSample sample;
    sample.continentalness = parameters_.continentalPrimaryWeight
        * Noise(position, kContinentalScale,
        kContinentalScale, SeedCategory::Terrain, 1)
        + parameters_.continentalSecondaryWeight
            * Noise(position, 65536, 65536, SeedCategory::Terrain, 2)
        + parameters_.continentalDetailWeight
            * Noise(position, 16384, 16384, SeedCategory::Terrain, 3);

    float ridge = 0.0f;
    sample.elevationMeters = Elevation(position, sample.continentalness, ridge);
    if (version_ >= kProfiledTerrainVersion)
    {
        sample.landformWeights = LandformWeights(position);
        float localHeight = 0.0f;
        for (std::size_t i = 0; i < kLandformCount; ++i)
        {
            if (sample.landformWeights[i] > 0.0f)
                localHeight += sample.landformWeights[i] * LandformElevation(position, static_cast<LandformType>(i));
            if (sample.landformWeights[i] > sample.landformWeights[static_cast<std::size_t>(sample.landform)])
                sample.landform = static_cast<LandformType>(i);
        }
        const float inland = Smooth(Clamp01((sample.continentalness + 0.05f) / 0.35f));
        sample.elevationMeters = parameters_.continentalHeightMeters * sample.continentalness
            + parameters_.landHeightOffsetMeters + inland * (parameters_.ridgeHeightMeters * ridge + localHeight);
    }
    sample.ocean = sample.elevationMeters <= parameters_.seaLevelMeters;

    // A continuous low-frequency contour supplies the initial drainage network.
    // Downhill flow and a river graph belong to a later hydrology refinement.
    const float drainage = Noise(position, 16384, 16384, SeedCategory::Hydrology, 8)
        + 0.3f * Noise(position, 4096, 4096, SeedCategory::Hydrology, 9);
    sample.river = !sample.ocean
        && sample.elevationMeters < parameters_.riverMaximumHeightMeters
        && std::fabs(drainage) < parameters_.riverContourWidth;
    const float coastalInfluence = Clamp01(1.0f
        - std::fabs(sample.elevationMeters) / parameters_.coastalInfluenceRangeMeters);
    const float riverInfluence = Clamp01(1.0f
        - std::fabs(drainage) / parameters_.riverInfluenceWidth);
    sample.waterProximity = sample.ocean ? 1.0f
        : (std::max)(coastalInfluence, riverInfluence);

    const float latitude = std::fabs(2.0f
        * static_cast<float>(FloorMod(position.z, kLatitudePeriod))
        / static_cast<float>(kLatitudePeriod) - 1.0f);
    sample.temperature = Clamp01(parameters_.temperatureBase
        - parameters_.latitudeCooling * latitude
        + parameters_.climateVariation
            * Noise(position, 65536, 65536, SeedCategory::Climate, 10)
        - parameters_.altitudeCoolingPerMeter
            * (std::max)(sample.elevationMeters, 0.0f));
    sample.moisture = Clamp01(parameters_.moistureBase
        + parameters_.moistureVariation
            * Noise(position, 32768, 32768, SeedCategory::Moisture, 11)
        + parameters_.coastalMoisture * coastalInfluence
        + parameters_.riverMoisture * riverInfluence
        - parameters_.ridgeRainShadow * ridge);

    sample.resources = Clamp01(parameters_.resourceBase
        + parameters_.resourceVariation
            * Noise(position, 8192, 8192, SeedCategory::Resources, 12)
        + parameters_.ridgeResources * ridge);
    sample.hazard = Clamp01(parameters_.hazardBase
        + parameters_.hazardVariation
            * Noise(position, 16384, 16384, SeedCategory::Hazard, 13)
        + parameters_.resourceHazard * sample.resources
            * Clamp01(Noise(position, 4096, 4096, SeedCategory::Hazard, 14)));
    const float flatness = 1.0f - Clamp01(ridge * 2.0f);
    sample.humanImpact = Clamp01(parameters_.humanBase
        + parameters_.resourceHumanImpact * sample.resources
        + parameters_.flatlandHumanImpact * flatness
        + parameters_.humanVariation * Noise(position, 8192, 8192,
            SeedCategory::HumanEnvironment, 15));

    if (sample.ocean || coastalInfluence > 0.72f)
        sample.biome = BiomeType::Coastal;
    else if (version_ < kProfiledTerrainVersion && (sample.elevationMeters > 740.0f || ridge > 0.58f))
        sample.biome = BiomeType::Mountain;
    else if (sample.moisture > 0.75f && sample.elevationMeters < 90.0f)
        sample.biome = BiomeType::Wetland;
    else if (sample.moisture > 0.59f)
        sample.biome = BiomeType::Forest;
    else if (sample.moisture > 0.40f)
        sample.biome = BiomeType::Grassland;
    else if (sample.moisture > 0.23f || sample.temperature < 0.37f)
        sample.biome = BiomeType::DryPlain;
    else
        sample.biome = BiomeType::Desert;

    if (sample.hazard > 0.80f && sample.humanImpact > 0.50f)
        sample.environment = EnvironmentType::NuclearWasteland;
    else if (sample.humanImpact > 0.70f && sample.resources > 0.55f)
        sample.environment = EnvironmentType::IndustrialPolluted;
    else if (sample.humanImpact > 0.67f && sample.moisture > 0.52f)
        sample.environment = EnvironmentType::AbandonedAgriculture;
    else if (sample.humanImpact > 0.64f && sample.resources < 0.35f)
        sample.environment = EnvironmentType::MegaLandfill;
    // Corporate influence is assigned when settlement and faction data exist.
    return sample;
}

bool TerrainGenerator::TryGenerateBlock(GridCoordinate coordinate,
    std::int64_t size, std::int64_t spacing, TerrainBlock& output) const
{
    TerrainBlock generated;
    generated.coordinate = coordinate;
    generated.spacing = spacing;
    if (!TryScale(coordinate.x, size, generated.origin.x)
        || !TryScale(coordinate.z, size, generated.origin.z))
        return false;

    for (int z = 0; z < kTerrainSamplesPerSide; ++z)
    {
        for (int x = 0; x < kTerrainSamplesPerSide; ++x)
        {
            WorldPosition position;
            if (!TryAdd(generated.origin.x, x * spacing, position.x)
                || !TryAdd(generated.origin.z, z * spacing, position.z))
                return false;
            generated.samples[static_cast<std::size_t>(z * kTerrainSamplesPerSide + x)]
                = Sample(position);
        }
    }

    output = generated;
    return true;
}

bool TerrainGenerator::TryGenerateMacroRegion(GridCoordinate coordinate,
    TerrainBlock& output) const
{
    return TryGenerateBlock(coordinate, kMacroRegionSize,
        kMacroTerrainSpacing, output);
}

bool TerrainGenerator::TryGenerateRegion(GridCoordinate coordinate,
    TerrainBlock& output) const
{
    return TryGenerateBlock(coordinate, kRegionSize,
        kRegionTerrainSpacing, output);
}
}
