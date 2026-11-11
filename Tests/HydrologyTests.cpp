#include "../SimpleGame/World/Hydrology.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>

namespace
{
int failures = 0;
void Check(bool value, const char* message)
{ if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }
world::HydrologyDomain Domain(std::size_t width, std::size_t height, double elevation = 0)
{
    world::HydrologyDomain domain; domain.width = width; domain.height = height; domain.cellMeters = 2;
    domain.elevations.assign(width * height, elevation);
    domain.boundary.assign(width * height, world::HydrologyBoundary::Interior);
    for (std::size_t i = 0; i < domain.elevations.size(); ++i)
        if (i % width == 0 || i % width + 1 == width || i / width == 0 || i / width + 1 == height)
            domain.boundary[i] = world::HydrologyBoundary::Divide;
    domain.boundary[0] = world::HydrologyBoundary::Outlet;
    return domain;
}
void CheckGraph(const world::HydrologyDomain& domain, const world::HydrologyResult& result)
{
    Check(result.status == world::HydrologyStatus::Ready, "domain becomes ready");
    if (result.status != world::HydrologyStatus::Ready) return;
    Check(result.cells.size() == domain.elevations.size() && result.drainageOrder.size() == result.cells.size(), "all cells analyzed");
    std::vector<bool> seen(result.cells.size(), false);
    for (const auto index : result.drainageOrder)
    {
        Check(index < result.cells.size(), "valid order index");
        if (index >= result.cells.size()) return;
        const auto& cell = result.cells[index];
        Check(!seen[index], "order is a permutation"); seen[index] = true;
        Check(cell.groundHeight == domain.elevations[index], "original ground is preserved");
        Check(cell.drainageHeight >= cell.groundHeight, "escape level never below ground");
        Check(cell.outlet < result.cells.size(), "outlet is valid");
        if (cell.outlet < result.cells.size()) Check(world::IsHydrologyTerminal(domain.boundary[cell.outlet]), "only declared terminals terminate");
        if (cell.downstream == world::kNoHydrologyCell)
            Check(world::IsHydrologyTerminal(domain.boundary[index]) && cell.outlet == index, "only confirmed terminals have no downstream");
        else
        {
            Check(cell.downstream < result.cells.size(), "downstream valid");
            if (cell.downstream >= result.cells.size()) return;
            const auto& receiver = result.cells[cell.downstream];
            Check(receiver.order < cell.order, "strictly decreasing order excludes cycles");
            Check(receiver.drainageHeight <= cell.drainageHeight, "drainage level never rises downstream");
            Check(receiver.outlet == cell.outlet, "outlet labels follow chosen receivers");
            const auto dx = std::abs(static_cast<int>(index % domain.width) - static_cast<int>(cell.downstream % domain.width));
            const auto dz = std::abs(static_cast<int>(index / domain.width) - static_cast<int>(cell.downstream / domain.width));
            if (dx == 1 && dz == 1)
            {
                const auto a = (index / domain.width) * domain.width + cell.downstream % domain.width;
                const auto b = (cell.downstream / domain.width) * domain.width + index % domain.width;
                Check(result.cells[a].downstream != b && result.cells[b].downstream != a,
                    "opposite diagonals never cross inside the same square");
            }
            Check(dx <= 1 && dz <= 1 && dx + dz > 0, "receiver is an eight-connected neighbor");
        }
    }
    for (std::size_t l = 0; l < result.lakes.size(); ++l)
    {
        const auto& lake = result.lakes[l];
        Check(lake.id == *std::min_element(lake.cells.begin(), lake.cells.end()), "lake ID independent of traversal");
        Check(lake.spillInside < result.cells.size() && lake.spillOutside < result.cells.size(), "lake spill link exists");
        Check(result.cells[lake.spillInside].downstream == lake.spillOutside, "spill pair follows drainage graph");
        Check(result.cells[lake.spillOutside].lake != l, "spill leaves potential footprint");
        Check(result.cells[lake.spillOutside].drainageHeight == lake.spillHeight, "spill receiver has matching level");
        double expected = 0;
        for (const auto index : lake.cells)
        {
            Check(result.cells[index].lake == l, "footprint label agrees");
            expected += (lake.spillHeight - domain.elevations[index]) * domain.cellMeters * domain.cellMeters;
        }
        Check(std::abs(lake.CapacityAt(lake.spillHeight) - expected) < 1e-6, "spill storage matches independent volume sum");
        Check(lake.hierarchyRoot < result.depressions.size(), "potential lake has a hierarchy root");
        if (lake.hierarchyRoot < result.depressions.size())
        {
            const auto& root = result.depressions[lake.hierarchyRoot];
            Check(root.parent == world::kNoHydrologyCell && root.subtreeCells == lake.cells.size(), "hierarchy root spans its potential lake");
            Check(std::abs(root.capacityAtSpill - expected) < 1e-6, "hierarchy preserves full potential storage");
        }
    }
    std::vector<int> owners(result.cells.size(), 0);
    for (std::size_t n = 0; n < result.depressions.size(); ++n)
    {
        const auto& node = result.depressions[n];
        Check(node.activationHeight < node.spillHeight, "plateau events create no zero-height hierarchy nodes");
        Check(node.children.empty() || node.children.size() >= 2, "only real merges create parents");
        for (const auto cell : node.ownCells)
        { ++owners[cell]; Check(result.cells[cell].depression == n, "cell points at its unique owning depression"); }
        for (const auto child : node.children)
        {
            Check(child < n && result.depressions[child].parent == n, "children precede parents and link back");
            Check(result.depressions[child].spillHeight == node.activationHeight, "child fills to parent merge saddle");
        }
        Check(node.spillInside < result.cells.size() && node.spillOutside < result.cells.size(), "depression has a real spill pair");
    }
    for (std::size_t i = 0; i < result.cells.size(); ++i)
    {
        Check(owners[i] == (result.cells[i].lake == world::kNoHydrologyCell ? 0 : 1), "footprint cells owned once without ancestor copies");
        Check(result.cells[i].flowNode < result.flowGraph.size(), "every cell belongs to a collapsed flow node");
    }
    for (std::size_t n = 0; n < result.flowGraph.size(); ++n)
        Check(result.flowGraph[n].downstream == world::kNoHydrologyCell || result.flowGraph[n].downstream < n,
            "lake contraction preserves downstream-first acyclic graph");
}
void TestNestedDepressions()
{
    auto domain = Domain(9, 5, 10);
    domain.boundary[0] = world::HydrologyBoundary::Divide;
    domain.boundary[26] = world::HydrologyBoundary::Outlet; domain.elevations[26] = 0;
    const double floors[] = {1, 4, 2, 6, 3, 7, 8};
    for (int x = 1; x <= 7; ++x) domain.elevations[18 + x] = floors[x - 1];
    const auto nested = world::BuildHydrology(domain); CheckGraph(domain, nested);
    Check(nested.lakes.size() == 1 && nested.depressions.size() == 5, "three pools form two nested merges");
    if (nested.depressions.size() != 5) return;
    const auto& root = nested.depressions[nested.lakes[0].hierarchyRoot];
    Check(root.activationHeight == 6 && root.spillHeight == 8 && root.capacityAtSpill == 100, "outer pool has correct saddle and capacity");
    bool first = false, second = false, merged = false;
    for (const auto& node : nested.depressions)
    {
        if (node.children.empty() && node.activationHeight == 1) first = node.spillHeight == 4 && node.capacityAtSpill == 12;
        if (node.children.empty() && node.activationHeight == 2) second = node.spillHeight == 4 && node.capacityAtSpill == 8;
        if (node.activationHeight == 4) merged = node.spillHeight == 6 && node.capacityAtSpill == 44;
    }
    Check(first && second && merged, "inner pools retain independent storage before they merge");
    domain.elevations[22] = 4; // Both saddles now activate at the same level.
    const auto plateau = world::BuildHydrology(domain); CheckGraph(domain, plateau);
    Check(plateau.depressions.size() == 4, "same-height saddles merge atomically");
    if (!plateau.lakes.empty())
        Check(plateau.depressions[plateau.lakes[0].hierarchyRoot].children.size() == 3, "plateau creates one three-way merge");
}
void TestSlopeAndFlat()
{
    auto domain = Domain(7, 6);
    for (std::size_t i = 0; i < domain.elevations.size(); ++i)
        domain.elevations[i] = static_cast<double>(i % domain.width + i / domain.width);
    const auto slope = world::BuildHydrology(domain); CheckGraph(domain, slope);
    Check(slope.lakes.empty(), "monotone slope has no artificial lakes");
    domain.elevations.assign(domain.elevations.size(), 10);
    const auto flat = world::BuildHydrology(domain); CheckGraph(domain, flat);
    Check(flat.lakes.empty(), "flat needs no epsilon height or artificial lake");
    const auto repeated = world::BuildHydrology(domain);
    Check(flat.drainageOrder == repeated.drainageOrder, "flat traversal deterministic");
    for (std::size_t i = 0; i < flat.cells.size(); ++i)
        Check(flat.cells[i].downstream == repeated.cells[i].downstream, "flat receiver deterministic");
}
void TestBowl()
{
    auto domain = Domain(5, 5, 9);
    domain.boundary[0] = world::HydrologyBoundary::Divide;
    domain.boundary[2] = world::HydrologyBoundary::Outlet;
    domain.elevations[2] = 4;
    domain.elevations[7] = 4;
    domain.elevations[11] = 2; domain.elevations[12] = 1; domain.elevations[13] = 2;
    domain.elevations[17] = 3;
    const auto result = world::BuildHydrology(domain); CheckGraph(domain, result);
    Check(result.lakes.size() == 1, "bowl is one potential lake");
    if (result.lakes.empty()) return;
    const auto& lake = result.lakes[0];
    Check(lake.spillHeight == 4, "bowl spills at lowest saddle");
    Check(lake.CapacityAt(0) == 0 && lake.CapacityAt(1) == 0, "water below floor has no volume");
    Check(lake.CapacityAt(2) == 4 && lake.CapacityAt(3) == 16 && lake.CapacityAt(4) == 32, "hypsometry partial storage correct");
    Check(lake.CapacityAt(100) == 32 && lake.AreaAt(4) == 16, "capacity clamps at spill");
    Check(lake.AreaAt(2) == 4 && lake.AreaAt(3) == 12, "submerged area excludes equal-height shore");
    for (auto& elevation : domain.elevations) elevation += 1e12;
    const auto shifted = world::BuildHydrology(domain);
    Check(shifted.lakes.size() == 1 && shifted.lakes[0].CapacityAt(1e12 + 3) == 16, "large vertical datum preserves storage");
}
void TestDivides()
{
    auto domain = Domain(9, 7);
    domain.boundary[0] = world::HydrologyBoundary::Divide;
    domain.boundary[1] = domain.boundary[7] = world::HydrologyBoundary::Outlet;
    for (std::size_t z = 0; z < domain.height; ++z) for (std::size_t x = 0; x < domain.width; ++x)
        domain.elevations[z * domain.width + x] = x == 4 ? 100 : static_cast<double>(z * 2 + (x < 4 ? std::abs(static_cast<int>(x) - 1) : std::abs(static_cast<int>(x) - 7)));
    const auto result = world::BuildHydrology(domain); CheckGraph(domain, result);
    for (std::size_t z = 0; z < domain.height; ++z)
    {
        Check(result.cells[z * domain.width + 1].outlet == 1, "left valley stays left of divide");
        Check(result.cells[z * domain.width + 7].outlet == 7, "right valley stays right of divide");
    }
}
void TestInlandTerminal()
{
    auto domain = Domain(7, 7, 20);
    domain.boundary[0] = world::HydrologyBoundary::Divide;
    // Entire fixture is above sea level; the center is a declared inland terminal.
    domain.boundary[24] = world::HydrologyBoundary::ClosedBasin;
    domain.elevations[24] = 10;
    const auto result = world::BuildHydrology(domain); CheckGraph(domain, result);
    for (const auto& cell : result.cells) Check(cell.outlet == 24, "inland basin drains without finding an ocean");
    Check(result.cells[24].boundary == world::HydrologyBoundary::ClosedBasin, "closed terminal distinct from sea/external discharge");
    Check(result.cells[24].downstream == world::kNoHydrologyCell, "closed terminal has no fictional sea connection");
    // Declared means the caller has proved a closed basin, not an arbitrary local pit.
    domain.boundary[24] = world::HydrologyBoundary::Interior;
    Check(world::BuildHydrology(domain).status == world::HydrologyStatus::PendingBoundary, "unproven local pit is not silently made endorheic");
}
void TestInvalidAndPending()
{
    const auto noData = [](const world::HydrologyResult& result)
    { Check(result.cells.empty() && result.lakes.empty() && result.drainageOrder.empty(), "failure exposes no partial graph"); };
    auto domain = Domain(3, 3);
    domain.boundary[1] = world::HydrologyBoundary::Unknown;
    auto result = world::BuildHydrology(domain);
    Check(result.status == world::HydrologyStatus::PendingBoundary, "unknown edge is not ocean"); noData(result);
    domain.boundary[1] = world::HydrologyBoundary::Interior;
    Check(world::BuildHydrology(domain).status == world::HydrologyStatus::PendingBoundary, "implicit edge unresolved");
    domain.boundary[1] = world::HydrologyBoundary::Divide;
    domain.boundary[0] = world::HydrologyBoundary::Divide;
    Check(world::BuildHydrology(domain).status == world::HydrologyStatus::PendingBoundary, "no outlet does not invent one");
    domain = Domain(3, 3); domain.elevations[4] = std::numeric_limits<double>::quiet_NaN();
    Check(world::BuildHydrology(domain).status == world::HydrologyStatus::InvalidInput, "NaN rejected");
    domain = Domain(3, 3); domain.maxCells = 8;
    Check(world::BuildHydrology(domain).status == world::HydrologyStatus::BudgetExceeded, "cell budget enforced");
    domain = Domain(3, 3); domain.origin.x = std::numeric_limits<std::int64_t>::max();
    Check(world::BuildHydrology(domain).status == world::HydrologyStatus::InvalidInput, "global coordinate overflow rejected");
    domain = Domain(3, 3); domain.cellMeters = std::numeric_limits<double>::max();
    Check(world::BuildHydrology(domain).status == world::HydrologyStatus::InvalidInput, "cell area overflow rejected");
    domain = Domain(3, 3); domain.elevations[0] = -std::numeric_limits<double>::max();
    domain.elevations[1] = std::numeric_limits<double>::max();
    Check(world::BuildHydrology(domain).status == world::HydrologyStatus::InvalidInput, "elevation range overflow rejected");
    domain = Domain(3, 3); domain.boundary[4] = world::HydrologyBoundary::Divide;
    Check(world::BuildHydrology(domain).status == world::HydrologyStatus::InvalidInput, "interior divide declaration rejected");
    domain = Domain(3, 3); domain.elevations.pop_back();
    Check(world::BuildHydrology(domain).status == world::HydrologyStatus::InvalidInput, "shape mismatch rejected");
    domain = Domain(3, 3); const std::atomic_bool cancel{true};
    result = world::BuildHydrology(domain, &cancel);
    Check(result.status == world::HydrologyStatus::Canceled, "cancellation explicit"); noData(result);
    domain = Domain(1, 1); result = world::BuildHydrology(domain); CheckGraph(domain, result);
    Check(result.lakes.empty() && result.cells[0].outlet == 0, "single terminal valid");
}

// Independent repeated relaxation oracle: lowest possible maximum ground along ANY
// eight-connected path to a confirmed outlet. No priority queue or discovery parents.
void TestMinimaxOracle()
{
    std::mt19937 random(51923);
    for (int fixture = 0; fixture < 100; ++fixture)
    {
        auto domain = Domain(8, 7);
        domain.boundary.back() = world::HydrologyBoundary::Outlet;
        for (auto& ground : domain.elevations) ground = static_cast<double>(random() % 20);
        const auto result = world::BuildHydrology(domain); CheckGraph(domain, result);
        std::vector<double> expected(domain.elevations.size(), std::numeric_limits<double>::infinity());
        for (std::size_t i = 0; i < expected.size(); ++i)
            if (domain.boundary[i] == world::HydrologyBoundary::Outlet) expected[i] = domain.elevations[i];
        for (std::size_t pass = 0; pass < expected.size(); ++pass)
        {
            bool changed = false;
            for (std::size_t i = 0; i < expected.size(); ++i)
                for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx)
                {
                    const int x = static_cast<int>(i % domain.width) + dx, z = static_cast<int>(i / domain.width) + dz;
                    if (x < 0 || z < 0 || x >= static_cast<int>(domain.width) || z >= static_cast<int>(domain.height)) continue;
                    const double candidate = (std::max)(domain.elevations[i], expected[z * domain.width + x]);
                    if (candidate < expected[i]) { expected[i] = candidate; changed = true; }
                }
            if (!changed) break;
        }
        for (std::size_t i = 0; i < expected.size(); ++i)
            Check(result.cells[i].drainageHeight == expected[i], "priority flood equals independent minimax oracle");
        // Independent connectivity oracle: flood the raw footprint at every distinct
        // ground height and compare components against the hierarchy's active pools.
        for (std::size_t l = 0; l < result.lakes.size(); ++l)
        {
            const auto& lake = result.lakes[l];
            for (const auto level : lake.sortedGround)
            {
                std::vector<bool> seen(result.cells.size(), false);
                std::size_t components = 0, active = 0;
                for (const auto& node : result.depressions)
                    if (node.lake == l && node.activationHeight <= level && level < node.spillHeight) ++active;
                for (const auto start : lake.cells)
                {
                    if (seen[start] || result.cells[start].groundHeight > level) continue;
                    ++components;
                    auto owner = result.cells[start].depression;
                    while (result.depressions[owner].parent != world::kNoHydrologyCell
                        && result.depressions[result.depressions[owner].parent].activationHeight <= level)
                        owner = result.depressions[owner].parent;
                    std::vector<world::HydrologyIndex> queue{start}; seen[start] = true;
                    for (std::size_t cursor = 0; cursor < queue.size(); ++cursor)
                    {
                        const auto cell = queue[cursor]; auto actual = result.cells[cell].depression;
                        while (result.depressions[actual].parent != world::kNoHydrologyCell
                            && result.depressions[result.depressions[actual].parent].activationHeight <= level)
                            actual = result.depressions[actual].parent;
                        Check(actual == owner, "hierarchy matches raw inundation component membership");
                        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx)
                        {
                            const int x = static_cast<int>(cell % domain.width) + dx, z = static_cast<int>(cell / domain.width) + dz;
                            if (x < 0 || z < 0 || x >= static_cast<int>(domain.width) || z >= static_cast<int>(domain.height)) continue;
                            const auto next = static_cast<world::HydrologyIndex>(z * domain.width + x);
                            if (!seen[next] && result.cells[next].lake == l && result.cells[next].groundHeight <= level)
                            { seen[next] = true; queue.push_back(next); }
                        }
                    }
                }
                Check(components == active, "hierarchy pool count matches independently flooded raw terrain");
            }
        }
    }
}
void TestAnalysisBudget()
{
    auto domain = Domain(512, 512);
    domain.cellMeters = 256;
    for (std::size_t i = 0; i < domain.elevations.size(); ++i)
        domain.elevations[i] = static_cast<double>((i * 7919) % 181);
    const auto started = std::chrono::steady_clock::now();
    const auto result = world::BuildHydrology(domain);
    CheckGraph(domain, result);
    std::cout << "Hydrology 512x512: " << result.cells.size() << " cells, " << result.lakes.size()
        << " potential lakes, " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count() << " ms (analysis + checks)\n";
}
}
int main()
{
    TestSlopeAndFlat(); TestBowl(); TestDivides(); TestInlandTerminal(); TestNestedDepressions(); TestInvalidAndPending(); TestMinimaxOracle(); TestAnalysisBudget();
    if (failures) { std::cerr << failures << " hydrology checks failed\n"; return 1; }
    std::cout << "Hydrology tests passed.\n"; return 0;
}
