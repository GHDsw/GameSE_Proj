#pragma once

#include <array>
#include <cstdint>
#include <cstddef>

#include "WorldSeed.h"

namespace world
{
enum class BiomeType : std::uint8_t
{
    Desert,
    DryPlain,
    Grassland,
    Forest,
    Mountain,
    Wetland,
    Coastal
};

enum class EnvironmentType : std::uint8_t
{
    Natural,
    IndustrialPolluted,
    NuclearWasteland,
    AbandonedAgriculture,
    MegaLandfill,
    CorporateTerritory
};

enum class LandformType : std::uint8_t { Plain, Hills, Mountains, Plateau, Basin };
constexpr std::size_t kLandformCount = 5;
constexpr std::uint32_t kProfiledTerrainVersion = 2;
constexpr std::uint32_t kTerrainGeneratorVersion = kProfiledTerrainVersion;
constexpr std::int64_t kLandformRegionMeters = 8192;
constexpr std::int64_t kTerrainShowcaseMeters = 1024;
constexpr std::int64_t kTerrainShowcaseBlendMeters = 128;
constexpr std::int64_t kTerrainSurfaceProbeMeters = 16;

struct LandformProfile
{
    float baseMeters, reliefMeters;
    std::int64_t featureMeters;
    float detailMeters;
};

inline LandformProfile LandformSettings(LandformType type)
{
    switch (type)
    {
    case LandformType::Plain: return { 0.0f, 3.0f, 512, 0.4f };
    case LandformType::Hills: return { 12.0f, 32.0f, 512, 2.0f };
    case LandformType::Mountains: return { 36.0f, 160.0f, 384, 6.0f };
    case LandformType::Plateau: return { 16.0f, 96.0f, 768, 1.0f };
    default: return { 0.0f, 80.0f, 768, 1.0f };
    }
}

// The world and controlled comparison use identical shaping rules.
float EvaluateLandformHeight(LandformType type, float shape, float detail);

struct TerrainSurfaceInfo
{
    float elevationMeters = 0.0f, maximumSlope = 0.0f;
    bool cliff = false, traversableCandidate = false;
};

struct TerrainSample
{
    float elevationMeters = 0.0f;
    float continentalness = 0.0f;
    float temperature = 0.0f;
    float moisture = 0.0f;
    float waterProximity = 0.0f;
    float resources = 0.0f;
    float hazard = 0.0f;
    float humanImpact = 0.0f;
    BiomeType biome = BiomeType::Grassland;
    EnvironmentType environment = EnvironmentType::Natural;
    bool ocean = false;
    bool river = false;
    LandformType landform = LandformType::Plain;
    std::array<float, kLandformCount> landformWeights{};
};

// Generator tuning lives in one value object so a later data file can replace
// these defaults without changing the sampling API or coordinate contract.
struct TerrainParameters
{
    float continentalPrimaryWeight = 0.67f;
    float continentalSecondaryWeight = 0.25f;
    float continentalDetailWeight = 0.08f;
    float continentalHeightMeters = 700.0f;
    float landHeightOffsetMeters = -25.0f;
    float ridgeHeightMeters = 650.0f;
    // Legacy v1 relief tuning. Profiled terrain uses LandformSettings instead.
    float largeReliefMeters = 38.0f;
    float smallReliefMeters = 8.0f;
    float seaLevelMeters = 0.0f;
    float riverContourWidth = 0.035f;
    float riverMaximumHeightMeters = 900.0f;
    float coastalInfluenceRangeMeters = 220.0f;
    float riverInfluenceWidth = 0.2f;
    float temperatureBase = 0.90f;
    float latitudeCooling = 0.78f;
    float climateVariation = 0.12f;
    float altitudeCoolingPerMeter = 0.00035f;
    float moistureBase = 0.43f;
    float moistureVariation = 0.30f;
    float coastalMoisture = 0.22f;
    float riverMoisture = 0.13f;
    float ridgeRainShadow = 0.17f;
    float resourceBase = 0.36f;
    float resourceVariation = 0.28f;
    float ridgeResources = 0.30f;
    float hazardBase = 0.20f;
    float hazardVariation = 0.32f;
    float resourceHazard = 0.30f;
    float humanBase = 0.12f;
    float resourceHumanImpact = 0.42f;
    float flatlandHumanImpact = 0.22f;
    float humanVariation = 0.22f;
};

constexpr int kTerrainIntervals = 16;
constexpr int kTerrainSamplesPerSide = kTerrainIntervals + 1;
constexpr std::int64_t kMacroTerrainSpacing = kMacroRegionSize / kTerrainIntervals;
constexpr std::int64_t kRegionTerrainSpacing = kRegionSize / kTerrainIntervals;

struct TerrainBlock
{
    GridCoordinate coordinate;
    WorldPosition origin;
    std::int64_t spacing = 0;
    std::array<TerrainSample, kTerrainSamplesPerSide * kTerrainSamplesPerSide> samples;

    const TerrainSample& At(int x, int z) const
    {
        return samples[static_cast<std::size_t>(z * kTerrainSamplesPerSide + x)];
    }
};

class TerrainGenerator
{
public:
    explicit TerrainGenerator(std::uint64_t worldSeed = kWorldSeed,
        std::uint32_t version = kTerrainGeneratorVersion,
        TerrainParameters parameters = {})
        : worldSeed_(worldSeed), version_(version), parameters_(parameters) {}

    TerrainSample Sample(WorldPosition position) const;
    // Isolated comparison strip. Never used by settlement/transport generation.
    TerrainSample SampleShowcase(WorldPosition position) const;
    // Conservative absolute height envelope for visibility, not a height clamp.
    float ElevationMagnitudeBound(bool showcase = false) const;
    // Fixed world-space probes, independent of the camera and render LOD.
    bool TryInspectSurface(WorldPosition position, TerrainSurfaceInfo& output) const;
    std::uint32_t Version() const { return version_; }
    std::uint64_t Seed() const { return worldSeed_; }
    bool TryGenerateMacroRegion(GridCoordinate coordinate, TerrainBlock& output) const;
    bool TryGenerateRegion(GridCoordinate coordinate, TerrainBlock& output) const;

private:
    float Noise(WorldPosition position, std::int64_t scaleX, std::int64_t scaleZ,
        SeedCategory category, std::uint64_t domain) const;
    float Elevation(WorldPosition position, float continentalness,
        float& ridge) const;
    float LandformElevation(WorldPosition position, LandformType type) const;
    std::array<float, kLandformCount> LandformWeights(WorldPosition position) const;
    bool TryGenerateBlock(GridCoordinate coordinate, std::int64_t size,
        std::int64_t spacing, TerrainBlock& output) const;

    std::uint64_t worldSeed_;
    std::uint32_t version_;
    TerrainParameters parameters_;
};
}
