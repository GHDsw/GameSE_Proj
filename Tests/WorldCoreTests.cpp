#include <cstdint>
#include <cmath>
#include <iostream>
#include <initializer_list>
#include <limits>
#include <map>
#include <vector>

#include "../SimpleGame/World/WorldSeed.h"
#include "../SimpleGame/World/ViewProjection.h"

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

void CheckTileEdges(std::int64_t size)
{
    const std::int64_t edges[] = { -2 * size, -size, 0, size, 2 * size };
    for (std::int64_t edge : edges)
    {
        for (std::int64_t delta : { -1LL, 0LL, 1LL })
        {
            const std::int64_t value = edge + delta;
            const std::int64_t tile = world::FloorDiv(value, size);
            const std::int64_t offset = world::FloorMod(value, size);
            Check(offset >= 0 && offset < size, "tile offset is normalized");
            Check(tile * size + offset == value, "tile and offset reconstruct position");
        }
    }

    // Both axes, including all four corners of each tile boundary.
    for (std::int64_t x : { -size - 1, -size, -size + 1, size - 1, size, size + 1 })
    {
        for (std::int64_t z : { -size - 1, -size, -size + 1, size - 1, size, size + 1 })
        {
            const world::GridCoordinate coordinate = world::GridAt({ x, z }, size);
            Check(coordinate.x == world::FloorDiv(x, size), "x tile boundary");
            Check(coordinate.z == world::FloorDiv(z, size), "z tile boundary");
        }
    }
}

void TestCoordinates()
{
    CheckTileEdges(world::kChunkSize);
    CheckTileEdges(world::kSectorSize);
    CheckTileEdges(world::kRegionSize);
    CheckTileEdges(world::kMacroRegionSize);

    const world::Address negativeAddress = world::AddressAt({ -1, -1 });
    Check(negativeAddress.chunk.x == -1 && negativeAddress.sector.x == -1
        && negativeAddress.region.z == -1 && negativeAddress.macroRegion.z == -1,
        "negative world position belongs to negative tiles at every level");

    const auto minimum = (std::numeric_limits<std::int64_t>::min)();
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    for (std::int64_t value : { minimum, minimum + 1, maximum - 1, maximum })
    {
        const auto tile = world::FloorDiv(value, world::kChunkSize);
        const auto offset = world::FloorMod(value, world::kChunkSize);
        Check(tile * world::kChunkSize + offset == value, "int64 edge reconstruction");
    }

    world::WorldPosition result = { 17, 23 };
    Check(!world::TryMove({ maximum, 0 }, 1, 0, result), "overflow move rejected");
    Check(result.x == 17 && result.z == 23, "failed move does not mutate result");
    Check(world::TryMove({ -1, -1 }, 1, 1, result)
        && result.x == 0 && result.z == 0, "valid move accepted");
}

void TestFloatingOrigin()
{
    world::FloatingOrigin origin;
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    const auto minimum = (std::numeric_limits<std::int64_t>::min)();
    float x = 0.0f;
    float z = 0.0f;

    origin.Rebase({ maximum, minimum });
    Check(origin.TryToLocal({ maximum, minimum }, x, z), "limit position is local");
    Check(x == static_cast<float>(world::FloorMod(maximum, world::kChunkSize))
        && z == 0.0f, "limit local displacement is exact");
    Check(!origin.TryToLocal({ minimum, maximum }, x, z), "distant position is culled");

    origin.Rebase({ -1, -129 });
    Check(origin.Anchor().x == -128 && origin.Anchor().z == -256,
        "negative rebase is chunk aligned");
    Check(origin.TryToLocal({ -1, -129 }, x, z) && x == 127.0f && z == 127.0f,
        "negative local position is exact");
}

