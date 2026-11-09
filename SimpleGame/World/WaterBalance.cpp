#include "WaterBalance.h"
#include "WorldSeed.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace world
{
namespace
{
bool Canceled(const std::atomic_bool* cancel) { return cancel && cancel->load(std::memory_order_relaxed); }
bool Unit(double v) { return std::isfinite(v) && v >= 0 && v <= 1; }
double Clamp(double v) { return (std::max)(0.0, (std::min)(1.0, v)); }
WaterBalanceResult Failure(HydrologyStatus status, const char* message)
{ WaterBalanceResult result; result.status = status; result.message = message; return result; }
template<class Function>
void Neighbors(HydrologyIndex cell, const HydrologyResult& terrain, Function function)
{
    const auto x = static_cast<std::int64_t>(cell % terrain.width), z = static_cast<std::int64_t>(cell / terrain.width);
    for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx)
    {
        const auto nx = x + dx, nz = z + dz;
        if ((dx || dz) && nx >= 0 && nz >= 0 && nx < static_cast<std::int64_t>(terrain.width) && nz < static_cast<std::int64_t>(terrain.height))
            function(static_cast<HydrologyIndex>(nz * terrain.width + nx));
    }
}
// Route rain in each footprint to the ORIGINAL floor minima, not the filled surface.
// Multi-source BFS resolves equal-ground plateaus towards actual lower exits.
bool LeafRoutes(const HydrologyResult& terrain, std::vector<HydrologyIndex>& leaf, const std::atomic_bool* cancel)
{
    std::vector<bool> visited(terrain.cells.size(), false);
    for (HydrologyIndex l = 0; l < terrain.lakes.size(); ++l)
    {
        auto sorted = terrain.lakes[l].cells;
        std::sort(sorted.begin(), sorted.end(), [&](HydrologyIndex a, HydrologyIndex b)
        { return terrain.cells[a].groundHeight != terrain.cells[b].groundHeight
            ? terrain.cells[a].groundHeight < terrain.cells[b].groundHeight : a < b; });
        for (const auto start : sorted)
        {
            if (Canceled(cancel)) return false;
            if (visited[start]) continue;
            const double level = terrain.cells[start].groundHeight;
            std::vector<HydrologyIndex> plateau{start}, queue;
            visited[start] = true;
            for (std::size_t cursor = 0; cursor < plateau.size(); ++cursor)
                Neighbors(plateau[cursor], terrain, [&](HydrologyIndex next)
                {
                    if (!visited[next] && terrain.cells[next].lake == l && terrain.cells[next].groundHeight == level)
                    { visited[next] = true; plateau.push_back(next); }
                });
            std::sort(plateau.begin(), plateau.end());
            for (const auto cell : plateau)
            {
                double best = 0; HydrologyIndex receiver = kNoHydrologyCell;
                Neighbors(cell, terrain, [&](HydrologyIndex next)
                {
                    if (terrain.cells[next].lake != l || terrain.cells[next].groundHeight >= level) return;
                    const bool diagonal = cell % terrain.width != next % terrain.width && cell / terrain.width != next / terrain.width;
                    const double slope = (level - terrain.cells[next].groundHeight) / (diagonal ? 1.4142135623730951 : 1);
                    if (slope > best) { best = slope; receiver = next; }
                });
                if (receiver != kNoHydrologyCell) { leaf[cell] = leaf[receiver]; queue.push_back(cell); }
            }
            if (queue.empty())
            {
                const auto node = terrain.cells[plateau.front()].depression;
                if (node >= terrain.depressions.size() || !terrain.depressions[node].children.empty()) return false;
                leaf[plateau.front()] = node; queue.push_back(plateau.front());
            }
            for (std::size_t cursor = 0; cursor < queue.size(); ++cursor)
                Neighbors(queue[cursor], terrain, [&](HydrologyIndex next)
                {
                    if (terrain.cells[next].lake == l && terrain.cells[next].groundHeight == level && leaf[next] == kNoHydrologyCell)
                    { leaf[next] = leaf[queue[cursor]]; queue.push_back(next); }
                });
            for (const auto cell : plateau) if (leaf[cell] == kNoHydrologyCell) return false;
        }
    }
    return true;
}

// Fill an already processed subtree's deficits in deterministic child order.
// Equal-height spill paths can be ambiguous; no transient wave dynamics are modeled.
double Fill(const HydrologyResult& terrain, HydrologyIndex root, double available,
    std::vector<double>& own, std::vector<double>& stored, const std::atomic_bool* cancel)
{
    struct Frame { HydrologyIndex node; bool finish; };
    std::vector<Frame> stack{{root, false}};
    while (!stack.empty())
    {
        if (Canceled(cancel)) return available;
        const auto frame = stack.back(); stack.pop_back();
        const auto& node = terrain.depressions[frame.node];
        if (!frame.finish)
        {
            if (available <= 0 || stored[frame.node] >= node.capacityAtSpill) continue;
            stack.push_back({frame.node, true});
            for (auto it = node.children.rbegin(); it != node.children.rend(); ++it) stack.push_back({*it, false});
            continue;
        }
        stored[frame.node] = own[frame.node];
        for (const auto child : node.children) stored[frame.node] += stored[child];
        const double room = (std::max)(0.0, node.capacityAtSpill - node.capacityAtActivation - own[frame.node]);
        const double added = (std::min)(available, room);
        own[frame.node] += added; stored[frame.node] += added; available -= added;
    }
    return available;
}
double LevelForVolume(const std::vector<double>& sorted, double volume, double area, double ceiling)
{
    const double datum = sorted.front();
    std::vector<double> prefix(1, 0); prefix.reserve(sorted.size() + 1);
    for (const auto ground : sorted) prefix.push_back(prefix.back() + (ground - datum));
    double low = datum, high = ceiling;
    for (int i = 0; i < 64; ++i)
    {
        const double mid = low + (high - low) * 0.5;
        const auto count = static_cast<std::size_t>(std::lower_bound(sorted.begin(), sorted.end(), mid) - sorted.begin());
        const double capacity = (count * (mid - datum) - prefix[count]) * area;
        if (capacity < volume) low = mid; else high = mid;
    }
    return low + (high - low) * 0.5;
}
double ClimateNoise(WorldPosition position, std::int64_t scale, std::uint64_t seed, std::uint64_t feature)
{
    const auto cell = GridAt(position, scale);
    const auto smooth = [](double v) { return v * v * (3 - 2 * v); };
    const double x = smooth(static_cast<double>(FloorMod(position.x, scale)) / scale);
    const double z = smooth(static_cast<double>(FloorMod(position.z, scale)) / scale);
    const auto corner = [&](int dx, int dz)
    { return static_cast<double>(StableId(seed, SeedCategory::Climate, {cell.x + dx, cell.z + dz}, feature, kWaterBalanceVersion) >> 11) / 9007199254740992.0; };
    return (corner(0, 0) * (1 - x) + corner(1, 0) * x) * (1 - z)
        + (corner(0, 1) * (1 - x) + corner(1, 1) * x) * z;
}
}

