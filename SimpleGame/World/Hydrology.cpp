#include "Hydrology.h"
#include "LakeTopology.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace world
{
namespace
{
HydrologyResult Failure(HydrologyStatus status, const char* message)
{
    HydrologyResult result; result.status = status; result.message = message; return result;
}
bool Canceled(const std::atomic_bool* cancel) { return cancel && cancel->load(std::memory_order_relaxed); }

template<class Function>
void Neighbors(HydrologyIndex index, std::size_t width, std::size_t height, Function function)
{
    const auto x = static_cast<std::int64_t>(index % width), z = static_cast<std::int64_t>(index / width);
    for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx)
    {
        if (dx == 0 && dz == 0) continue;
        const auto nx = x + dx, nz = z + dz;
        if (nx >= 0 && nz >= 0 && nx < static_cast<std::int64_t>(width) && nz < static_cast<std::int64_t>(height))
            function(static_cast<HydrologyIndex>(nz * width + nx));
    }
}
struct FloodItem { double height; HydrologyIndex cell; };
struct FloodLater
{
    bool operator()(const FloodItem& a, const FloodItem& b) const
    { return a.height != b.height ? a.height > b.height : a.cell > b.cell; }
};
}

double PotentialLake::AreaAt(double waterHeight) const
{
    if (!std::isfinite(waterHeight) || sortedGround.empty()) return 0;
    const auto end = std::lower_bound(sortedGround.begin(), sortedGround.end(), (std::min)(waterHeight, spillHeight));
    return static_cast<double>(end - sortedGround.begin()) * cellArea;
}
double PotentialLake::CapacityAt(double waterHeight) const
{
    if (!std::isfinite(waterHeight) || sortedGround.empty()) return 0;
    const double level = (std::min)(waterHeight, spillHeight);
    const auto count = static_cast<std::size_t>(std::lower_bound(sortedGround.begin(), sortedGround.end(), level) - sortedGround.begin());
    // prefixGround is relative to the lowest floor, avoiding large datum cancellation.
    return (std::max)(0.0, (static_cast<double>(count) * (level - sortedGround.front()) - prefixGround[count]) * cellArea);
}