void TestDeterminism()
{
    const world::GridCoordinate coordinate = { -19, 42 };
    const auto seed = world::DeriveSeed(world::kWorldSeed,
        world::SeedCategory::Terrain, coordinate);
    Check(seed == world::DeriveSeed(world::kWorldSeed,
        world::SeedCategory::Terrain, coordinate), "same input has same seed");
    Check(seed != world::DeriveSeed(world::kWorldSeed,
        world::SeedCategory::CitySiting, coordinate), "categories have separate seeds");
    Check(seed != world::DeriveSeed(world::kWorldSeed,
        world::SeedCategory::Terrain, coordinate, world::kGeneratorVersion + 1),
        "generator version changes seed");
    Check(seed != world::DeriveSeed(world::kWorldSeed,
        world::SeedCategory::Terrain, { 42, -19 }), "coordinate order matters");

    world::DeterministicRandom first(seed);
    world::DeterministicRandom second(seed);
    for (int i = 0; i < 1000; ++i)
    {
        Check(first.Next() == second.Next(), "PRNG replay matches");
        Check(first.Bounded(17) == second.Bounded(17), "bounded PRNG replay matches");
    }

    const std::vector<world::GridCoordinate> coordinates = {
        { 0, 0 }, { -1, -1 }, { 1234, -5678 }, { 9, 10 }
    };
    std::map<std::int64_t, std::uint64_t> forward;
    for (const auto& item : coordinates)
        forward[item.x] = world::StableId(world::kWorldSeed,
            world::SeedCategory::CitySiting, item, 3);
    for (auto it = coordinates.rbegin(); it != coordinates.rend(); ++it)
    {
        Check(forward[it->x] == world::StableId(world::kWorldSeed,
            world::SeedCategory::CitySiting, *it, 3), "generation order is irrelevant");
    }
    Check(world::StableId(world::kWorldSeed, world::SeedCategory::CitySiting,
        coordinate, 3) != world::StableId(world::kWorldSeed,
        world::SeedCategory::CitySiting, coordinate, 4), "feature key changes stable ID");
}

void TestQuarterView()
{
    const world::ScreenPoint center = world::ProjectGround(0.0f, 0.0f, 4.0f);
    Check(center.x == 0.0f && center.y == 0.0f, "camera focus projects to center");

    const world::ScreenPoint right = world::ProjectGround(1.0f, -1.0f, 4.0f);
    const world::ScreenPoint up = world::ProjectGround(1.0f, 1.0f, 4.0f);
    Check(right.x > 0.0f && right.y == 0.0f, "right input projects right");
    Check(up.x == 0.0f && up.y > 0.0f, "up input projects up");
    const world::ScreenPoint elevated = world::ProjectElevated(0.0f, 0.0f, 5.0f, 4.0f);
    Check(elevated.x == 0.0f && elevated.y == 20.0f,
        "height is projected vertically without changing ground coordinates");

    for (world::GroundOffset ground : {
        world::GroundOffset{ 123.0f, -45.0f },
        world::GroundOffset{ -128.0f, -128.0f },
        world::GroundOffset{ 0.0f, 327.0f } })
    {
        const world::ScreenPoint screen = world::ProjectGround(
            ground.x, ground.z, 4.0f);
        const world::GroundOffset restored = world::UnprojectGround(screen, 4.0f);
        Check(std::fabs(restored.x - ground.x) < 0.001f
            && std::fabs(restored.z - ground.z) < 0.001f,
            "quarter-view projection round-trips ground coordinates");
    }
}

void TestViewportCulling()
{
    const world::ScreenPoint inside[4] = {
        { -20.0f, -20.0f }, { 20.0f, -20.0f },
        { 20.0f, 20.0f }, { -20.0f, 20.0f }
    };
    Check(world::IntersectsViewport(inside, 800, 800),
        "quad inside viewport remains visible");

    const world::ScreenPoint leftOutside[4] = {
        { -430.0f, -10.0f }, { -410.0f, -10.0f },
        { -410.0f, 10.0f }, { -430.0f, 10.0f }
    };
    Check(!world::IntersectsViewport(leftOutside, 800, 800),
        "quad wholly outside viewport is culled");

    const world::ScreenPoint touchingEdge[4] = {
        { -420.0f, -10.0f }, { -400.0f, -10.0f },
        { -400.0f, 10.0f }, { -420.0f, 10.0f }
    };
    Check(world::IntersectsViewport(touchingEdge, 800, 800),
        "quad touching viewport edge remains visible");

    const world::ScreenPoint crossingViewport[4] = {
        { -600.0f, -10.0f }, { 600.0f, -10.0f },
        { 600.0f, 10.0f }, { -600.0f, 10.0f }
    };
    Check(world::IntersectsViewport(crossingViewport, 800, 800),
        "long road quad crossing viewport is retained");

    const world::ScreenPoint belowViewport[4] = {
        { -10.0f, -510.0f }, { 10.0f, -510.0f },
        { 10.0f, -490.0f }, { -10.0f, -490.0f }
    };
    Check(!world::IntersectsViewport(belowViewport, 800, 800),
        "quad outside vertical viewport is culled");
}
}

int main()
{
    TestCoordinates();
    TestFloatingOrigin();
    TestDeterminism();
    TestQuarterView();
    TestViewportCulling();
    if (failures == 0)
        std::cout << "World core tests passed.\n";
    return failures == 0 ? 0 : 1;
}