WaterBalanceResult SolveWaterBalance(const HydrologyResult& terrain, const WaterBalanceInput& input, const std::atomic_bool* cancel)
{
    if (Canceled(cancel)) return Failure(HydrologyStatus::Canceled, "Canceled before water balance");
    if (terrain.status != HydrologyStatus::Ready || terrain.cells.empty() || input.cells.size() != terrain.cells.size()
        || !std::isfinite(input.years) || input.years <= 0 || input.years > 1
        || !std::isfinite(input.lakeEvaporation) || input.lakeEvaporation < 0
        || !std::isfinite(input.lakeSeepage) || input.lakeSeepage < 0)
        return Failure(HydrologyStatus::InvalidInput, "Invalid terrain or forcing interval");
    WaterBalanceResult result; result.cells.resize(terrain.cells.size());
    result.depressionStorage.resize(terrain.depressions.size()); result.lakeOutflow.resize(terrain.lakes.size());
    std::vector<HydrologyIndex> leaf(terrain.cells.size(), kNoHydrologyCell);
    if (!LeafRoutes(terrain, leaf, cancel)) return Failure(Canceled(cancel) ? HydrologyStatus::Canceled : HydrologyStatus::InvalidInput, "Original-floor routing failed");
    std::vector<double> flow(terrain.flowGraph.size()), supplied(terrain.depressions.size()), overflow(terrain.depressions.size()), own(terrain.depressions.size());
    std::vector<std::vector<HydrologyIndex>> lakeNodes(terrain.lakes.size());
    for (HydrologyIndex n = 0; n < terrain.depressions.size(); ++n) lakeNodes[terrain.depressions[n].lake].push_back(n);
    const double area = terrain.cellMeters * terrain.cellMeters;
    const auto deliver = [&](HydrologyIndex cell, double volume)
    {
        if (terrain.cells[cell].lake == kNoHydrologyCell) flow[terrain.cells[cell].flowNode] += volume;
        else supplied[leaf[cell]] += volume;
    };
    for (HydrologyIndex i = 0; i < input.cells.size(); ++i)
    {
        if (Canceled(cancel)) return Failure(HydrologyStatus::Canceled, "Canceled during supply calculation");
        const auto& force = input.cells[i];
        if (!std::isfinite(force.rainfall) || force.rainfall < 0 || !std::isfinite(force.evapotranspiration) || force.evapotranspiration < 0
            || !Unit(force.rechargeFraction) || !Unit(force.groundwaterReturnFraction) || !Unit(force.channelLossFraction)
            || !std::isfinite(force.externalInflow) || force.externalInflow < 0)
            return Failure(HydrologyStatus::InvalidInput, "Non-finite or out-of-range water forcing");
        const double rain = force.rainfall * input.years * area;
        const double et = (std::min)(force.rainfall, force.evapotranspiration) * input.years * area;
        const double recharge = (rain - et) * force.rechargeFraction;
        auto& state = result.cells[i];
        state.localRunoff = (rain - et) - recharge;
        state.groundwaterReturn = recharge * force.groundwaterReturnFraction;
        state.soilRetention = recharge - state.groundwaterReturn;
        state.waterHeight = terrain.cells[i].groundHeight;
        const double demandScale = (std::max)(force.rainfall, force.evapotranspiration);
        state.aridity = demandScale > 0 ? (force.evapotranspiration / demandScale)
            / (force.rainfall / demandScale + force.evapotranspiration / demandScale) : 0;
        const double external = force.externalInflow * input.years;
        result.ledger.rainfall += rain; result.ledger.externalInput += external;
        result.ledger.evapotranspiration += et; result.ledger.soilRetention += state.soilRetention;
        deliver(i, state.localRunoff + state.groundwaterReturn + external);
    }
    for (std::size_t order = terrain.flowGraph.size(); order-- > 0;)
    {
        if (Canceled(cancel)) return Failure(HydrologyStatus::Canceled, "Canceled during fill and flow");
        const auto& node = terrain.flowGraph[order];
        if (node.lake != kNoHydrologyCell)
        {
            for (const auto n : lakeNodes[node.lake])
            {
                double available = supplied[n];
                for (const auto child : terrain.depressions[n].children)
                { available += overflow[child]; result.depressionStorage[n] += result.depressionStorage[child]; }
                overflow[n] = Fill(terrain, n, available, own, result.depressionStorage, cancel);
            }
            const double discharged = overflow[terrain.lakes[node.lake].hierarchyRoot];
            result.lakeOutflow[node.lake] = discharged;
            deliver(terrain.lakes[node.lake].spillOutside, discharged);
        }
        else
        {
            auto& state = result.cells[node.cell]; state.throughflow = flow[order];
            const double lost = state.throughflow * input.cells[node.cell].channelLossFraction;
            result.ledger.channelLoss += lost; state.outflow = state.throughflow - lost;
            const auto receiver = terrain.cells[node.cell].downstream;
            if (receiver != kNoHydrologyCell) deliver(receiver, state.outflow);
            else if (terrain.cells[node.cell].boundary == HydrologyBoundary::ClosedBasin) result.ledger.terminalRetention += state.outflow;
            else result.ledger.discharge += state.outflow;
        }
    }

    // Recession after the runoff event. Uniform vertical loss drops each connected
    // pool's surface, including shrinking shorelines and subsequent disconnection.
    for (const auto& lake : terrain.lakes)
    {
        std::vector<HydrologyIndex> stack{lake.hierarchyRoot};
        while (!stack.empty())
        {
            if (Canceled(cancel)) return Failure(HydrologyStatus::Canceled, "Canceled during lake recession");
            const auto n = stack.back(); stack.pop_back();
            const auto& node = terrain.depressions[n];
            if (own[n] <= 0 && !node.children.empty())
            { stack.insert(stack.end(), node.children.begin(), node.children.end()); continue; }
            if (result.depressionStorage[n] <= 0) continue;
            std::vector<HydrologyIndex> subtree{n}, cells;
            std::vector<double> floors;
            for (std::size_t cursor = 0; cursor < subtree.size(); ++cursor)
            {
                const auto& part = terrain.depressions[subtree[cursor]];
                subtree.insert(subtree.end(), part.children.begin(), part.children.end());
                for (const auto cell : part.ownCells) { cells.push_back(cell); floors.push_back(terrain.cells[cell].groundHeight); }
            }
            std::sort(floors.begin(), floors.end());
            const double level = LevelForVolume(floors, result.depressionStorage[n], area, node.spillHeight);
            for (const auto cell : cells)
            {
                const double ground = terrain.cells[cell].groundHeight;
                const double before = (std::max)(0.0, level - ground);
                const double afterEvap = (std::max)(0.0, level - input.lakeEvaporation * input.years - ground);
                const double afterSeep = (std::max)(0.0, level - (input.lakeEvaporation + input.lakeSeepage) * input.years - ground);
                result.ledger.lakeEvaporation += (before - afterEvap) * area;
                result.ledger.lakeSeepage += (afterEvap - afterSeep) * area;
                result.cells[cell].waterDepth = afterSeep; result.cells[cell].waterHeight = ground + afterSeep;
            }
        }
    }
    std::vector<double> physical(terrain.depressions.size());
    for (std::size_t n = 0; n < terrain.depressions.size(); ++n)
    {
        for (const auto cell : terrain.depressions[n].ownCells) physical[n] += result.cells[cell].waterDepth * area;
        for (const auto child : terrain.depressions[n].children) physical[n] += physical[child];
        result.depressionStorage[n] = (std::min)(terrain.depressions[n].capacityAtSpill, physical[n]);
    }
    for (const auto& lake : terrain.lakes) result.ledger.lakeStorage += physical[lake.hierarchyRoot];
    for (std::size_t i = 0; i < result.cells.size(); ++i)
    {
        auto& state = result.cells[i];
        const double supplyDepth = (state.soilRetention + (std::max)(state.localRunoff + state.groundwaterReturn, state.throughflow)) / area;
        state.waterAvailability = Clamp(supplyDepth + state.waterDepth);
    }
    const auto& ledger = result.ledger;
    result.ledger.residual = ledger.rainfall + ledger.externalInput - ledger.evapotranspiration - ledger.soilRetention
        - ledger.channelLoss - ledger.lakeEvaporation - ledger.lakeSeepage - ledger.lakeStorage - ledger.terminalRetention - ledger.discharge;
    const double scale = ledger.rainfall + ledger.externalInput;
    if (!std::isfinite(result.ledger.residual) || std::abs(result.ledger.residual) > (std::max)(1e-6, scale * 1e-8))
        return Failure(HydrologyStatus::InvalidInput, "Water ledger failed conservation or numeric range checks");
    if (Canceled(cancel)) return Failure(HydrologyStatus::Canceled, "Canceled before publishing water balance");
    result.status = HydrologyStatus::Ready; result.message = "Runoff event and lake recession ready; not a steady-state climate solution";
    return result;
}

