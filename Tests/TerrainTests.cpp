#include <cmath>
#include <cstdint>
#include <cstring>
#include <future>
#include <initializer_list>
#include <iostream>
#include <limits>

#include "../SimpleGame/World/Terrain.h"
#include "../SimpleGame/World/TerrainRenderMath.h"
#include "../SimpleGame/World/TerrainSurvey.h"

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
        sample.hazard, sample.humanImpact, sample.erosion, sample.peaksAndValleys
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
        const auto shape = generator.SampleShapeFields(world::TerrainCellCenter(positions[i]));
        Check(sample.elevationMeters == world::TerraceTerrainHeight(world::EvaluateTerrainHeight(shape), generator.WaterLevel()),
            "authoritative height uses the fixed cell's terraced shape controls");
        Check(sample.elevationMeters == generator.ElevationAt(positions[i])
            && std::fabs(sample.elevationMeters) < generator.ElevationMagnitudeBound(),
            "lightweight elevation query matches the full sample and visibility envelope");
        Check(sample.erosion >= 0.0f && sample.erosion <= 1.0f
            && sample.peaksAndValleys >= -1.0f && sample.peaksAndValleys <= 1.0f,
            "shape fields stay in their specified ranges");
        Check(!sample.river, "new terrain never labels unrelated noise contours as rivers");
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

void TestShapeRules()
{
    world::TerrainShapeFields shape;
    shape.continentalness = -0.6f;
    Check(world::EvaluateTerrainHeight(shape) < 0.0f, "offshore controls produce submerged ground");
    shape.continentalness = 0.6f;
    shape.peaksAndValleys = 1.0f;
    shape.erosion = 0.0f;
    const float mountain = world::EvaluateTerrainHeight(shape);
    shape.erosion = 1.0f;
    const float plain = world::EvaluateTerrainHeight(shape);
    Check(mountain - plain > 600.0f, "erosion suppresses mountain relief instead of choosing a region label");
    shape.erosion = 0.0f;
    shape.peaksAndValleys = -1.0f;
    Check(world::EvaluateTerrainHeight(shape) < plain, "valley controls lower inland terrain");
    // Sweep control-space joins directly, not only random world coordinates.
    for (float continent : { -0.45f, -0.18f, 0.05f, 0.32f, 0.40f })
    {
        shape.continentalness = continent - 0.00001f;
        const float before = world::EvaluateTerrainHeight(shape);
        shape.continentalness = continent + 0.00001f;
        Check(std::fabs(world::EvaluateTerrainHeight(shape) - before) < 0.1f,
            "continental curve and inland transitions have no height steps");
    }
    world::TerrainParameters shifted;
    shifted.seaLevelMeters = 100.0f;
    Check(std::fabs(world::EvaluateTerrainHeight(shape, shifted)
        - world::EvaluateTerrainHeight(shape) - 100.0f) < 0.001f,
        "sea level consistently translates generated height");
}

