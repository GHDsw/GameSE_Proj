#include "VillageMap.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <tuple>

namespace wuxia
{
namespace
{
constexpr int unreachable = (std::numeric_limits<int>::max)();
constexpr int tradeDistance = 32;
constexpr std::size_t villageTarget = 3;
constexpr int roadVillageInterval = 56, roadStopClearance = 14, maxRoadDetour = 2;
constexpr std::size_t maxRoadVillages = 12;
using Cell = std::pair<std::int64_t, std::int64_t>;

Cell Adjacent(Cell cell, int direction)
{
    return {cell.first + directionX[direction], cell.second + directionY[direction]};
}

class VillageSurvey
{
public:
    explicit VillageSurvey(const ModuleMap& map) : map_(map) {}

    const std::optional<ModuleInstance>& At(Cell cell)
    {
        const auto found = cells_.find(cell);
        if (found != cells_.end()) return found->second;
        return cells_.emplace(cell, map_.PreviewCell(cell.first, cell.second)).first->second;
    }

    SeamKind Seam(Cell cell, int direction)
    {
        const auto& from = At(cell);
        const auto& to = At(Adjacent(cell, direction));
        return from && to ? map_.SeamBetween(*from, *to, direction) : SeamKind::Closed;
    }

private:
    const ModuleMap& map_;
    std::map<Cell, std::optional<ModuleInstance>> cells_;
};

Village PlaceResidents(const ModuleMap& map, std::size_t center, std::vector<std::size_t> plots, const VillageRoster& roster)
{
    Village village{center, std::move(plots), {}};
    for (std::size_t i = 0; i < roster.size(); ++i)
    {
        const auto plot = village.plots[i % village.plots.size()];
        auto position = map.Center(plot);
        const auto slot = i / village.plots.size();
        position.x += slot % 2 ? 5 : -5;
        position.y += slot < 2 ? -5 : 5;
        village.residents[i] = {roster[i], position, map.Level(plot)};
    }
    return village;
}

NpcId Merchant(const Village& village)
{
    return std::find_if(village.residents.begin(), village.residents.end(), [](const auto& resident)
    { return resident.villager.role == VillageRole::Merchant; })->villager.id;
}

void ConnectNearbyVillages(VillageMap& villages, const ModuleMap& map, VillageSurvey& survey)
{
    const auto& current = villages.villages.back();
    const auto& origin = map.Modules()[current.center];
    const Cell start{origin.x, origin.y};
    std::map<Cell, NpcId> destinations;
    for (std::size_t i = 0; i + 1 < villages.villages.size(); ++i)
    {
        const auto& other = villages.villages[i];
        const auto& cell = map.Modules()[other.center];
        if (std::abs(cell.x - origin.x) + std::abs(cell.y - origin.y) <= tradeDistance)
            destinations.emplace(Cell{cell.x, cell.y}, Merchant(other));
    }
    if (destinations.empty()) return;

    std::set<Cell> visited{start};
    std::vector<std::pair<Cell, int>> queue{{start, 0}};
    for (std::size_t i = 0; i < queue.size() && !destinations.empty(); ++i)
    {
        const auto [cell, distance] = queue[i];
        if (const auto found = destinations.find(cell); found != destinations.end())
        {
            ConnectVillageMerchants(villages.affinity, Merchant(current), found->second);
            destinations.erase(found);
        }
        if (distance == tradeDistance) continue;
        for (int d = North; d <= West; ++d)
        {
            const auto next = Adjacent(cell, d);
            if (visited.count(next) || survey.Seam(cell, d) == SeamKind::Closed) continue;
            visited.insert(next);
            queue.emplace_back(next, distance + 1);
        }
    }
}

std::vector<int> WalkDistances(const ModuleMap& map, std::size_t start)
{
    std::vector<int> distance(map.InitialCount(), unreachable);
    std::vector<std::size_t> queue{start};
    distance[start] = 0;
    for (std::size_t i = 0; i < queue.size(); ++i)
    {
        const auto cell = queue[i];
        for (int d = North; d <= West; ++d)
        {
            const auto next = map.Neighbor(cell, d);
            if (!next || *next >= distance.size() || distance[*next] != unreachable
                || map.Seam(cell, d) == SeamKind::Closed) continue;
            distance[*next] = distance[cell] + 1;
            queue.push_back(*next);
        }
    }
    return distance;
}

std::vector<std::size_t> FlatPlots(const ModuleMap& map, std::size_t center, const std::vector<bool>& used)
{
    if (used[center]) return {};
    std::vector<std::size_t> plots{center};
    for (int d = North; d <= West; ++d)
    {
        const auto adjacent = map.Neighbor(center, d);
        if (adjacent && *adjacent < used.size() && !used[*adjacent] && map.Seam(center, d) == SeamKind::Flat)
            plots.push_back(*adjacent);
    }
    return plots;
}
}

const wchar_t* VillageKindName(VillageKind kind)
{
    constexpr const wchar_t* names[]{L"마을", L"평야 농촌", L"길목 장터", L"고갯길 마을"};
    return names[static_cast<std::size_t>(kind)];
}

VillageMap GenerateVillages(const ModuleMap& map, std::uint64_t seed, const std::vector<std::size_t>& fixedSites,
    const std::vector<std::size_t>& reservedPlots, const std::vector<std::size_t>& settlementRoad,
    const std::vector<std::size_t>& roadStops)
{
    VillageMap result;
    result.occupiedPlots.resize(map.InitialCount());
    for (const auto plot : reservedPlots) result.occupiedPlots.at(plot) = true;
    const auto fromStart = WalkDistances(map, settlementRoad.empty() ? map.Start() : settlementRoad.front());
    std::vector<int> roadDistance(map.InitialCount(), unreachable);
    std::vector<std::size_t> roadIndex(map.InitialCount(), 0);
    std::vector<int> travelCost(settlementRoad.size());
    std::vector<int> stopCost;
    std::vector<std::size_t> roadside = settlementRoad;
    for (std::size_t i = 0; i < settlementRoad.size(); ++i)
    {
        const auto cell = settlementRoad[i];
        roadDistance.at(cell) = 0;
        roadIndex[cell] = i;
        if (i > 0)
            travelCost[i] = travelCost[i - 1] + (map.Level(cell) == map.Level(settlementRoad[i - 1]) ? 4 : 6);
        if (i == 0 || i + 1 == settlementRoad.size() || std::find(roadStops.begin(), roadStops.end(), cell) != roadStops.end())
            stopCost.push_back(travelCost[i]);
    }
    for (std::size_t i = 0; i < roadside.size(); ++i)
    {
        const auto cell = roadside[i];
        if (roadDistance[cell] == maxRoadDetour) continue;
        for (int d = North; d <= West; ++d)
        {
            const auto next = map.Neighbor(cell, d);
            if (!next || *next >= roadDistance.size() || roadDistance[*next] != unreachable ||
                map.Seam(cell, d) == SeamKind::Closed) continue;
            roadDistance[*next] = roadDistance[cell] + 1;
            roadIndex[*next] = roadIndex[cell];
            roadside.push_back(*next);
        }
    }
    std::vector<VillageRoster> rosters;
    std::vector<std::vector<int>> routes;
    const auto addVillage = [&](std::size_t center, std::vector<std::size_t> plots, VillageKind kind)
    {
        const auto index = result.villages.size();
        const auto roster = PopulateVillage(result.affinity, index + 1, index * villagePopulation + 1, seed + index);
        const auto distance = WalkDistances(map, center);
        for (std::size_t i = 0; i < rosters.size(); ++i)
            if (distance[result.villages[i].center] <= tradeDistance)
                ConnectVillageMerchants(result.affinity, rosters[i], roster);

        auto village = PlaceResidents(map, center, std::move(plots), roster);
        village.kind = kind;
        for (const auto plot : village.plots) result.occupiedPlots[plot] = true;
        rosters.push_back(roster);
        routes.push_back(distance);
        result.villages.push_back(std::move(village));
    };

    for (const auto site : fixedSites)
    {
        if (site >= fromStart.size() || fromStart[site] == unreachable)
            throw std::invalid_argument("fixed village site is outside reachable terrain");
        auto plots = FlatPlots(map, site, result.occupiedPlots);
        if (plots.size() < 2) throw std::invalid_argument("fixed village site needs two connected flat plots");
        addVillage(site, std::move(plots), VillageKind::Unspecified);
    }

    const bool onCorridor = !settlementRoad.empty();
    const int totalTravel = onCorridor ? travelCost.back() : 0;
    const auto targetCount = onCorridor
        ? std::clamp(static_cast<std::size_t>(totalTravel / roadVillageInterval), std::size_t{1}, maxRoadVillages)
        : villageTarget;
    while (result.villages.size() < targetCount)
    {
        std::optional<std::size_t> best;
        std::tuple<int, std::size_t, std::uint64_t> bestRank{};
        const int targetDistance = onCorridor
            ? static_cast<int>((result.villages.size() + 1) * totalTravel / (targetCount + 1))
            : 5 + static_cast<int>(result.villages.size()) * 7;
        for (std::size_t site = 0; site < fromStart.size(); ++site)
        {
            if (fromStart[site] < 2 || fromStart[site] == unreachable) continue;
            if (onCorridor && roadDistance[site] > maxRoadDetour) continue;
            const int progress = onCorridor ? travelCost[roadIndex[site]] : fromStart[site];
            if (onCorridor && std::any_of(stopCost.begin(), stopCost.end(),
                [&](int stop) { return std::abs(progress - stop) < roadStopClearance; })) continue;
            if (std::any_of(routes.begin(), routes.end(), [&](const auto& distance) { return distance[site] < 7; }))
                continue;
            const auto plots = FlatPlots(map, site, result.occupiedPlots);
            if (plots.size() < 2) continue;
            const auto terrain = map.Modules()[site].terrain;
            const int penalty = terrain == TerrainKind::Cliff || terrain == TerrainKind::Gorge ? 10 : 0;
            if (onCorridor && penalty) continue;
            const auto rank = std::make_tuple(std::abs(progress - targetDistance) + penalty
                + (onCorridor ? (roadDistance[site] == 0 ? 3 : roadDistance[site] - 1) : 0),
                5 - plots.size(), (site ^ seed) * 0x9e3779b97f4a7c15ULL);
            if (!best || rank < bestRank) { best = site; bestRank = rank; }
        }
        if (!best) break;
        auto kind = VillageKind::Unspecified;
        if (onCorridor)
        {
            const auto index = roadIndex[*best];
            const auto first = index > 2 ? index - 2 : 0;
            const auto last = (std::min)(index + 2, settlementRoad.size() - 1);
            const bool nearbyRamp = travelCost[last] - travelCost[first] > static_cast<int>(4 * (last - first));
            kind = nearbyRamp ? VillageKind::PassStop : map.Modules()[*best].terrain == TerrainKind::Plain
                ? VillageKind::Farming : VillageKind::RoadMarket;
        }
        addVillage(*best, FlatPlots(map, *best, result.occupiedPlots), kind);
    }
    for (const auto plot : reservedPlots) result.occupiedPlots[plot] = false;
    return result;
}

std::int64_t VillageRegionAt(std::int64_t module)
{
    return module / villageRegionSize - (module % villageRegionSize < 0 ? 1 : 0);
}

std::vector<unsigned> BuildSettlementRoads(const ModuleMap& map,
    const std::vector<std::size_t>& mainRoute, const VillageMap& villages)
{
    const auto count = map.InitialCount();
    std::vector<unsigned> roads(count);
    std::vector<bool> joined(count);
    const auto connect = [&](std::size_t a, std::size_t b)
    {
        for (int d = North; d <= West; ++d)
            if (map.Neighbor(a, d) == b && map.Seam(a, d) != SeamKind::Closed)
            {
                roads[a] |= Port(d);
                roads[b] |= Port(Opposite(d));
                joined[a] = joined[b] = true;
                return;
            }
        throw std::logic_error("road crosses a closed seam");
    };
    if (mainRoute.empty()) return roads;
    joined[mainRoute.front()] = true;
    for (std::size_t i = 1; i < mainRoute.size(); ++i) connect(mainRoute[i - 1], mainRoute[i]);
    for (const auto& village : villages.villages)
    {
        if (village.center >= count || joined[village.center]) continue;
        std::vector<std::size_t> parent(count, count), queue{village.center};
        parent[village.center] = village.center;
        for (std::size_t i = 0; i < queue.size(); ++i)
        {
            const auto cell = queue[i];
            if (joined[cell])
            {
                for (auto step = cell; step != village.center; step = parent[step])
                    connect(step, parent[step]);
                break;
            }
            for (int d = North; d <= West; ++d)
            {
                const auto next = map.Neighbor(cell, d);
                if (!next || *next >= count || parent[*next] != count || map.Seam(cell, d) == SeamKind::Closed)
                    continue;
                parent[*next] = cell;
                queue.push_back(*next);
            }
        }
    }
    return roads;
}

void PrepareExpandedVillage(VillageMap& villages, ModuleMap& map, std::uint64_t seed,
    std::int64_t regionX, std::int64_t regionY,
    const std::function<unsigned(std::int64_t, std::int64_t)>& road)
{
    constexpr auto limit = (std::int64_t{1} << 44) / villageRegionSize - 1;
    if (regionX <= -limit || regionX >= limit || regionY <= -limit || regionY >= limit) return;
    const auto left = regionX * villageRegionSize, bottom = regionY * villageRegionSize;
    const auto right = left + villageRegionSize, top = bottom + villageRegionSize;
    if (left < map.Settings().width && right > 0 && bottom < map.Settings().depth && top > 0) return;
    if (!villages.surveyedRegions.emplace(regionX, regionY).second) return;

    VillageSurvey survey(map);
    const auto inside = [&](Cell cell)
    { return cell.first >= left && cell.first < right && cell.second >= bottom && cell.second < top; };
    const auto onRoad = [&](Cell cell) { return road && road(cell.first, cell.second) != 0; };
    const auto reserved = [&](Cell cell)
    {
        const auto index = map.IndexAt(cell.first, cell.second);
        return index && map.CompoundFootprints(*index) != nullptr;
    };
    struct RoadAccess { int steps, direction; };
    std::map<Cell, RoadAccess> access;
    if (road)
    {
        std::vector<Cell> queue;
        for (auto y = bottom; y < top; ++y) for (auto x = left; x < right; ++x)
            if (onRoad({x, y}))
            {
                access.emplace(Cell{x, y}, RoadAccess{0, -1});
                queue.emplace_back(x, y);
            }
        for (std::size_t i = 0; i < queue.size(); ++i)
        {
            const auto cell = queue[i];
            const int steps = access.at(cell).steps;
            if (steps == 6) continue;
            for (int d = North; d <= West; ++d)
            {
                const auto next = Adjacent(cell, d);
                if (!inside(next) || access.count(next) || reserved(next) || survey.Seam(cell, d) == SeamKind::Closed) continue;
                access.emplace(next, RoadAccess{steps + 1, Opposite(d)});
                queue.push_back(next);
            }
        }
    }
    const auto regionSeed = seed ^ (static_cast<std::uint64_t>(regionX) * 0x9e3779b97f4a7c15ULL)
        ^ (static_cast<std::uint64_t>(regionY) * 0xc2b2ae3d27d4eb4fULL);
    std::set<Cell> visited;
    std::vector<Cell> best;
    std::tuple<int, int, std::uint64_t> bestRank{};
    for (auto y = bottom; y < top; ++y) for (auto x = left; x < right; ++x)
    {
        const Cell origin{x, y};
        if (!survey.At(origin) || !visited.insert(origin).second) continue;
        std::vector<Cell> component{origin};
        unsigned exits = 0;
        for (std::size_t i = 0; i < component.size(); ++i)
            for (int d = North; d <= West; ++d)
            {
                const auto next = Adjacent(component[i], d);
                if (survey.Seam(component[i], d) == SeamKind::Closed) continue;
                if (!inside(next)) exits |= Port(d);
                else if (visited.insert(next).second) component.push_back(next);
            }
        // A settlement needs a route through the region, rather than an isolated plateau.
        if (!exits || !(exits & (exits - 1))) continue;
        for (const auto& cell : component)
        {
            constexpr int margin = 3;
            if (cell.first < left + margin || cell.first >= right - margin
                || cell.second < bottom + margin || cell.second >= top - margin) continue;
            if (road && (!access.count(cell) || onRoad(cell) || reserved(cell))) continue;
            const auto& terrain = *survey.At(cell);
            if (terrain.terrain == TerrainKind::Cliff || terrain.terrain == TerrainKind::Gorge) continue;
            std::vector<Cell> plots{cell};
            for (int d = North; d <= West; ++d)
            {
                const auto adjacent = Adjacent(cell, d);
                if (survey.Seam(cell, d) == SeamKind::Flat && !onRoad(adjacent) && !reserved(adjacent)) plots.push_back(adjacent);
            }
            if (plots.size() < 2) continue;
            const auto centerDistance = std::abs(cell.first - left - villageRegionSize / 2)
                + std::abs(cell.second - bottom - villageRegionSize / 2);
            const int mountain = terrain.terrain == TerrainKind::Mountain ? 2 : 0;
            const auto rank = std::make_tuple(mountain + 2 * (5 - static_cast<int>(plots.size()))
                    + (road ? access.at(cell).steps : 0),
                static_cast<int>(centerDistance), terrain.decorationSeed ^ regionSeed);
            if (best.empty() || rank < bestRank) { best = std::move(plots); bestRank = rank; }
        }
    }
    if (best.empty()) return;

    const auto center = best.front();
    map.PrepareExpansionBlock(center.first, center.second, 1);
    std::vector<std::size_t> plots;
    for (const auto& cell : best) plots.push_back(*map.IndexAt(cell.first, cell.second));
    const auto index = villages.villages.size();
    const auto roster = PopulateVillage(villages.affinity, index + 1, index * villagePopulation + 1, regionSeed);
    const auto centerIndex = plots.front();
    auto village = PlaceResidents(map, centerIndex, std::move(plots), roster);
    if (road)
    {
        village.kind = VillageKind::RoadMarket;
        auto cell = center;
        while (access.at(cell).direction >= 0)
        {
            const auto direction = access.at(cell).direction;
            const auto next = Adjacent(cell, direction);
            villages.approach[*map.IndexAt(cell.first, cell.second)] |= Port(direction);
            villages.approach[*map.IndexAt(next.first, next.second)] |= Port(Opposite(direction));
            cell = next;
        }
    }
    villages.occupiedPlots.resize(map.Modules().size());
    for (const auto plot : village.plots) villages.occupiedPlots[plot] = true;
    villages.villages.push_back(std::move(village));
    ConnectNearbyVillages(villages, map, survey);
}
}
