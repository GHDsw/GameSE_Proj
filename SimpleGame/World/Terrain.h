#pragma once

#include <array>
#include <cstdint>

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

// Continuous shape controls, independent of climate, render tiles and camera.
struct TerrainShapeFields
{
    float continentalness = 0.0f; // [-1,1]: ocean to inland
    float erosion = 0.0f; // [0,1]: rugged to smooth; not simulated water erosion
    float peaksAndValleys = 0.0f; // [-1,1]: valley to ridge
    float largeDetail = 0.0f;
    float smallDetail = 0.0f;
    float mountainZone = 0.0f;
};

constexpr std::uint32_t kShapedTerrainVersion = 3;
constexpr std::uint32_t kTerracedTerrainVersion = 4;
constexpr std::uint32_t kContinentalTerrainVersion = 5;
constexpr std::uint32_t kTerrainGeneratorVersion = kContinentalTerrainVersion;
constexpr std::int64_t kTerrainCellMeters = 32;
constexpr float kTerrainStepMeters = 24.0f;

inline WorldPosition TerrainCellCenter(WorldPosition position)
{
    WorldPosition center = position;
    // Power-of-two cells partition the entire int64 domain, including its ends.
    TryMove(position, kTerrainCellMeters / 2 - FloorMod(position.x, kTerrainCellMeters),
        kTerrainCellMeters / 2 - FloorMod(position.z, kTerrainCellMeters), center);
    return center;
}

float TerraceTerrainHeight(float height, float seaLevel);

struct TerrainSample
{
    float elevationMeters = 0.0f;
    float continentalness = 0.0f;
    float erosion = 0.0f;
    float peaksAndValleys = 0.0f;
    float mountainZone = 0.0f;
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
    bool terraced = false;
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
    float largeReliefMeters = 38.0f;
    float smallReliefMeters = 8.0f;
    float seaLevelMeters = 0.0f;
    float mountainZoneThreshold = 0.20f;
    float mountainZoneTransition = 0.35f;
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

// Project-specific height curves inspired by continuous terrain controls.
// This is a surface heightfield, not Minecraft's voxel/density implementation.
float EvaluateTerrainHeight(const TerrainShapeFields& fields,
    const TerrainParameters& parameters = {});
float EvaluateContinentalHeight(const TerrainShapeFields& fields,
    const TerrainParameters& parameters = {});

struct TerrainSurface
{
    float elevationMeters = 0.0f;
    float slopeX = 0.0f, slopeZ = 0.0f;
    bool underwater = false;
    bool cliffNearby = false; // A height step within the 16m probe radius.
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
    TerrainShapeFields SampleShapeFields(WorldPosition position) const;
    float ElevationAt(WorldPosition position) const;
    float WaterLevel() const { return parameters_.seaLevelMeters; }
    bool Terraced() const { return version_ >= kTerracedTerrainVersion; }
    std::uint64_t Seed() const { return worldSeed_; }
    std::uint32_t Version() const { return version_; }
    float ElevationMagnitudeBound() const;
    bool TrySurface(WorldPosition position, TerrainSurface& output) const;
    bool TryGenerateMacroRegion(GridCoordinate coordinate, TerrainBlock& output) const;
    bool TryGenerateRegion(GridCoordinate coordinate, TerrainBlock& output) const;

private:
    float Noise(WorldPosition position, std::int64_t scaleX, std::int64_t scaleZ,
        SeedCategory category, std::uint64_t domain) const;
    float Elevation(WorldPosition position, float continentalness,
        float& ridge) const;
    bool TryGenerateBlock(GridCoordinate coordinate, std::int64_t size,
        std::int64_t spacing, TerrainBlock& output) const;

    std::uint64_t worldSeed_;
    std::uint32_t version_;
    TerrainParameters parameters_;
};
}