void TestSurfaceAndRendering()
{
    const world::TerrainGenerator terrain;
    world::TerrainSurface surface;
    Check(terrain.TrySurface({ -1, 1 }, surface)
        && surface.elevationMeters == terrain.ElevationAt({ -1, 1 })
        && std::isfinite(surface.slopeX) && std::isfinite(surface.slopeZ),
        "surface query exposes finite slopes and authoritative height");
    surface.elevationMeters = 123;
    Check(!terrain.TrySurface({ (std::numeric_limits<std::int64_t>::max)(), 0 }, surface)
        && surface.elevationMeters == 123, "overflowing probes never publish partial surface data");
    Check(world::TerrainHeight(5000, 1000) == 4000, "rendered height has no compression");
    Check(world::TerrainHeight(5000, 1000) - world::TerrainHeight(1200, 1000)
        == world::TerrainHeight(5000, 1500) - world::TerrainHeight(1200, 1500),
        "camera reference cannot distort terrain shape");
    const world::ScreenPoint visible[] = { { -10, -10 }, { 10, -10 }, { 10, 10 }, { -10, 10 } };
    const world::ScreenPoint hidden[] = { { 500, 500 }, { 520, 500 }, { 520, 520 }, { 500, 520 } };
    Check(world::TerrainQuadVisible(visible, 800) && !world::TerrainQuadVisible(hidden, 800),
        "batch upload excludes offscreen quads");
    Check(world::TerrainDepth(20, 30, -10, 1000) > world::TerrainDepth(10, 20, 0, 1000),
        "farther surface on the same screen ray has greater depth");
    Check(world::TerrainQuadHeight(0, 100, 200, 40, 0.8f, 0.2f) == 100.0f
        && world::TerrainQuadHeight(0, 100, 200, 40, 0.2f, 0.8f) == 64.0f,
        "camera follows the same two triangles as the rendered mesh");
    // A cached patch rejected by the padded view must never enter the actual
    // view while the camera/reference move within the cache cell bounds.
    for (float height : { -1600.0f, -100.0f, 0.0f, 800.0f, 1600.0f })
    for (int x = -40; x <= 40; ++x) for (int z = -40; z <= 40; ++z)
    {
        world::ScreenPoint candidate[4], moved[4];
        constexpr int xs[] = { 0, 1, 1, 0 }, zs[] = { 0, 0, 1, 1 };
        for (int i = 0; i < 4; ++i)
        {
            candidate[i] = world::ProjectElevated((x + xs[i]) * 64.0f, (z + zs[i]) * 64.0f, height, 0.5f);
            moved[i] = world::ProjectElevated((x + xs[i]) * 64.0f - 127, (z + zs[i]) * 64.0f - 127,
                height - 80, 0.5f);
        }
        Check(!world::TerrainQuadVisible(moved, 800) || world::TerrainQuadVisible(candidate, 800 + 256 + 80),
            "cache padding retains elevated quads for the full camera cell");
    }
    const auto landmarks = world::SurveyTerrain(terrain);
    const auto repeated = world::SurveyTerrain(terrain);
    for (std::size_t i = 0; i < landmarks.size(); ++i)
    {
        Check(landmarks[i].found, "default seed contains every survey category");
        Check(landmarks[i].position.x == repeated[i].position.x && landmarks[i].position.z == repeated[i].position.z,
            "landmark survey is deterministic");
        std::cout << "Landmark " << i << " | " << landmarks[i].position.x << ',' << landmarks[i].position.z
            << " | elevation " << terrain.ElevationAt(landmarks[i].position) << '\n';
    }
}

void TestTerraces()
{
    const world::TerrainGenerator stepped;
    const world::TerrainGenerator smooth(world::kWorldSeed, world::kShapedTerrainVersion);
    Check(world::TerraceTerrainHeight(23.99f, 0) == 0 && world::TerraceTerrainHeight(24, 0) == 24
        && world::TerraceTerrainHeight(-0.01f, 0) == -24,
        "terrace thresholds floor correctly above and below sea level");
    const auto landmark = world::SurveyTerrain(stepped)[1];
    const auto base = world::TerrainCellCenter(landmark.position);
    int walls = 0;
    for (int z = -16; z <= 16; ++z) for (int x = -16; x <= 16; ++x)
    {
        const world::WorldPosition p = { base.x + x * world::kTerrainCellMeters, base.z + z * world::kTerrainCellMeters };
        const float height = stepped.ElevationAt(p);
        Check(height == world::TerraceTerrainHeight(smooth.ElevationAt(p), stepped.WaterLevel()),
            "version 4 retains version 3 source shape before terracing");
        Check(stepped.ElevationAt({ p.x - 15, p.z - 15 }) == height
            && stepped.ElevationAt({ p.x + 15, p.z + 15 }) == height,
            "every point inside a world cell shares one flat top");
        const float neighbour = stepped.ElevationAt({ p.x + world::kTerrainCellMeters, p.z });
        Check(std::fmod(std::fabs(neighbour - height), world::kTerrainStepMeters) == 0,
            "neighbour height differences are whole terrace steps");
        if (neighbour != height)
        {
            ++walls;
            const auto wall = world::TerrainStepWall(32, 0, 32, 32, height, neighbour);
            Check(wall[0].x == wall[3].x && wall[0].z == wall[3].z && wall[1].x == wall[2].x
                && wall[1].z == wall[2].z && wall[2].height - wall[0].height == std::fabs(height - neighbour),
                "shared boundary wall is vertical and spans the full height difference");
        }
    }
    Check(walls > 0, "actual mountain terrain contains vertical terrace boundaries");
    Check(world::TerrainCellCenter({ -1, -1 }).x == -16 && world::TerrainCellCenter({ 0, 0 }).x == 16,
        "fixed terrain cells join correctly across negative coordinates");
    std::cout << "Terrace test wall edges: " << walls << '\n';
}
}

int main()
{
    TestBoundaries();
    TestSamples();
    TestShapeRules();
    TestSurfaceAndRendering();
    TestTerraces();
    if (failures == 0)
        std::cout << "Terrain tests passed.\n";
    return failures == 0 ? 0 : 1;
}
