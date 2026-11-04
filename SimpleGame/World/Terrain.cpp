#include "Terrain.h"

#include <algorithm>
#include <cmath>
#include <limits>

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

struct CurvePoint { float input, output; };

template<std::size_t Count>
float EvaluateCurve(float input, const CurvePoint (&points)[Count])
{
    if (input <= points[0].input) return points[0].output;
    for (std::size_t i = 1; i < Count; ++i)
        if (input <= points[i].input)
            return Lerp(points[i - 1].output, points[i].output,
                Smooth((input - points[i - 1].input) / (points[i].input - points[i - 1].input)));
    return points[Count - 1].output;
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

float TerraceTerrainHeight(float height, float seaLevel)
{
    return seaLevel + std::floor((height - seaLevel) / kTerrainStepMeters) * kTerrainStepMeters;
}

float EvaluateTerrainHeight(const TerrainShapeFields& fields, const TerrainParameters& parameters)
{
    // Sea floor, shelf, shore, lowland, then inland uplift. All transitions
    // are continuous; no randomly selected region labels determine height.
    constexpr CurvePoint continent[] = {
        { -1.0f, -0.75f }, { -0.45f, -0.30f }, { -0.18f, 0.0f },
        { 0.05f, 0.06f }, { 0.40f, 0.20f }, { 1.0f, 0.38f }
    };
    const float inland = Smooth(Clamp01((fields.continentalness + 0.18f) / 0.50f));
    const float ruggedness = 1.0f - Smooth(Clamp01((fields.erosion - 0.20f) / 0.65f));
    const float peak = Clamp01(fields.peaksAndValleys);
    const float valley = Clamp01(-fields.peaksAndValleys);
    const float mountain = parameters.ridgeHeightMeters * ruggedness * peak * peak;
    const float valleyCut = 0.15f * parameters.ridgeHeightMeters * valley * valley
        * (0.25f + 0.75f * ruggedness);
    const float detail = (parameters.largeReliefMeters * fields.largeDetail
        + parameters.smallReliefMeters * fields.smallDetail) * (0.10f + 0.90f * ruggedness);
    return parameters.seaLevelMeters + parameters.landHeightOffsetMeters
        + parameters.continentalHeightMeters * EvaluateCurve(fields.continentalness, continent)
        + inland * (mountain - valleyCut + detail);
}

float EvaluateContinentalHeight(const TerrainShapeFields& fields, const TerrainParameters& parameters)
{
    constexpr CurvePoint continent[] = {
        { -1.0f, -0.75f }, { -0.45f, -0.30f }, { -0.05f, 0.0f },
        { 0.10f, 0.12f }, { 0.40f, 0.24f }, { 1.0f, 0.40f }
    };
    const float inland = Smooth(Clamp01((fields.continentalness - 0.05f) / 0.20f));
    const float ruggedness = 1.0f - Smooth(Clamp01((fields.erosion - 0.15f) / 0.75f));
    const float peak = Clamp01(fields.peaksAndValleys), valley = Clamp01(-fields.peaksAndValleys);
    const float zone = Clamp01(fields.mountainZone) * inland;
    const float mountains = parameters.ridgeHeightMeters * ruggedness * peak * peak;
    const float valleyCut = 0.10f * parameters.ridgeHeightMeters * valley * valley;
    const float detail = ruggedness * (parameters.largeReliefMeters * fields.largeDetail
        + parameters.smallReliefMeters * fields.smallDetail);
    return parameters.seaLevelMeters + parameters.landHeightOffsetMeters
        + parameters.continentalHeightMeters * EvaluateCurve(fields.continentalness, continent)
        + zone * (mountains - valleyCut + detail);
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
        const auto noiseVersion = version_ == kContinentalTerrainVersion ? 1U
            : version_ == kTerracedTerrainVersion ? kShapedTerrainVersion : version_;
        return HashValue(StableId(worldSeed_, category, coordinate, domain, noiseVersion));
    };

    const float south = Lerp(corner(0, 0), corner(1, 0), fractionX);
    const float north = Lerp(corner(0, 1), corner(1, 1), fractionX);
    return Lerp(south, north, fractionZ);
}

