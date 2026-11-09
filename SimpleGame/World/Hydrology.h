#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "WorldCoordinates.h"

namespace world
{
constexpr std::uint32_t kHydrologyVersion = 2;
using HydrologyIndex = std::uint32_t;
constexpr HydrologyIndex kNoHydrologyCell = UINT32_MAX;

// These declarations describe the OUTSIDE of the sampled rectangle.
// Interior on an edge is unresolved, never an implicit ocean outlet.
enum class HydrologyBoundary : std::uint8_t
{
    Interior, Divide, Outlet, Unknown,
    SeaOutlet, ClosedBasin // Confirmed sea exit or inland terminal, independent of sea discovery.
};
inline bool IsHydrologyTerminal(HydrologyBoundary boundary)
{
    return boundary == HydrologyBoundary::Outlet || boundary == HydrologyBoundary::SeaOutlet
        || boundary == HydrologyBoundary::ClosedBasin;
}
enum class HydrologyStatus { Ready, PendingBoundary, InvalidInput, BudgetExceeded, Canceled };

struct HydrologyDomain
{
    std::size_t width = 0, height = 0;
    GridCoordinate origin{}; // Global analysis-cell coordinates, not meters.
    double cellMeters = 256;
    std::vector<double> elevations;
    std::vector<HydrologyBoundary> boundary;
    std::size_t maxCells = 1048576;
};

struct DrainageCell
{
    double groundHeight = 0, drainageHeight = 0;
    HydrologyIndex downstream = kNoHydrologyCell;
    HydrologyIndex outlet = kNoHydrologyCell;
    HydrologyIndex order = kNoHydrologyCell;
    HydrologyIndex lake = kNoHydrologyCell;
    HydrologyIndex depression = kNoHydrologyCell, flowNode = kNoHydrologyCell;
    HydrologyBoundary boundary = HydrologyBoundary::Interior;
};

// Potential inundation footprint at the external spill level, NOT an actual lake.
// Actual water level still requires a water balance; hierarchyRoot describes lower-water connectivity.
struct PotentialLake
{
    HydrologyIndex id = kNoHydrologyCell; // Minimum domain-local row-major cell in footprint.
    HydrologyIndex spillInside = kNoHydrologyCell, spillOutside = kNoHydrologyCell;
    double spillHeight = 0, cellArea = 0;
    HydrologyIndex hierarchyRoot = kNoHydrologyCell;
    std::vector<HydrologyIndex> cells;
    std::vector<double> sortedGround, prefixGround; // Prefix has n+1 entries.
    double CapacityAt(double waterHeight) const; // m^3, clipped to spillHeight.
    double AreaAt(double waterHeight) const; // m^2, strictly submerged cells.
};

struct DepressionNode
{
    HydrologyIndex lake = kNoHydrologyCell, parent = kNoHydrologyCell;
    HydrologyIndex spillInside = kNoHydrologyCell, spillOutside = kNoHydrologyCell;
    double activationHeight = 0, spillHeight = 0, capacityAtSpill = 0;
    double capacityAtActivation = 0; // Filled children; subtract from total to avoid counting their storage twice.
    std::size_t subtreeCells = 0;
    double relativeGroundSum = 0; // Relative to this potential lake's minimum floor.
    std::vector<HydrologyIndex> children, ownCells;
};
struct HydrologyFlowNode
{
    // One dry cell OR one collapsed potential lake. Index is downstream-first order.
    HydrologyIndex cell = kNoHydrologyCell, lake = kNoHydrologyCell;
    HydrologyIndex downstream = kNoHydrologyCell;
};

struct HydrologyResult
{
    HydrologyStatus status = HydrologyStatus::InvalidInput;
    std::string message;
    std::size_t width = 0, height = 0;
    GridCoordinate origin{};
    double cellMeters = 0;
    std::vector<DrainageCell> cells;
    // Downstream precedes upstream. Reverse this for later flow accumulation.
    std::vector<HydrologyIndex> drainageOrder;
    std::vector<PotentialLake> lakes;
    std::vector<DepressionNode> depressions; // Children precede parents; not actual filled lakes.
    std::vector<HydrologyFlowNode> flowGraph;
};

// Pure CPU analysis. No implicit boundary outlets, terrain edits, flow or rendering.
HydrologyResult BuildHydrology(const HydrologyDomain& domain, const std::atomic_bool* cancel = nullptr);
}