bool TryBuildClimateForcing(const HydrologyResult& terrain, std::uint64_t seed, WaterBalanceInput& output)
{
    if (terrain.status != HydrologyStatus::Ready || terrain.cellMeters < 1 || terrain.cellMeters > 4096
        || std::floor(terrain.cellMeters) != terrain.cellMeters) return false;
    const auto spacing = static_cast<std::int64_t>(terrain.cellMeters);
    WaterBalanceInput input; input.cells.reserve(terrain.cells.size()); input.lakeEvaporation = 0.6; input.lakeSeepage = 0.05;
    for (std::size_t i = 0; i < terrain.cells.size(); ++i)
    {
        GridCoordinate cell;
        if (!TryAdd(terrain.origin.x, static_cast<std::int64_t>(i % terrain.width), cell.x)
            || !TryAdd(terrain.origin.z, static_cast<std::int64_t>(i / terrain.width), cell.z)) return false;
        const auto scale = [&](std::int64_t value, std::int64_t& meters)
        {
            if (value < (std::numeric_limits<std::int64_t>::min)() / spacing || value > (std::numeric_limits<std::int64_t>::max)() / spacing) return false;
            meters = value * spacing; return true;
        };
        WorldPosition point;
        if (!scale(cell.x, point.x) || !scale(cell.z, point.z)) return false;
        CellWaterForcing force;
        if (terrain.cells[i].boundary != HydrologyBoundary::SeaOutlet)
        {
            const double wetness = ClimateNoise(point, 65536, seed, 1);
            const double heat = Clamp(ClimateNoise(point, 98304, seed, 2) - (std::max)(0.0, terrain.cells[i].groundHeight) * 0.0004);
            force.rainfall = 0.05 + 1.5 * wetness;
            force.evapotranspiration = 0.15 + 1.1 * heat;
            force.rechargeFraction = 0.15 + 0.6 * ClimateNoise(point, 16384, seed, 3);
            const auto receiver = terrain.cells[i].downstream;
            if (receiver != kNoHydrologyCell)
            {
                const bool diagonal = i % terrain.width != receiver % terrain.width && i / terrain.width != receiver / terrain.width;
                const double length = terrain.cellMeters * (diagonal ? 1.4142135623730951 : 1);
                force.channelLossFraction = -std::expm1(-(0.005 + 0.015 * heat) * length / 1024);
            }
        }
        input.cells.push_back(force);
    }
    output = std::move(input); return true;
}
}