TerrainShapeFields TerrainGenerator::SampleShapeFields(WorldPosition position) const
{
    TerrainShapeFields fields;
    fields.erosion = Clamp01(0.5f + 0.5f * (
        0.75f * Noise(position, 65536, 65536, SeedCategory::Terrain, 40)
        + 0.25f * Noise(position, 16384, 16384, SeedCategory::Terrain, 41)));
    fields.largeDetail = Noise(position, 4096, 4096, SeedCategory::Terrain, 6);
    fields.smallDetail = Noise(position, 512, 512, SeedCategory::Terrain, 7);
    if (version_ >= kContinentalTerrainVersion)
    {
        fields.continentalness = 0.82f * Noise(position, kContinentalScale, kContinentalScale, SeedCategory::Terrain, 1)
            + 0.16f * Noise(position, 65536, 65536, SeedCategory::Terrain, 2)
            + 0.02f * Noise(position, 16384, 16384, SeedCategory::Terrain, 3);
        const float belt = Noise(position, 131072, 65536, SeedCategory::Terrain, 45);
        fields.mountainZone = Smooth(Clamp01((belt - parameters_.mountainZoneThreshold)
            / (std::max)(0.001f, parameters_.mountainZoneTransition)));
        const float longRidge = Noise(position, 32768, 4096, SeedCategory::Terrain, 4);
        fields.peaksAndValleys = 1 - 2 * std::fabs(longRidge);
    }
    else
    {
        fields.continentalness = parameters_.continentalPrimaryWeight
            * Noise(position, kContinentalScale, kContinentalScale, SeedCategory::Terrain, 1)
            + parameters_.continentalSecondaryWeight
                * Noise(position, 65536, 65536, SeedCategory::Terrain, 2)
            + parameters_.continentalDetailWeight
                * Noise(position, 16384, 16384, SeedCategory::Terrain, 3);
        const float ridgeNoise = 0.75f * Noise(position, 4096, 4096, SeedCategory::Terrain, 42)
            + 0.25f * Noise(position, 1024, 1024, SeedCategory::Terrain, 43);
        fields.peaksAndValleys = 1.0f - 2.0f * std::fabs(ridgeNoise);
    }
    return fields;
}

float TerrainGenerator::ElevationAt(WorldPosition position) const
{
    if (Terraced())
    {
        const auto fields = SampleShapeFields(TerrainCellCenter(position));
        const float height = version_ >= kContinentalTerrainVersion
            ? EvaluateContinentalHeight(fields, parameters_) : EvaluateTerrainHeight(fields, parameters_);
        return TerraceTerrainHeight(height, WaterLevel());
    }
    if (version_ >= kShapedTerrainVersion)
        return EvaluateTerrainHeight(SampleShapeFields(position), parameters_);
    return Sample(position).elevationMeters;
}

float TerrainGenerator::ElevationMagnitudeBound() const
{
    const float continental = std::fabs(parameters_.continentalPrimaryWeight)
        + std::fabs(parameters_.continentalSecondaryWeight) + std::fabs(parameters_.continentalDetailWeight);
    return std::fabs(parameters_.seaLevelMeters) + std::fabs(parameters_.landHeightOffsetMeters)
        + std::fabs(parameters_.continentalHeightMeters) * (std::max)(1.0f, continental)
        + 1.15f * std::fabs(parameters_.ridgeHeightMeters)
        + std::fabs(parameters_.largeReliefMeters) + std::fabs(parameters_.smallReliefMeters) + kTerrainStepMeters + 1.0f;
}