HydrologyResult BuildHydrology(const HydrologyDomain& domain, const std::atomic_bool* cancel)
{
    if (Canceled(cancel)) return Failure(HydrologyStatus::Canceled, "Canceled before analysis");
    if (!domain.width || !domain.height || domain.width > kNoHydrologyCell / domain.height)
        return Failure(HydrologyStatus::InvalidInput, "Invalid or overflowing grid dimensions");
    const auto count = domain.width * domain.height;
    if (count >= kNoHydrologyCell || count > domain.maxCells)
        return Failure(HydrologyStatus::BudgetExceeded, "Analysis cell budget exceeded");
    if (domain.elevations.size() != count || domain.boundary.size() != count
        || !std::isfinite(domain.cellMeters) || domain.cellMeters <= 0
        || !std::isfinite(domain.cellMeters * domain.cellMeters * static_cast<double>(count)))
        return Failure(HydrologyStatus::InvalidInput, "Invalid grid data or cell area");
    GridCoordinate maximum;
    if (!TryAdd(domain.origin.x, static_cast<std::int64_t>(domain.width - 1), maximum.x)
        || !TryAdd(domain.origin.z, static_cast<std::int64_t>(domain.height - 1), maximum.z))
        return Failure(HydrologyStatus::InvalidInput, "Global grid coordinates overflow");
    bool pending = false, hasOutlet = false;
    double lowest = (std::numeric_limits<double>::max)(), highest = std::numeric_limits<double>::lowest();
    for (std::size_t i = 0; i < count; ++i)
    {
        if ((i & 1023) == 0 && Canceled(cancel))
            return Failure(HydrologyStatus::Canceled, "Canceled during input validation");
        const auto boundary = domain.boundary[i];
        if (!std::isfinite(domain.elevations[i]))
            return Failure(HydrologyStatus::InvalidInput, "Non-finite elevation");
        lowest = (std::min)(lowest, domain.elevations[i]); highest = (std::max)(highest, domain.elevations[i]);
        const bool edge = i % domain.width == 0 || i % domain.width + 1 == domain.width
            || i / domain.width == 0 || i / domain.width + 1 == domain.height;
        switch (boundary)
        {
        case HydrologyBoundary::Interior: if (edge) pending = true; break;
        case HydrologyBoundary::Unknown: pending = true; break;
        case HydrologyBoundary::Divide:
            if (!edge) return Failure(HydrologyStatus::InvalidInput, "Divide declarations must be on domain boundary");
            break;
        case HydrologyBoundary::Outlet:
        case HydrologyBoundary::SeaOutlet:
        case HydrologyBoundary::ClosedBasin: hasOutlet = true; break;
        default: return Failure(HydrologyStatus::InvalidInput, "Invalid boundary declaration");
        }
    }
    if (!std::isfinite((highest - lowest) * domain.cellMeters * domain.cellMeters * static_cast<double>(count)))
        return Failure(HydrologyStatus::InvalidInput, "Elevation range exceeds storage numeric range");
    if (pending || !hasOutlet)
        return Failure(HydrologyStatus::PendingBoundary, "Unresolved boundary or no confirmed terminal outlet");

    HydrologyResult result;
    result.width = domain.width; result.height = domain.height; result.origin = domain.origin;
    result.cellMeters = domain.cellMeters;
    result.cells.resize(count); result.drainageOrder.reserve(count);
    std::vector<std::uint8_t> visited(count, 0);
    std::priority_queue<FloodItem, std::vector<FloodItem>, FloodLater> frontier;
    for (HydrologyIndex i = 0; i < count; ++i)
    {
        auto& cell = result.cells[i]; cell.groundHeight = domain.elevations[i]; cell.boundary = domain.boundary[i];
        if (!IsHydrologyTerminal(domain.boundary[i])) continue;
        cell.drainageHeight = cell.groundHeight; cell.outlet = i;
        visited[i] = 1; frontier.push({ cell.drainageHeight, i });
    }
    // Priority-Flood with explicit seeds. Parent discovery order resolves equal-height flats
    // without epsilon terrain changes. Heights are minimax escape elevations, not new ground.
    while (!frontier.empty())
    {
        if (Canceled(cancel)) return Failure(HydrologyStatus::Canceled, "Canceled during drainage analysis");
        const auto item = frontier.top(); frontier.pop();
        auto& current = result.cells[item.cell];
        current.order = static_cast<HydrologyIndex>(result.drainageOrder.size());
        result.drainageOrder.push_back(item.cell);
        Neighbors(item.cell, domain.width, domain.height, [&](HydrologyIndex next)
        {
            if (visited[next]) return;
            visited[next] = 1;
            auto& target = result.cells[next];
            target.drainageHeight = (std::max)(target.groundHeight, current.drainageHeight);
            target.downstream = item.cell; target.outlet = current.outlet;
            frontier.push({ target.drainageHeight, next });
        });
    }

    // Prefer the steepest strictly lower filled neighbor; discovery parents are the
    // deterministic fallback on flats. Every chosen receiver has an earlier order.
    for (const auto index : result.drainageOrder)
    {
        if ((index & 1023) == 0 && Canceled(cancel))
            return Failure(HydrologyStatus::Canceled, "Canceled during receiver selection");
        auto& cell = result.cells[index];
        if (cell.downstream == kNoHydrologyCell) continue;
        double bestSlope = 0;
        Neighbors(index, domain.width, domain.height, [&](HydrologyIndex next)
        {
            const auto& receiver = result.cells[next];
            if (receiver.order >= cell.order) return;
            const bool diagonal = next % domain.width != index % domain.width && next / domain.width != index / domain.width;
            const double slope = (cell.drainageHeight - receiver.drainageHeight) / (diagonal ? 1.4142135623730951 : 1.0);
            if (slope > bestSlope) { bestSlope = slope; cell.downstream = next; }
        });
        // A later diagonal may cross an already fixed diagonal through the same
        // square. Its cardinal alternative is the earlier edge's receiver.
        const auto x = index % domain.width, z = index / domain.width;
        const auto rx = cell.downstream % domain.width, rz = cell.downstream / domain.width;
        if (x != rx && z != rz)
        {
            const auto a = static_cast<HydrologyIndex>(z * domain.width + rx);
            const auto b = static_cast<HydrologyIndex>(rz * domain.width + x);
            if (result.cells[a].order < cell.order && result.cells[a].downstream == b) cell.downstream = b;
            else if (result.cells[b].order < cell.order && result.cells[b].downstream == a) cell.downstream = a;
        }
        cell.outlet = result.cells[cell.downstream].outlet;
    }

    // Top-level potential flooded components. Lower-water connectivity is retained
    // separately by the subsequent depression hierarchy build.
    std::vector<HydrologyIndex> work;
    for (HydrologyIndex start = 0; start < count; ++start)
    {
        if (Canceled(cancel)) return Failure(HydrologyStatus::Canceled, "Canceled during lake analysis");
        auto& first = result.cells[start];
        if (first.lake != kNoHydrologyCell || first.drainageHeight <= first.groundHeight) continue;
        const auto lakeIndex = static_cast<HydrologyIndex>(result.lakes.size());
        PotentialLake lake; lake.id = start; lake.spillHeight = first.drainageHeight;
        lake.cellArea = domain.cellMeters * domain.cellMeters;
        work.clear(); work.push_back(start); first.lake = lakeIndex;
        for (std::size_t cursor = 0; cursor < work.size(); ++cursor)
        {
            if ((cursor & 1023) == 0 && Canceled(cancel))
                return Failure(HydrologyStatus::Canceled, "Canceled during lake footprint analysis");
            const auto index = work[cursor]; lake.cells.push_back(index);
            lake.sortedGround.push_back(result.cells[index].groundHeight);
            Neighbors(index, domain.width, domain.height, [&](HydrologyIndex next)
            {
                auto& candidate = result.cells[next];
                if (candidate.lake == kNoHydrologyCell && candidate.groundHeight < candidate.drainageHeight
                    && candidate.drainageHeight == lake.spillHeight)
                { candidate.lake = lakeIndex; work.push_back(next); }
            });
        }
        for (const auto index : lake.cells)
        {
            const auto receiver = result.cells[index].downstream;
            if (receiver == kNoHydrologyCell || result.cells[receiver].lake == lakeIndex) continue;
            if (lake.spillInside == kNoHydrologyCell || result.cells[index].order < result.cells[lake.spillInside].order)
            { lake.spillInside = index; lake.spillOutside = receiver; }
        }
        if (lake.spillInside == kNoHydrologyCell)
            return Failure(HydrologyStatus::InvalidInput, "Potential lake has no drainage connection");
        std::sort(lake.sortedGround.begin(), lake.sortedGround.end());
        lake.prefixGround.reserve(lake.cells.size() + 1); lake.prefixGround.push_back(0);
        for (const double ground : lake.sortedGround)
            lake.prefixGround.push_back(lake.prefixGround.back() + (ground - lake.sortedGround.front()));
        if (!std::isfinite(lake.CapacityAt(lake.spillHeight)))
            return Failure(HydrologyStatus::InvalidInput, "Lake capacity exceeds numeric range");
        result.lakes.push_back(std::move(lake));
    }
    if (!BuildLakeTopology(result, cancel))
        return Failure(Canceled(cancel) ? HydrologyStatus::Canceled : HydrologyStatus::InvalidInput,
            "Lake topology was canceled or failed its connectivity invariants");
    result.status = HydrologyStatus::Ready;
    result.message = "Drainage and potential lake footprints ready; no water balance solved";
    return result;
}
}
