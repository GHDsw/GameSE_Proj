#include <cmath>
#include <cstdint>
#include <cstring>
#include <future>
#include <initializer_list>
#include <iostream>
#include <limits>

#include "../SimpleGame/World/Terrain.h"

namespace
{
int failures = 0;

void Check(bool condition, const char* description)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << description << '\n';
        ++failures;
    }
}

std::uint32_t FloatBits(float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

std::uint64_t Fingerprint(const world::TerrainSample& sample)
{
    std::uint64_t hash = 0;
    const float fields[] = {
        sample.elevationMeters, sample.continentalness, sample.temperature,
        sample.moisture, sample.waterProximity, sample.resources,
        sample.hazard, sample.humanImpact
    };
    for (float field : fields)
        hash = world::Mix64(hash ^ FloatBits(field));
    hash = world::Mix64(hash ^ static_cast<std::uint64_t>(sample.biome));
    hash = world::Mix64(hash ^ static_cast<std::uint64_t>(sample.environment));
    hash = world::Mix64(hash ^ static_cast<std::uint64_t>(sample.ocean));
    return world::Mix64(hash ^ static_cast<std::uint64_t>(sample.river));
}

std::uint64_t Fingerprint(const world::TerrainBlock& block)
{
    std::uint64_t hash = 0;
    for (const auto& sample : block.samples)
        hash = world::Mix64(hash ^ Fingerprint(sample));
    return hash;
}

using Generate = bool (world::TerrainGenerator::*)(world::GridCoordinate,
    world::TerrainBlock&) const;

void CheckSeams(const world::TerrainGenerator& generator, Generate generate,
    world::GridCoordinate coordinate)
{
    world::TerrainBlock center;
    world::TerrainBlock east;
    world::TerrainBlock west;
    world::TerrainBlock north;
    world::TerrainBlock south;
    world::TerrainBlock northeast;
    Check((generator.*generate)(coordinate, center), "center block generates");
    Check((generator.*generate)({ coordinate.x + 1, coordinate.z }, east),
        "east block generates");
    Check((generator.*generate)({ coordinate.x - 1, coordinate.z }, west),
        "west block generates");
    Check((generator.*generate)({ coordinate.x, coordinate.z + 1 }, north),
        "north block generates");
    Check((generator.*generate)({ coordinate.x, coordinate.z - 1 }, south),
        "south block generates");
    Check((generator.*generate)({ coordinate.x + 1, coordinate.z + 1 }, northeast),
        "diagonal block generates");

    for (int i = 0; i < world::kTerrainSamplesPerSide; ++i)
    {
        Check(Fingerprint(center.At(world::kTerrainIntervals, i))
            == Fingerprint(east.At(0, i)), "east-west border matches exactly");
        Check(Fingerprint(center.At(0, i))
            == Fingerprint(west.At(world::kTerrainIntervals, i)),
            "west-east border matches exactly");
        Check(Fingerprint(center.At(i, world::kTerrainIntervals))
            == Fingerprint(north.At(i, 0)), "north-south border matches exactly");
        Check(Fingerprint(center.At(i, 0))
            == Fingerprint(south.At(i, world::kTerrainIntervals)),
            "south-north border matches exactly");
    }
    Check(Fingerprint(center.At(world::kTerrainIntervals, world::kTerrainIntervals))
        == Fingerprint(northeast.At(0, 0)), "four-way corner matches exactly");
}

void TestBoundaries()
{
    const world::TerrainGenerator generator;
    for (const world::GridCoordinate coordinate : {
        world::GridCoordinate{ -3, -2 }, world::GridCoordinate{ -1, -1 },
        world::GridCoordinate{ 0, 0 }, world::GridCoordinate{ 2, -2 } })
    {
        CheckSeams(generator, &world::TerrainGenerator::TryGenerateMacroRegion,
            coordinate);
        CheckSeams(generator, &world::TerrainGenerator::TryGenerateRegion,
            coordinate);
    }

    world::TerrainBlock macro;
    world::TerrainBlock region;
    Check(generator.TryGenerateMacroRegion({ 0, 0 }, macro), "macro block generates");
    Check(generator.TryGenerateRegion({ 0, 0 }, region), "region block generates");
    Check(Fingerprint(macro.At(0, 0)) == Fingerprint(region.At(0, 0)),
        "region and macro origins share a sample");
    Check(Fingerprint(macro.At(2, 2))
        == Fingerprint(region.At(world::kTerrainIntervals,
            world::kTerrainIntervals)), "region corner shares macro sample");

    for (std::int64_t boundary : {
        -world::kMacroRegionSize, 0LL, world::kMacroRegionSize })
    {
        const float before = generator.Sample({ boundary - 1, 1024 }).elevationMeters;
        const float at = generator.Sample({ boundary, 1024 }).elevationMeters;
        const float after = generator.Sample({ boundary + 1, 1024 }).elevationMeters;
        Check(std::fabs(before - at) < 50.0f
            && std::fabs(after - at) < 50.0f,
            "height remains continuous around macro borders");
    }

    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    world::TerrainBlock rejected;
    rejected.spacing = 123;
    Check(!generator.TryGenerateMacroRegion(
        world::GridAt({ maximum, maximum }, world::kMacroRegionSize), rejected),
        "unrepresentable outer border is rejected");
    Check(rejected.spacing == 123, "failed generation does not mutate output");

    const auto minimum = (std::numeric_limits<std::int64_t>::min)();
    Check(generator.TryGenerateMacroRegion(
        world::GridAt({ minimum, minimum }, world::kMacroRegionSize), rejected),
        "minimum int64 macro block is representable");
}

void TestSamples()
{
    const world::TerrainGenerator generator;
    const world::WorldPosition positions[] = {
        { 0, 0 }, { -1, -1 }, { 65535, 65535 }, { 65536, 65536 },
        { -65536, -65536 }, { 17825792, -9437184 },
        { (std::numeric_limits<std::int64_t>::max)(),
            (std::numeric_limits<std::int64_t>::min)() }
    };
    std::uint64_t fingerprints[sizeof(positions) / sizeof(positions[0])] = {};
    for (std::size_t i = 0; i < sizeof(positions) / sizeof(positions[0]); ++i)
    {
        const world::TerrainSample sample = generator.Sample(positions[i]);
        fingerprints[i] = Fingerprint(sample);
        Check(sample.temperature >= 0.0f && sample.temperature <= 1.0f,
            "temperature is normalized");
        Check(sample.moisture >= 0.0f && sample.moisture <= 1.0f,
            "moisture is normalized");
        Check(sample.resources >= 0.0f && sample.resources <= 1.0f,
            "resources are normalized");
        Check(sample.hazard >= 0.0f && sample.hazard <= 1.0f,
            "hazard is normalized");
        Check(sample.ocean == (sample.elevationMeters <= 0.0f),
            "ocean follows sea level");
        Check(!sample.river || !sample.ocean, "river is not ocean");
    }

    for (std::size_t i = sizeof(positions) / sizeof(positions[0]); i-- > 0;)
        Check(fingerprints[i] == Fingerprint(generator.Sample(positions[i])),
            "generation order does not change samples");

    const world::TerrainGenerator differentSeed(world::kWorldSeed + 1);
    Check(Fingerprint(generator.Sample({ 12345, -67890 }))
        != Fingerprint(differentSeed.Sample({ 12345, -67890 })),
        "world seed changes terrain");
    const world::TerrainGenerator differentVersion(world::kWorldSeed,
        world::kTerrainGeneratorVersion + 1);
    Check(Fingerprint(generator.Sample({ 12345, -67890 }))
        != Fingerprint(differentVersion.Sample({ 12345, -67890 })),
        "generator version changes terrain");

    const auto worker = [&generator]()
    {
        world::TerrainBlock block;
        return generator.TryGenerateMacroRegion({ -2, 1 }, block)
            ? Fingerprint(block) : 0ULL;
    };
    auto first = std::async(std::launch::async, worker);
    auto second = std::async(std::launch::async, worker);
    const std::uint64_t firstFingerprint = first.get();
    const std::uint64_t secondFingerprint = second.get();
    Check(firstFingerprint == secondFingerprint && firstFingerprint != 0,
        "parallel generation is deterministic");
}
}

int main()
{
    TestBoundaries();
    TestSamples();
    if (failures == 0)
        std::cout << "Terrain tests passed.\n";
    return failures == 0 ? 0 : 1;
}
