#pragma once

#include <vector>

#include "WorldSeed.h"

namespace world
{
// Subtract in the unsigned domain before converting to double. Converting
// absolute int64 positions first loses short distances near the world edge.
inline double TransportCoordinateDelta(std::int64_t from, std::int64_t to)
{
    return to >= from
        ? static_cast<double>(static_cast<std::uint64_t>(to) - static_cast<std::uint64_t>(from))
        : -static_cast<double>(static_cast<std::uint64_t>(from) - static_cast<std::uint64_t>(to));
}

// Logical routing waypoints, never settlements, buildings or population.
// Terrain routing decides whether incident segments are roads, bridges or sea lanes.
struct TransportJunction
{
    std::uint64_t id = 0;
    GridCoordinate cell;
    WorldPosition position;
};

constexpr std::int64_t kBackboneCellMacroRegions = 32;
constexpr std::int64_t kBackboneCellMeters = kBackboneCellMacroRegions * kMacroRegionSize;
static_assert((kBackboneCellMeters & (kBackboneCellMeters - 1)) == 0,
    "Backbone cells must exactly partition the signed world-coordinate domain.");

inline bool TryMakeTransportJunction(GridCoordinate cell, std::uint64_t seed,
    std::uint32_t version, TransportJunction& output)
{
    constexpr auto minimumCell = (std::numeric_limits<std::int64_t>::min)()
        / kBackboneCellMeters;
    constexpr auto maximumCell = (std::numeric_limits<std::int64_t>::max)()
        / kBackboneCellMeters;
    if (cell.x < minimumCell || cell.x > maximumCell
        || cell.z < minimumCell || cell.z > maximumCell)
        return false;
    TransportJunction junction;
    junction.cell = cell;
    junction.id = StableId(seed, SeedCategory::Transport, cell,
        0x4241434B424F4E45ULL, version);
    DeterministicRandom random(junction.id);
    const auto offsetX = kBackboneCellMeters / 4
        + static_cast<std::int64_t>(random.Bounded(kBackboneCellMeters / 2));
    const auto offsetZ = kBackboneCellMeters / 4
        + static_cast<std::int64_t>(random.Bounded(kBackboneCellMeters / 2));
    junction.position = { cell.x * kBackboneCellMeters + offsetX,
        cell.z * kBackboneCellMeters + offsetZ };
    output = junction;
    return true;
}

inline std::vector<GridCoordinate> TransportBackboneNeighbors(GridCoordinate cell)
{
    std::vector<GridCoordinate> result;
    constexpr std::int64_t directions[][2] = {
        { -1, 0 }, { 0, -1 }, { 0, 1 }, { 1, 0 }
    };
    for (const auto& direction : directions)
    {
        GridCoordinate neighbor;
        TransportJunction probe;
        if (TryAdd(cell.x, direction[0], neighbor.x)
            && TryAdd(cell.z, direction[1], neighbor.z)
            && TryMakeTransportJunction(neighbor, 0, 0, probe))
            result.push_back(neighbor);
    }
    return result;
}
}
