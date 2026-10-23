#include <iostream>
#include <set>
#include <utility>

#include "../SimpleGame/World/TransportBackbone.h"

int main()
{
    int failures = 0;
    const auto check = [&failures](bool success, const char* message)
    { if (!success) { std::cerr << message << '\n'; ++failures; } };
    std::set<std::uint64_t> ids;
    for (std::int64_t z = -5; z <= 5; ++z)
    {
        for (std::int64_t x = -5; x <= 5; ++x)
        {
            world::TransportJunction first, second;
            check(world::TryMakeTransportJunction({ x, z }, world::kWorldSeed, 15, first)
                && world::TryMakeTransportJunction({ x, z }, world::kWorldSeed, 15, second),
                "junction generation failed");
            check(first.id == second.id && first.position.x == second.position.x
                && first.position.z == second.position.z, "junction is not deterministic");
            const auto owner = world::GridAt(first.position, world::kBackboneCellMeters);
            check(owner.x == x && owner.z == z, "junction escaped its owning cell");
            check(ids.insert(first.id).second, "junction ID collision");
            const auto neighbors = world::TransportBackboneNeighbors({ x, z });
            check(neighbors.size() == 4, "interior junction lacks a cardinal neighbor");
            for (const auto neighbor : neighbors)
            {
                bool reciprocal = false;
                for (const auto reverse : world::TransportBackboneNeighbors(neighbor))
                    reciprocal |= reverse.x == x && reverse.z == z;
                check(reciprocal, "backbone adjacency is not reciprocal");
            }
        }
    }
    constexpr auto minimum = (std::numeric_limits<std::int64_t>::min)()
        / world::kBackboneCellMeters;
    constexpr auto maximum = (std::numeric_limits<std::int64_t>::max)()
        / world::kBackboneCellMeters;
    world::TransportJunction edge;
    check(world::TryMakeTransportJunction({ minimum, maximum }, 42, 15, edge),
        "signed world edge rejected");
    check(world::TransportBackboneNeighbors({ minimum, maximum }).size() == 2,
        "world corner did not clip neighbors");
    edge.id = 123;
    check(!world::TryMakeTransportJunction({ minimum - 1, maximum }, 42, 15, edge)
        && edge.id == 123, "failed junction generation modified output");
    if (failures == 0)
        std::cout << "Transport backbone tests passed.\n";
    return failures == 0 ? 0 : 1;
}
