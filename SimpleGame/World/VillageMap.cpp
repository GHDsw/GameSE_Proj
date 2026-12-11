#include "VillageMap.h"

#include <algorithm>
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

VillageMap GenerateVillages(const ModuleMap& map, std::uint64_t seed, const std::vector<std::size_t>& fixedSites)
{
    VillageMap result;
    result.occupiedPlots.resize(map.InitialCount());
    const auto fromStart = WalkDistances(map, map.Start());
    std::vector<VillageRoster> rosters;
    std::vector<std::vector<int>> routes;
    const auto addVillage = [&](std::size_t center, std::vector<std::size_t> plots)
    {
        const auto index = result.villages.size();
        const auto roster = PopulateVillage(result.affinity, index + 1, index * villagePopulation + 1, seed + index);
        const auto distance = WalkDistances(map, center);
        for (std::size_t i = 0; i < rosters.size(); ++i)
            if (distance[result.villages[i].center] <= tradeDistance)
                ConnectVillageMerchants(result.affinity, rosters[i], roster);

        Village village{center, std::move(plots), {}};
        for (const auto plot : village.plots) result.occupiedPlots[plot] = true;
        for (std::size_t i = 0; i < roster.size(); ++i)
        {
            const auto plot = village.plots[i % village.plots.size()];
            auto position = map.Center(plot);
            const auto slot = i / village.plots.size();
            position.x += slot % 2 ? 5 : -5;
            position.y += slot < 2 ? -5 : 5;
            village.residents[i] = {roster[i], position, map.Level(plot)};
        }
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
        addVillage(site, std::move(plots));
    }

    while (result.villages.size() < villageTarget)
    {
        std::optional<std::size_t> best;
        std::tuple<int, std::size_t, std::uint64_t> bestRank{};
        const int targetDistance = 5 + static_cast<int>(result.villages.size()) * 7;
        for (std::size_t site = 0; site < fromStart.size(); ++site)
        {
            if (fromStart[site] < 2 || fromStart[site] == unreachable) continue;
            if (std::any_of(routes.begin(), routes.end(), [&](const auto& distance) { return distance[site] < 7; }))
                continue;
            const auto plots = FlatPlots(map, site, result.occupiedPlots);
            if (plots.size() < 2) continue;
            const auto terrain = map.Modules()[site].terrain;
            const int penalty = terrain == TerrainKind::Cliff || terrain == TerrainKind::Gorge ? 10 : 0;
            const auto rank = std::make_tuple(std::abs(fromStart[site] - targetDistance) + penalty,
                5 - plots.size(), (site ^ seed) * 0x9e3779b97f4a7c15ULL);
            if (!best || rank < bestRank) { best = site; bestRank = rank; }
        }
        if (!best) break;
        addVillage(*best, FlatPlots(map, *best, result.occupiedPlots));
    }
    return result;
}
}