bool TerrainGenerator::TrySurface(WorldPosition position, TerrainSurface& output) const
{
    constexpr std::int64_t probe = 16;
    WorldPosition left, right, back, front;
    if (!TryMove(position, -probe, 0, left) || !TryMove(position, probe, 0, right)
        || !TryMove(position, 0, -probe, back) || !TryMove(position, 0, probe, front)) return false;
    TerrainSurface surface;
    surface.elevationMeters = ElevationAt(position);
    surface.slopeX = (ElevationAt(right) - ElevationAt(left)) / (2 * probe);
    surface.slopeZ = (ElevationAt(front) - ElevationAt(back)) / (2 * probe);
    surface.underwater = surface.elevationMeters <= WaterLevel();
    if (Terraced()) surface.cliffNearby = ElevationAt(left) != surface.elevationMeters
        || ElevationAt(right) != surface.elevationMeters || ElevationAt(back) != surface.elevationMeters
        || ElevationAt(front) != surface.elevationMeters;
    if (!std::isfinite(surface.elevationMeters) || !std::isfinite(surface.slopeX) || !std::isfinite(surface.slopeZ)) return false;
    output = surface;
    return true;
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

    const float localRelief = parameters_.largeReliefMeters * Noise(position, 4096, 4096,
        SeedCategory::Terrain, 6)
        + parameters_.smallReliefMeters * Noise(position, 512, 512,
            SeedCategory::Terrain, 7);
    return parameters_.continentalHeightMeters * continentalness
        + parameters_.landHeightOffsetMeters
        + parameters_.ridgeHeightMeters * ridge + localRelief;
}

TerrainSample TerrainGenerator::Sample(WorldPosition position) const
{
    TerrainSample sample;
    sample.terraced = Terraced();
    if (version_ < kShapedTerrainVersion)
        sample.continentalness = parameters_.continentalPrimaryWeight
        * Noise(position, kContinentalScale,
        kContinentalScale, SeedCategory::Terrain, 1)
        + parameters_.continentalSecondaryWeight
            * Noise(position, 65536, 65536, SeedCategory::Terrain, 2)
        + parameters_.continentalDetailWeight
            * Noise(position, 16384, 16384, SeedCategory::Terrain, 3);

    float ridge = 0.0f;
    if (version_ >= kShapedTerrainVersion)
    {
        const auto fields = SampleShapeFields(position);
        sample.continentalness = fields.continentalness;
        sample.erosion = fields.erosion;
        sample.peaksAndValleys = fields.peaksAndValleys;
        sample.mountainZone = fields.mountainZone;
        sample.elevationMeters = Terraced() ? ElevationAt(position) : EvaluateTerrainHeight(fields, parameters_);
        ridge = (1.0f - sample.erosion) * Clamp01(sample.peaksAndValleys)
            * Smooth(Clamp01((sample.continentalness + 0.18f) / 0.50f));
        if (version_ >= kContinentalTerrainVersion) ridge *= sample.mountainZone;
    }
    else sample.elevationMeters = Elevation(position, sample.continentalness, ridge);
    sample.ocean = sample.elevationMeters <= parameters_.seaLevelMeters;

    // A continuous low-frequency contour supplies the initial drainage network.
    // Downhill flow and a river graph belong to a later hydrology refinement.
    const float drainage = Noise(position, 16384, 16384, SeedCategory::Hydrology, 8)
        + 0.3f * Noise(position, 4096, 4096, SeedCategory::Hydrology, 9);
    sample.river = version_ < kShapedTerrainVersion && !sample.ocean
        && sample.elevationMeters < parameters_.riverMaximumHeightMeters
        && std::fabs(drainage) < parameters_.riverContourWidth;
    const float coastalInfluence = Clamp01(1.0f
        - std::fabs(sample.elevationMeters - parameters_.seaLevelMeters) / parameters_.coastalInfluenceRangeMeters);
    const float riverInfluence = version_ < kShapedTerrainVersion ? Clamp01(1.0f
        - std::fabs(drainage) / parameters_.riverInfluenceWidth) : 0.0f;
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
    else if (sample.elevationMeters > 740.0f || ridge > 0.58f)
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
