#include "Transport.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <iterator>
#include <map>
#include <queue>
#include <set>
#include <tuple>
#include <utility>

namespace world
{
namespace
{
struct CandidateEdge
{
    std::size_t a = 0;
    std::size_t b = 0;
    double distance = 0.0;
    double value = 0.0;
};

double Distance(WorldPosition a, WorldPosition b)
{
    return std::hypot(static_cast<double>(a.x) - static_cast<double>(b.x),
        static_cast<double>(a.z) - static_cast<double>(b.z));
}

std::size_t Root(std::vector<std::size_t>& parents, std::size_t index)
{
    while (parents[index] != index)
    {
        parents[index] = parents[parents[index]];
        index = parents[index];
    }
    return index;
}

RoadClass Classify(const CityAnchor& a, const CityAnchor& b)
{
    if (a.type >= SettlementType::MajorCity
        && b.type >= SettlementType::MajorCity)
        return a.profile.corporateControl > 0.75f
            && b.profile.corporateControl > 0.75f
            ? RoadClass::CorporateExpressway : RoadClass::Interstate;
    if (a.type >= SettlementType::Town && b.type >= SettlementType::Town)
        return RoadClass::Highway;
    return RoadClass::LocalRoad;
}

bool FreightCandidate(const CityAnchor& a, const CityAnchor& b)
{
    const bool source = a.profile.primaryIndustry == IndustryType::Extraction
        || a.profile.primaryIndustry == IndustryType::Manufacturing;
    const bool destination = b.profile.primaryIndustry == IndustryType::Logistics
        || b.profile.primaryIndustry == IndustryType::Manufacturing;
    const bool reverseSource = b.profile.primaryIndustry == IndustryType::Extraction
        || b.profile.primaryIndustry == IndustryType::Manufacturing;
    const bool reverseDestination = a.profile.primaryIndustry == IndustryType::Logistics
        || a.profile.primaryIndustry == IndustryType::Manufacturing;
    return (source && destination) || (reverseSource && reverseDestination);
}

std::uint64_t LinkId(std::uint64_t seed, std::uint32_t version,
    std::uint64_t a, std::uint64_t b)
{
    const std::uint64_t first = (std::min)(a, b);
    const std::uint64_t second = (std::max)(a, b);
    return Mix64(Mix64(seed ^ static_cast<std::uint64_t>(version)
        ^ static_cast<std::uint64_t>(SeedCategory::Transport))
        ^ Mix64(first) ^ Mix64(second));
}

bool SamePosition(WorldPosition a, WorldPosition b)
{
    return a.x == b.x && a.z == b.z;
}

double Milliseconds(std::chrono::steady_clock::time_point start,
    std::chrono::steady_clock::time_point end)
{
    return std::chrono::duration<double, std::milli>(end - start).count();
}

TransportLink MakeLink(std::uint64_t seed, std::uint32_t version,
    const CityAnchor& a, const CityAnchor& b)
{
    const CityAnchor& first = a.id < b.id ? a : b;
    const CityAnchor& second = a.id < b.id ? b : a;
    TransportLink link;
    link.id = LinkId(seed, version, first.id, second.id);
    link.settlementA = first.id;
    link.settlementB = second.id;
    link.roadClass = Classify(first, second);
    link.hasFreightRail = FreightCandidate(first, second);
    return link;
}
}

const CityAnchor* SelectRegionalRepresentative(const std::vector<CityAnchor>& cities)
{
    const auto best = std::min_element(cities.begin(), cities.end(),
        [](const CityAnchor& a, const CityAnchor& b)
        {
            if (a.type != b.type)
                return a.type > b.type;
            if (a.populationPotential != b.populationPotential)
                return a.populationPotential > b.populationPotential;
            return a.id < b.id;
        });
    return best == cities.end() ? nullptr : &*best;
}

bool TransportGenerator::TryLoadRegionalPlan(GridCoordinate coordinate,
    const SettlementSource& queryCities,
    std::shared_ptr<const TransportNetwork>& output,
    TransportGenerationStats* stats, int level) const
{
    const PlanKey key = { level, coordinate.x, coordinate.z };
    if (cacheMacroRoutes_)
    {
        std::lock_guard<std::mutex> lock(planCacheMutex_);
        auto found = cachedPlans_.find(key);
        // A completed child plan already contains the exact representative;
        // avoid scanning its cities again just to build a summary.
        if (level == 2 && found == cachedPlans_.end())
            found = cachedPlans_.find({ 0, coordinate.x, coordinate.z });
        if (found != cachedPlans_.end())
        {
            recentPlans_.splice(recentPlans_.begin(), recentPlans_,
                found->second.recent);
            output = found->second.network;
            if (stats)
                ++stats->planningCacheHits;
            return true;
        }
    }
    const std::int64_t span = level == 1
        ? parameters_.parentPlanningRegionSide
        : parameters_.planningRegionMacroRegions;
    const auto scale = [span](std::int64_t value, std::int64_t& result)
    {
        if (value > (std::numeric_limits<std::int64_t>::max)() / span
            || value < (std::numeric_limits<std::int64_t>::min)() / span)
            return false;
        result = value * span;
        return true;
    };
    GridCoordinate origin;
    if (!scale(coordinate.x, origin.x) || !scale(coordinate.z, origin.z))
        return false;
    std::vector<CityAnchor> settlements;
    for (int z = 0; z < span; ++z)
    {
        for (int x = 0; x < span; ++x)
        {
            GridCoordinate region;
            if (!TryAdd(origin.x, x, region.x)
                || !TryAdd(origin.z, z, region.z))
                return false;
            if (level != 1)
            {
                std::vector<CityAnchor> cities;
                if (!queryCities(region, cities))
                    return false;
                settlements.insert(settlements.end(), cities.begin(), cities.end());
            }
            else
            {
                std::shared_ptr<const TransportNetwork> child;
                if (!TryLoadRegionalPlan(region, queryCities, child, stats, 2))
                    return false;
                const CityAnchor* representative =
                    SelectRegionalRepresentative(child->settlements);
                if (representative)
                    settlements.push_back(*representative);
            }
        }
    }
    auto plan = std::make_shared<TransportNetwork>();
    if (level == 2)
    {
        const auto* representative = SelectRegionalRepresentative(settlements);
        if (representative)
            plan->settlements.push_back(*representative);
    }
    else if (!TryBuildTopology(std::move(settlements), *plan))
        return false;
    output = plan;
    if (cacheMacroRoutes_)
    {
        std::lock_guard<std::mutex> lock(planCacheMutex_);
        const auto found = cachedPlans_.find(key);
        if (found != cachedPlans_.end())
        {
            recentPlans_.splice(recentPlans_.begin(), recentPlans_,
                found->second.recent);
            output = found->second.network;
        }
        else
        {
            recentPlans_.push_front(key);
            CachedPlan cached;
            cached.network = std::move(plan);
            cached.recent = recentPlans_.begin();
            cachedPlans_.emplace(key, std::move(cached));
            if (cachedPlans_.size() > kMaximumCachedPlans)
            {
                cachedPlans_.erase(recentPlans_.back());
                recentPlans_.pop_back();
            }
        }
    }
    return true;
}

bool TransportGenerator::TryGenerateMacroRegion(GridCoordinate center,
    TransportNetwork& output, TransportGenerationStats* stats) const
{
    return TryGenerateConnectedMacroRegion(center, output, stats);
}

bool TransportGenerator::TryGenerateRegionalPlan(GridCoordinate center,
    TransportNetwork& output, TransportGenerationStats* stats) const
{
    return TryGenerateRegionalImpl(center, output, stats, true, nullptr);
}

bool TransportGenerator::TryGenerateConnectedMacroRegion(GridCoordinate center,
    TransportNetwork& output, TransportGenerationStats* stats) const
{
    using Clock = std::chrono::steady_clock;
    TransportNetwork generated;
    std::optional<CityAnchor> representative;
    // Valid macro addresses exactly partition the signed meter domain.
    constexpr auto minimumMacro = (std::numeric_limits<std::int64_t>::min)()
        / kMacroRegionSize;
    constexpr auto maximumMacro = (std::numeric_limits<std::int64_t>::max)()
        / kMacroRegionSize;
    if (center.x < minimumMacro || center.x > maximumMacro
        || center.z < minimumMacro || center.z > maximumMacro)
        return false;
    if (!TryGenerateRegionalImpl(center, generated, stats, false, &representative))
        return false;
    const GridCoordinate cell = { FloorDiv(center.x, kBackboneCellMacroRegions),
        FloorDiv(center.z, kBackboneCellMacroRegions) };
    TransportNetwork corridors;
    TransportJunction hub;
    if (!TryMakeTransportJunction(cell, worldSeed_, version_, hub))
        return false;
    corridors.junctions.push_back(hub);
    const auto addLink = [&](std::uint64_t a, std::uint64_t b, RoadClass roadClass)
    {
        TransportLink link;
        link.settlementA = (std::min)(a, b);
        link.settlementB = (std::max)(a, b);
        link.id = LinkId(worldSeed_, version_, a, b);
        link.roadClass = roadClass;
        corridors.links.push_back(std::move(link));
    };
    for (const auto neighbor : TransportBackboneNeighbors(cell))
    {
        TransportJunction destination;
        if (!TryMakeTransportJunction(neighbor, worldSeed_, version_, destination))
            return false;
        corridors.junctions.push_back(destination);
        addLink(hub.id, destination.id, RoadClass::Interstate);
    }
    if (representative)
    {
        corridors.settlements.push_back(*representative);
        addLink(representative->id, hub.id,
            representative->type >= SettlementType::Town
                ? RoadClass::Highway : RoadClass::LocalRoad);
        generated.backboneRepresentative = representative->id;
    }
    for (const auto& city : generated.settlements)
    {
        if (std::any_of(corridors.junctions.begin(), corridors.junctions.end(),
            [&city](const TransportJunction& junction) { return junction.id == city.id; }))
            return false;
    }
    const auto start = Clock::now();
    if (!TryMaterializeRoutes(corridors, cacheMacroRoutes_, stats))
        return false;
    if (stats)
        stats->routeMilliseconds += Milliseconds(start, Clock::now());
    generated.links.insert(generated.links.end(),
        std::make_move_iterator(corridors.links.begin()),
        std::make_move_iterator(corridors.links.end()));
    std::sort(generated.links.begin(), generated.links.end(),
        [](const TransportLink& a, const TransportLink& b) { return a.id < b.id; });
    if (std::adjacent_find(generated.links.begin(), generated.links.end(),
        [](const TransportLink& a, const TransportLink& b) { return a.id == b.id; })
        != generated.links.end())
        return false;
    generated.junctions = std::move(corridors.junctions);
    std::sort(generated.junctions.begin(), generated.junctions.end(),
        [](const TransportJunction& a, const TransportJunction& b) { return a.id < b.id; });
    generated.globalBackbone = true;
    generated.backboneCell = cell;
    generated.gatewaySearchExhausted = false;
    output = std::move(generated);
    return true;
}

bool TransportGenerator::TryGenerateRegionalImpl(GridCoordinate center,
    TransportNetwork& output, TransportGenerationStats* stats,
    bool includeParentPlans, std::optional<CityAnchor>* ownedRepresentative) const
{
    using Clock = std::chrono::steady_clock;
    if (stats)
        *stats = TransportGenerationStats{};
    if (!settlements_)
        return false;
    const SettlementSource queryCities = [this, stats, includeParentPlans](GridCoordinate coordinate,
        std::vector<CityAnchor>& cities)
    {
        if (!includeParentPlans)
        {
            constexpr auto minimum = (std::numeric_limits<std::int64_t>::min)() / kMacroRegionSize;
            constexpr auto maximum = (std::numeric_limits<std::int64_t>::max)() / kMacroRegionSize;
            if (coordinate.x < minimum || coordinate.x > maximum
                || coordinate.z < minimum || coordinate.z > maximum)
            {
                cities.clear();
                return true;
            }
        }
        if (!stats)
            return settlements_(coordinate, cities);
        const auto start = Clock::now();
        const bool success = settlements_(coordinate, cities);
        stats->cityLookupMilliseconds += Milliseconds(start, Clock::now());
        ++stats->cityRegionQueries;
        return success;
    };
    std::vector<CityAnchor> settlements;
    if (!queryCities(center, settlements))
        return false;
    if (settlements.empty())
    {
        output = TransportNetwork{};
        return true;
    }
    const std::vector<CityAnchor> ownedCities = settlements;
    for (std::int64_t dz = -1; dz <= 1; ++dz)
    {
        for (std::int64_t dx = -1; dx <= 1; ++dx)
        {
            if (dx == 0 && dz == 0)
                continue;
            GridCoordinate coordinate;
            if (!TryAdd(center.x, dx, coordinate.x)
                || !TryAdd(center.z, dz, coordinate.z))
                return false;
            std::vector<CityAnchor> local;
            if (!queryCities(coordinate, local))
                return false;
            settlements.insert(settlements.end(), local.begin(), local.end());
        }
    }
    TransportNetwork generated;
    generated.settlements = std::move(settlements);
    std::set<std::uint64_t> ownedIds;
    for (const CityAnchor& city : generated.settlements)
    {
        const GridCoordinate owner = GridAt(city.position, kMacroRegionSize);
        if (owner.x == center.x && owner.z == center.z)
            ownedIds.insert(city.id);
    }
    std::set<std::uint64_t> linkIds;

    // Each region owns its internal MST and economic links. Cross-region
    // connections use symmetric pair rules below, not a 3x3 MST whose edge
    // selection changes with the endpoint's surrounding neighborhood.
    TransportNetwork local;
    const auto localTopologyStart = stats ? Clock::now()
        : Clock::time_point{};
    if (!TryBuildTopology(ownedCities, local))
        return false;
    if (stats)
        stats->topologyMilliseconds += Milliseconds(localTopologyStart,
            Clock::now());
    for (const TransportLink& link : local.links)
    {
        if (linkIds.insert(link.id).second)
            generated.links.push_back(link);
    }

    // Scan from both ends of a sparse corridor. Each endpoint can reproduce
    // the same stable link even when the other endpoint is outside the view.
    const auto gatewayStart = stats ? Clock::now() : Clock::time_point{};
    constexpr std::int64_t directions[][2] = {
        { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 },
        { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 },
        { 2, 1 }, { 2, -1 }, { -2, 1 }, { -2, -1 },
        { 1, 2 }, { 1, -2 }, { -1, 2 }, { -1, -2 }
    };
    std::map<std::pair<std::int64_t, std::int64_t>,
        std::vector<CityAnchor>> distantCities;
    const auto loadDistant = [&queryCities, &distantCities](GridCoordinate coordinate,
        const std::vector<CityAnchor>*& cities) -> bool
    {
        const auto key = std::make_pair(coordinate.x, coordinate.z);
        auto found = distantCities.find(key);
        if (found == distantCities.end())
        {
            std::vector<CityAnchor> generatedCities;
            if (!queryCities(coordinate, generatedCities))
                return false;
            found = distantCities.emplace(key, std::move(generatedCities)).first;
        }
        cities = &found->second;
        return true;
    };
    const auto hasIntermediateCity = [this, &loadDistant, center](
        std::int64_t dx, std::int64_t dz, bool& occupied) -> bool
    {
        occupied = false;
        const std::int64_t backbone =
            parameters_.maximumBackboneGapMacroRegions;
        // The diameter disk extends outside the endpoints' bounding box.
        // Intersect both backbone windows, then test the disk exactly.
        for (std::int64_t betweenZ = (std::max)(-backbone, dz - backbone);
            betweenZ <= (std::min)(backbone, dz + backbone); ++betweenZ)
        {
            for (std::int64_t betweenX = (std::max)(-backbone, dx - backbone);
                betweenX <= (std::min)(backbone, dx + backbone); ++betweenX)
            {
                if ((betweenX == 0 && betweenZ == 0)
                    || (betweenX == dx && betweenZ == dz)
                    || betweenX * (betweenX - dx)
                        + betweenZ * (betweenZ - dz) > 0)
                    continue;
                // Remove a long link only when both shorter hops remain
                // inside the full off-axis backbone search range.
                GridCoordinate intermediate;
                if (!TryAdd(center.x, betweenX, intermediate.x)
                    || !TryAdd(center.z, betweenZ, intermediate.z))
                    continue;
                const std::vector<CityAnchor>* cities = nullptr;
                if (!loadDistant(intermediate, cities))
                    return false;
                if (!cities->empty())
                {
                    occupied = true;
                    return true;
                }
            }
        }
        return true;
    };
    for (const auto& direction : directions)
    {
        // Limit the longest axis, not the number of steps: a 2:1 ray must
        // remain inside the configured macro-region search boundary.
        const int maximumStep = parameters_.maximumRegionalGapMacroRegions
            / static_cast<int>((std::max)(std::abs(direction[0]),
                std::abs(direction[1])));
        for (int step = 1; step <= maximumStep;
            ++step)
        {
            GridCoordinate neighbor;
            if (!TryAdd(center.x, direction[0] * step, neighbor.x)
                || !TryAdd(center.z, direction[1] * step, neighbor.z))
                break;
            std::vector<CityAnchor> adjacent;
            const std::vector<CityAnchor>* candidates = &adjacent;
            if (step == 1 && (std::max)(std::abs(direction[0]),
                std::abs(direction[1])) <= 1)
            {
                for (const CityAnchor& city : generated.settlements)
                {
                    const GridCoordinate owner = GridAt(city.position,
                        kMacroRegionSize);
                    if (owner.x == neighbor.x && owner.z == neighbor.z)
                        adjacent.push_back(city);
                }
            }
            else if (!loadDistant(neighbor, candidates))
                return false;
            if (candidates->empty())
                continue;

            // Preserve immediate neighborhood roads, but a distant direct
            // road is redundant when another city occupies its diameter.
            if ((std::max)(std::abs(direction[0] * step),
                std::abs(direction[1] * step)) > 1)
            {
                bool blocked = false;
                if (!hasIntermediateCity(direction[0] * step,
                    direction[1] * step, blocked))
                    return false;
                if (blocked)
                    break;
            }

            const CityAnchor* bestA = nullptr;
            const CityAnchor* bestB = nullptr;
            double bestDistance = (std::numeric_limits<double>::infinity)();
            for (const CityAnchor& a : ownedCities)
            {
                for (const CityAnchor& b : *candidates)
                {
                    const double distance = Distance(a.position, b.position);
                    const auto ids = std::make_pair((std::min)(a.id, b.id),
                        (std::max)(a.id, b.id));
                    const auto bestIds = bestA
                        ? std::make_pair((std::min)(bestA->id, bestB->id),
                            (std::max)(bestA->id, bestB->id))
                        : std::pair<std::uint64_t, std::uint64_t>{};
                    if (distance < bestDistance
                        || (distance == bestDistance && bestA
                            && ids < bestIds))
                    {
                        bestA = &a;
                        bestB = &b;
                        bestDistance = distance;
                    }
                }
            }
            if (std::none_of(generated.settlements.begin(),
                generated.settlements.end(), [bestB](const CityAnchor& city)
                { return city.id == bestB->id; }))
                generated.settlements.push_back(*bestB);
            TransportLink link = MakeLink(worldSeed_, version_, *bestA, *bestB);
            if (linkIds.insert(link.id).second)
                generated.links.push_back(std::move(link));
            break;
        }
    }
    // A nearest-neighbor fallback made links one-sided when the far endpoint
    // already had a local gateway. The empty-diameter rule is symmetric: both
    // endpoints see the same nearby regions and emit the same sparse edge.
    for (int radius = 2;
        radius <= parameters_.maximumBackboneGapMacroRegions; ++radius)
    {
        for (int dz = -radius; dz <= radius; ++dz)
        {
            for (int dx = -radius; dx <= radius; ++dx)
            {
                if ((std::max)(std::abs(dx), std::abs(dz)) != radius)
                    continue;
                GridCoordinate neighbor;
                if (!TryAdd(center.x, dx, neighbor.x)
                    || !TryAdd(center.z, dz, neighbor.z))
                    continue;
                const std::vector<CityAnchor>* candidates = nullptr;
                if (!loadDistant(neighbor, candidates))
                    return false;
                if (candidates->empty())
                    continue;
                bool blocked = false;
                if (!hasIntermediateCity(dx, dz, blocked))
                    return false;
                if (blocked)
                    continue;
                const CityAnchor* bestA = nullptr;
                const CityAnchor* bestB = nullptr;
                double bestDistance = (std::numeric_limits<double>::infinity)();
                for (const CityAnchor& a : ownedCities)
                {
                    for (const CityAnchor& b : *candidates)
                    {
                        const double distance = Distance(a.position, b.position);
                        const std::pair<std::uint64_t, std::uint64_t> ids =
                            { (std::min)(a.id, b.id),
                                (std::max)(a.id, b.id) };
                        const std::pair<std::uint64_t, std::uint64_t> bestIds =
                            bestA ? std::make_pair(
                                (std::min)(bestA->id, bestB->id),
                                (std::max)(bestA->id, bestB->id))
                                : std::pair<std::uint64_t, std::uint64_t>{};
                        if (distance < bestDistance
                            || (distance == bestDistance && bestA
                                && ids < bestIds))
                        {
                            bestA = &a;
                            bestB = &b;
                            bestDistance = distance;
                        }
                    }
                }
                const auto existing = std::find_if(generated.settlements.begin(),
                    generated.settlements.end(), [bestB](const CityAnchor& city)
                    { return city.id == bestB->id; });
                if (existing == generated.settlements.end())
                    generated.settlements.push_back(*bestB);
                TransportLink link = MakeLink(worldSeed_, version_, *bestA,
                    *bestB);
                if (linkIds.insert(link.id).second)
                    generated.links.push_back(std::move(link));
            }
        }
    }
    if (stats)
        stats->gatewayMilliseconds = Milliseconds(gatewayStart, Clock::now());
    const auto planningStart = stats ? Clock::now() : Clock::time_point{};
    const GridCoordinate planCoordinate = {
        FloorDiv(center.x, parameters_.planningRegionMacroRegions),
        FloorDiv(center.z, parameters_.planningRegionMacroRegions)
    };
    std::shared_ptr<const TransportNetwork> plan;
    if (!TryLoadRegionalPlan(planCoordinate, queryCities, plan, stats))
        return false;
    const auto includeCity = [&generated](const CityAnchor& city)
    {
        if (std::none_of(generated.settlements.begin(),
            generated.settlements.end(), [&city](const CityAnchor& existing)
            { return existing.id == city.id; }))
            generated.settlements.push_back(city);
    };
    std::map<std::uint64_t, const CityAnchor*> plannedCities;
    for (const CityAnchor& city : plan->settlements)
        plannedCities.emplace(city.id, &city);
    for (const TransportLink& link : plan->links)
    {
        if ((ownedIds.count(link.settlementA) != 0
            || ownedIds.count(link.settlementB) != 0)
            && linkIds.insert(link.id).second)
        {
            includeCity(*plannedCities.at(link.settlementA));
            includeCity(*plannedCities.at(link.settlementB));
            generated.links.push_back(link);
        }
    }
    // Every city reaches its plan's canonical representative through the MST.
    // Only that representative owns the inter-plan links, so both endpoint
    // regions reproduce identical links without materializing the entire plan.
    const CityAnchor* representative = SelectRegionalRepresentative(plan->settlements);
    if (ownedRepresentative && representative && ownedIds.count(representative->id) != 0)
        *ownedRepresentative = *representative;
    if (includeParentPlans && representative && ownedIds.count(representative->id) != 0)
    {
        // Parent topology uses only the canonical child representatives. Its
        // MST crosses empty child tiles in arbitrary directions, but does not
        // require materializing any unrelated long-distance routes.
        const GridCoordinate parentCoordinate = {
            FloorDiv(planCoordinate.x, parameters_.parentPlanningRegionSide),
            FloorDiv(planCoordinate.z, parameters_.parentPlanningRegionSide)
        };
        std::shared_ptr<const TransportNetwork> parent;
        if (!TryLoadRegionalPlan(parentCoordinate, queryCities, parent, stats, 1))
            return false;
        std::map<std::uint64_t, const CityAnchor*> parentCities;
        for (const CityAnchor& city : parent->settlements)
            parentCities.emplace(city.id, &city);
        for (const TransportLink& link : parent->links)
        {
            if ((link.settlementA == representative->id
                || link.settlementB == representative->id)
                && linkIds.insert(link.id).second)
            {
                includeCity(*parentCities.at(link.settlementA));
                includeCity(*parentCities.at(link.settlementB));
                generated.links.push_back(link);
            }
        }
        const auto connectNeighbors = [&](GridCoordinate origin,
            const CityAnchor& source, int level)
        {
            // Keep this call's eight neighbor summaries alive while checking
            // corners. Loading their children can evict earlier summaries
            // from the shared LRU; that must not cause repeated parent scans.
            std::map<std::pair<std::int64_t, std::int64_t>,
                std::shared_ptr<const TransportNetwork>> neighbors;
            const auto loadNeighbor = [&](GridCoordinate coordinate,
                std::shared_ptr<const TransportNetwork>& result)
            {
                const auto key = std::make_pair(coordinate.x, coordinate.z);
                const auto found = neighbors.find(key);
                if (found != neighbors.end())
                {
                    result = found->second;
                    if (stats)
                        ++stats->planningCacheHits;
                    return true;
                }
                if (!TryLoadRegionalPlan(coordinate, queryCities, result, stats, level))
                    return false;
                neighbors.emplace(key, result);
                return true;
            };
            for (int dz = -1; dz <= 1; ++dz)
            {
                for (int dx = -1; dx <= 1; ++dx)
                {
                    if (dx == 0 && dz == 0)
                        continue;
                    GridCoordinate neighbor;
                    if (!TryAdd(origin.x, dx, neighbor.x)
                        || !TryAdd(origin.z, dz, neighbor.z))
                        continue;
                    std::shared_ptr<const TransportNetwork> other;
                    if (!loadNeighbor(neighbor, other))
                        return false;
                    if (other->settlements.empty())
                        continue;
                    if (dx != 0 && dz != 0)
                    {
                        std::shared_ptr<const TransportNetwork> sideX;
                        std::shared_ptr<const TransportNetwork> sideZ;
                        if (!loadNeighbor({ neighbor.x, origin.z }, sideX)
                            || !loadNeighbor({ origin.x, neighbor.z }, sideZ))
                            return false;
                        // Both endpoints see the same two corner plans. An
                        // occupied corner already supplies two cardinal hops.
                        if (!sideX->settlements.empty() || !sideZ->settlements.empty())
                            continue;
                    }
                    const CityAnchor& destination =
                        *SelectRegionalRepresentative(other->settlements);
                    TransportLink link = MakeLink(worldSeed_, version_,
                        source, destination);
                    if (linkIds.insert(link.id).second)
                    {
                        includeCity(destination);
                        generated.links.push_back(std::move(link));
                    }
                }
            }
            return true;
        };
        if (!connectNeighbors(planCoordinate, *representative, 0))
            return false;
        const auto* parentRepresentative =
            SelectRegionalRepresentative(parent->settlements);
        // All child representatives already reach this hub through the parent
        // MST. Both parent endpoints use the same rank and corner rule.
        if (parentRepresentative && parentRepresentative->id == representative->id
            && !connectNeighbors(parentCoordinate, *parentRepresentative, 1))
            return false;
    }
    if (stats)
        stats->planningMilliseconds = Milliseconds(planningStart, Clock::now());
    std::sort(generated.settlements.begin(), generated.settlements.end(),
        [](const CityAnchor& a, const CityAnchor& b)
        { return a.id < b.id; });
    std::sort(generated.links.begin(), generated.links.end(),
        [](const TransportLink& a, const TransportLink& b)
        { return a.id < b.id; });
    generated.gatewaySearchExhausted = std::none_of(generated.links.begin(),
        generated.links.end(), [&ownedIds](const TransportLink& link)
        {
            return (ownedIds.count(link.settlementA) != 0
                    && ownedIds.count(link.settlementB) == 0)
                || (ownedIds.count(link.settlementB) != 0
                    && ownedIds.count(link.settlementA) == 0);
        });
    const auto routeStart = stats ? Clock::now() : Clock::time_point{};
    if (!TryMaterializeRoutes(generated, cacheMacroRoutes_, stats))
        return false;
    if (stats)
        stats->routeMilliseconds = Milliseconds(routeStart, Clock::now());
    output = std::move(generated);
    return true;
}

bool TransportGenerator::TryBuildNetwork(std::vector<CityAnchor> settlements,
    TransportNetwork& output) const
{
    TransportNetwork generated;
    if (!TryBuildTopology(std::move(settlements), generated)
        || !TryMaterializeRoutes(generated, false))
        return false;
    output = std::move(generated);
    return true;
}

bool TransportGenerator::TryBuildTopology(std::vector<CityAnchor> settlements,
    TransportNetwork& output) const
{
    if (!terrainSource_ || parameters_.routeCellMeters <= 0
        || parameters_.routeMarginCells < 0
        || parameters_.maximumRouteSideCells <= 0
        || parameters_.maximumBackboneGapMacroRegions < 1
        || parameters_.maximumBackboneGapMacroRegions > 8
        || parameters_.maximumRegionalGapMacroRegions
            < parameters_.maximumBackboneGapMacroRegions
        || parameters_.maximumRegionalGapMacroRegions > 16
        || parameters_.planningRegionMacroRegions < 1
        || parameters_.planningRegionMacroRegions > 32
        || parameters_.parentPlanningRegionSide < 1
        || parameters_.parentPlanningRegionSide > 4
        || parameters_.regionalRouteCellMeters < parameters_.routeCellMeters
        || parameters_.regionalRouteCellMeters
            % parameters_.routeCellMeters != 0
        || static_cast<std::int64_t>(parameters_.maximumRouteSideCells)
            <= 2LL * parameters_.routeMarginCells + 4
        || static_cast<double>(parameters_.regionalRouteCellMeters)
            > (static_cast<double>(parameters_.maximumRouteSideCells)
                - 2.0 * parameters_.routeMarginCells - 3.0)
                * parameters_.routeCellMeters
        || parameters_.surfaceProbeMeters < 256
        || parameters_.surfaceProbeMeters > parameters_.routeCellMeters
        || !std::isfinite(parameters_.maximumBridgeSpanMeters)
        || parameters_.maximumBridgeSpanMeters <= 0.0f
        || !std::isfinite(parameters_.highwayTerrainPenaltyScale)
        || !std::isfinite(parameters_.interstateTerrainPenaltyScale)
        || !std::isfinite(parameters_.corporateTerrainPenaltyScale)
        || parameters_.highwayTerrainPenaltyScale < 0.0f
        || parameters_.interstateTerrainPenaltyScale < 0.0f
        || parameters_.corporateTerrainPenaltyScale < 0.0f)
        return false;
    std::sort(settlements.begin(), settlements.end(),
        [](const CityAnchor& a, const CityAnchor& b) { return a.id < b.id; });
    if (std::adjacent_find(settlements.begin(), settlements.end(),
        [](const CityAnchor& a, const CityAnchor& b) { return a.id == b.id; })
        != settlements.end())
        return false;

    std::vector<CandidateEdge> candidates;
    for (std::size_t a = 0; a < settlements.size(); ++a)
    {
        for (std::size_t b = a + 1; b < settlements.size(); ++b)
        {
            const double distance = Distance(settlements[a].position,
                settlements[b].position);
            if (distance == 0.0)
                return false;
            const double population = settlements[a].populationPotential
                + settlements[b].populationPotential;
            const double resourceComplement = std::fabs(
                settlements[a].site.resourceAccess
                - settlements[b].site.resourceAccess);
            const double industryBonus = FreightCandidate(settlements[a],
                settlements[b]) ? 0.35 : 0.0;
            candidates.push_back({ a, b, distance,
                population + resourceComplement + industryBonus });
        }
    }
    std::sort(candidates.begin(), candidates.end(),
        [](const CandidateEdge& a, const CandidateEdge& b)
        {
            if (a.distance != b.distance)
                return a.distance < b.distance;
            if (a.a != b.a)
                return a.a < b.a;
            return a.b < b.b;
        });

    std::vector<std::size_t> parents(settlements.size());
    for (std::size_t i = 0; i < parents.size(); ++i)
        parents[i] = i;
    std::vector<CandidateEdge> selected;
    std::set<std::pair<std::size_t, std::size_t>> selectedPairs;
    for (const CandidateEdge& edge : candidates)
    {
        const std::size_t a = Root(parents, edge.a);
        const std::size_t b = Root(parents, edge.b);
        if (a != b)
        {
            parents[b] = a;
            selected.push_back(edge);
            selectedPairs.insert({ edge.a, edge.b });
        }
    }
    std::vector<int> degree(settlements.size(), 0);
    for (const CandidateEdge& edge : selected)
    {
        ++degree[edge.a];
        ++degree[edge.b];
    }
    for (const CandidateEdge& edge : candidates)
    {
        if (selectedPairs.count({ edge.a, edge.b }) != 0
            || edge.distance > parameters_.economicLinkMaximumDistanceMeters
            || edge.value < parameters_.economicLinkMinimumValue
            || degree[edge.a] >= 3 || degree[edge.b] >= 3)
            continue;
        selected.push_back(edge);
        ++degree[edge.a];
        ++degree[edge.b];
    }

    TransportNetwork generated;
    generated.settlements = std::move(settlements);
    for (const CandidateEdge& edge : selected)
    {
        const CityAnchor& a = generated.settlements[edge.a];
        const CityAnchor& b = generated.settlements[edge.b];
        generated.links.push_back(MakeLink(worldSeed_, version_, a, b));
    }
    std::sort(generated.links.begin(), generated.links.end(),
        [](const TransportLink& a, const TransportLink& b)
        { return a.id < b.id; });
    output = std::move(generated);
    return true;
}

bool TransportGenerator::TryMaterializeRoutes(TransportNetwork& network,
    bool useCache, TransportGenerationStats* stats) const
{
    std::map<std::uint64_t, WorldPosition> positions;
    for (const CityAnchor& city : network.settlements)
        positions[city.id] = city.position;
    for (const auto& junction : network.junctions)
    {
        if (!positions.emplace(junction.id, junction.position).second)
            return false;
    }
    for (TransportLink& link : network.links)
    {
        const auto a = positions.find(link.settlementA);
        const auto b = positions.find(link.settlementB);
        if (a == positions.end() || b == positions.end())
            return false;
        if (useCache)
        {
            std::lock_guard<std::mutex> lock(routeCacheMutex_);
            const auto found = cachedRoutes_.find(link.id);
            if (found != cachedRoutes_.end()
                && found->second.link.settlementA == link.settlementA
                && found->second.link.settlementB == link.settlementB
                && found->second.link.roadClass == link.roadClass
                && !found->second.link.route.empty()
                && SamePosition(found->second.link.route.front(), a->second)
                && SamePosition(found->second.link.route.back(), b->second))
            {
                recentRoutes_.splice(recentRoutes_.begin(), recentRoutes_,
                    found->second.recent);
                link.route = found->second.link.route;
                link.routeSurfaces = found->second.link.routeSurfaces;
                link.crossedChunks = found->second.link.crossedChunks;
                if (std::find(link.routeSurfaces.begin(),
                    link.routeSurfaces.end(), RouteSurface::Ferry)
                    != link.routeSurfaces.end())
                    link.hasFreightRail = false;
                if (stats)
                    ++stats->routeCacheHits;
                continue;
            }
        }
        if (stats)
            ++stats->routeComputations;
        if (SamePosition(a->second, b->second))
        {
            // Co-located city and junction are a logical transfer, not a road
            // segment. Keep both endpoint IDs without inventing a detour.
            if (network.junctions.empty())
                return false;
            link.route = { a->second, b->second };
        }
        else if (!TryRoute(a->second, b->second, link.roadClass, link.route))
            return false;
        ClassifyRouteSurfaces(link);
        if (std::find(link.routeSurfaces.begin(), link.routeSurfaces.end(),
            RouteSurface::Ferry) != link.routeSurfaces.end())
            link.hasFreightRail = false;
        CollectTransportChunks(link.route, link.crossedChunks);
        if (useCache)
        {
            std::lock_guard<std::mutex> lock(routeCacheMutex_);
            if (cachedRoutes_.count(link.id) == 0)
            {
                recentRoutes_.push_front(link.id);
                CachedRoute cached;
                cached.link = link;
                cached.recent = recentRoutes_.begin();
                cachedRoutes_.emplace(link.id, std::move(cached));
                if (cachedRoutes_.size() > kMaximumCachedRoutes)
                {
                    cachedRoutes_.erase(recentRoutes_.back());
                    recentRoutes_.pop_back();
                }
            }
        }
    }
    return true;
}

bool TransportGenerator::TryRoute(WorldPosition a, WorldPosition b,
    RoadClass roadClass,
    std::vector<WorldPosition>& output, int depth) const
{
    constexpr int kMaximumRouteHierarchyDepth = 8;
    if (depth >= kMaximumRouteHierarchyDepth)
        return false;
    std::vector<WorldPosition> direct;
    if (TryRouteWindow(a, b, roadClass, parameters_.routeCellMeters, direct))
    {
        output = std::move(direct);
        return true;
    }

    std::vector<WorldPosition> coarse;
    std::int64_t spacing = parameters_.regionalRouteCellMeters;
    bool planned = false;
    for (int level = 0; level < kMaximumRouteHierarchyDepth; ++level)
    {
        if (TryRouteWindow(a, b, roadClass, spacing, coarse))
        {
            planned = true;
            break;
        }
        if (spacing > (std::numeric_limits<std::int64_t>::max)() / 2)
            break;
        spacing *= 2;
    }
    if (!planned)
        return false;
    const int availableFineCells = parameters_.maximumRouteSideCells
        - 2 * parameters_.routeMarginCells - 3;
    const int maximumCoarseSteps = static_cast<int>(
        static_cast<double>(availableFineCells)
        * parameters_.routeCellMeters / spacing);
    const std::size_t stride = static_cast<std::size_t>(
        (std::min)(12, (std::max)(1, maximumCoarseSteps)));
    std::vector<WorldPosition> refined;
    for (std::size_t first = 0; first + 1 < coarse.size();)
    {
        const std::size_t last = (std::min)(first + stride,
            coarse.size() - 1);
        std::vector<WorldPosition> section;
        if (!TryRoute(coarse[first], coarse[last], roadClass, section, depth + 1))
            return false;
        if (refined.empty())
            refined = std::move(section);
        else
            refined.insert(refined.end(), section.begin() + 1,
                section.end());
        first = last;
    }
    output = std::move(refined);
    return true;
}

bool TransportGenerator::TryRouteWindow(WorldPosition a, WorldPosition b,
    RoadClass roadClass, std::int64_t spacing,
    std::vector<WorldPosition>& output) const
{
    float terrainPenaltyScale = 1.0f;
    if (roadClass == RoadClass::Highway)
        terrainPenaltyScale = parameters_.highwayTerrainPenaltyScale;
    else if (roadClass == RoadClass::Interstate)
        terrainPenaltyScale = parameters_.interstateTerrainPenaltyScale;
    else if (roadClass == RoadClass::CorporateExpressway)
        terrainPenaltyScale = parameters_.corporateTerrainPenaltyScale;
    const GridCoordinate start = GridAt(a, spacing);
    const GridCoordinate goal = GridAt(b, spacing);
    const auto minimum = (std::numeric_limits<std::int64_t>::min)() / spacing;
    const auto maximum = ((std::numeric_limits<std::int64_t>::max)() - spacing / 2) / spacing;
    if (start.x < minimum || start.x > maximum || start.z < minimum || start.z > maximum
        || goal.x < minimum || goal.x > maximum || goal.z < minimum || goal.z > maximum)
        return false;
    const auto lower = [&](std::int64_t value)
    { return value < minimum + parameters_.routeMarginCells ? minimum
        : value - parameters_.routeMarginCells; };
    const auto upper = [&](std::int64_t value)
    { return value > maximum - parameters_.routeMarginCells ? maximum
        : value + parameters_.routeMarginCells; };
    const auto minX = lower((std::min)(start.x, goal.x));
    const auto minZ = lower((std::min)(start.z, goal.z));
    const auto maxX = upper((std::max)(start.x, goal.x));
    const auto maxZ = upper((std::max)(start.z, goal.z));
    if (static_cast<long double>(maxX) - minX + 1 > parameters_.maximumRouteSideCells
        || static_cast<long double>(maxZ) - minZ + 1 > parameters_.maximumRouteSideCells)
        return false;
    const std::int64_t width64 = maxX - minX + 1;
    const std::int64_t height64 = maxZ - minZ + 1;
    const int width = static_cast<int>(width64);
    const int height = static_cast<int>(height64);
    const int startIndex = static_cast<int>((start.z - minZ) * width + start.x - minX);
    const int goalIndex = static_cast<int>((goal.z - minZ) * width + goal.x - minX);
    const int count = width * height;
    const double infinity = (std::numeric_limits<double>::infinity)();
    std::vector<double> costs(count, infinity);
    std::vector<int> previous(count, -1);
    std::vector<TerrainSample> terrainCache(count);
    std::vector<std::uint8_t> sampled(count, 0);
    const auto sampleAt = [&](int index) -> const TerrainSample&
    {
        if (!sampled[index])
        {
            const int x = index % width;
            const int z = index / width;
            terrainCache[index] = terrainSource_({
                (minX + x) * spacing + spacing / 2,
                (minZ + z) * spacing + spacing / 2 });
            sampled[index] = 1;
        }
        return terrainCache[index];
    };
    const auto heuristic = [&](int index)
    {
        const int x = index % width;
        const int z = index / width;
        return std::hypot(static_cast<double>(x - (goalIndex % width)),
            static_cast<double>(z - (goalIndex / width)));
    };
    using QueueItem = std::tuple<double, double, int>;
    std::priority_queue<QueueItem, std::vector<QueueItem>,
        std::greater<QueueItem>> open;
    costs[startIndex] = 0.0;
    open.push({ heuristic(startIndex), 0.0, startIndex });

    constexpr int offsets[8][2] = {
        { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 },
        { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 }
    };
    while (!open.empty())
    {
        const QueueItem current = open.top();
        open.pop();
        const int index = std::get<2>(current);
        if (std::get<1>(current) > costs[index])
            continue;
        if (index == goalIndex)
            break;
        const int x = index % width;
        const int z = index / width;
        const TerrainSample& fromTerrain = sampleAt(index);
        for (const auto& offset : offsets)
        {
            const int nx = x + offset[0];
            const int nz = z + offset[1];
            if (nx < 0 || nx >= width || nz < 0 || nz >= height)
                continue;
            const int neighbor = nz * width + nx;
            const TerrainSample& terrain = sampleAt(neighbor);
            const double slope = std::fabs(terrain.elevationMeters
                - fromTerrain.elevationMeters) / spacing;
            const double penalty = 1.0 + terrainPenaltyScale * (
                parameters_.slopePenalty * slope
                + (terrain.ocean || terrain.river
                    ? parameters_.waterPenalty : 0.0)
                + (terrain.biome == BiomeType::Mountain
                    ? parameters_.mountainPenalty : 0.0)
                + parameters_.mountainPenalty * terrain.mountainZone);
            const double distance = offset[0] != 0 && offset[1] != 0
                ? 1.4142135623730951 : 1.0;
            const double nextCost = costs[index] + distance * penalty;
            if (nextCost < costs[neighbor])
            {
                costs[neighbor] = nextCost;
                previous[neighbor] = index;
                open.push({ nextCost + heuristic(neighbor),
                    nextCost, neighbor });
            }
        }
    }
    if (!std::isfinite(costs[goalIndex]))
        return false;
    std::vector<WorldPosition> reversed;
    for (int index = goalIndex; index != startIndex; index = previous[index])
    {
        const int x = index % width;
        const int z = index / width;
        reversed.push_back({ (minX + x) * spacing + spacing / 2,
            (minZ + z) * spacing + spacing / 2 });
    }
    reversed.push_back({ start.x * spacing + spacing / 2,
        start.z * spacing + spacing / 2 });
    std::reverse(reversed.begin(), reversed.end());
    std::vector<WorldPosition> route;
    route.push_back(a);
    for (WorldPosition waypoint : reversed)
    {
        if (!SamePosition(route.back(), waypoint))
            route.push_back(waypoint);
    }
    if (!SamePosition(route.back(), b))
        route.push_back(b);
    output = std::move(route);
    return true;
}

void TransportGenerator::ClassifyRouteSurfaces(TransportLink& link) const
{
    const std::size_t segmentCount = link.route.size() - 1;
    link.routeSurfaces.assign(segmentCount, RouteSurface::Land);
    std::vector<double> lengths(segmentCount, 0.0);
    for (std::size_t i = 0; i < segmentCount; ++i)
    {
        const WorldPosition a = link.route[i];
        const WorldPosition b = link.route[i + 1];
        const double dx = TransportCoordinateDelta(a.x, b.x);
        const double dz = TransportCoordinateDelta(a.z, b.z);
        const double length = std::hypot(dx, dz);
        lengths[i] = length;
        const int probes = (std::max)(1, static_cast<int>(std::ceil(
            length / parameters_.surfaceProbeMeters)));
        bool river = false;
        bool ocean = false;
        for (int probe = 0; probe < probes; ++probe)
        {
            const double t = (static_cast<double>(probe) + 0.5) / probes;
            const TerrainSample sample = terrainSource_({
                a.x + static_cast<std::int64_t>(std::llround(dx * t)),
                a.z + static_cast<std::int64_t>(std::llround(dz * t)) });
            river = river || sample.river;
            ocean = ocean || sample.ocean;
        }
        link.routeSurfaces[i] = ocean ? RouteSurface::Ferry
            : (river ? RouteSurface::Bridge : RouteSurface::Land);
    }
    for (std::size_t first = 0; first < segmentCount;)
    {
        if (link.routeSurfaces[first] != RouteSurface::Ferry)
        {
            ++first;
            continue;
        }
        std::size_t last = first;
        double span = 0.0;
        while (last < segmentCount
            && link.routeSurfaces[last] == RouteSurface::Ferry)
            span += lengths[last++];
        if (span <= parameters_.maximumBridgeSpanMeters)
        {
            for (std::size_t i = first; i < last; ++i)
                link.routeSurfaces[i] = RouteSurface::Bridge;
        }
        first = last;
    }
}

void CollectTransportChunks(const std::vector<WorldPosition>& route,
    std::vector<GridCoordinate>& output)
{
    output.clear();
    std::set<std::pair<std::int64_t, std::int64_t>> visited;
    const auto add = [&visited, &output](GridCoordinate chunk)
    {
        if (visited.insert({ chunk.x, chunk.z }).second)
            output.push_back(chunk);
    };
    for (std::size_t i = 1; i < route.size(); ++i)
    {
        const WorldPosition a = route[i - 1];
        const WorldPosition b = route[i];
        const double dx = TransportCoordinateDelta(a.x, b.x);
        const double dz = TransportCoordinateDelta(a.z, b.z);
        GridCoordinate current = GridAt(a, kChunkSize);
        const GridCoordinate target = GridAt(b, kChunkSize);
        add(current);
        const int stepX = dx > 0.0 ? 1 : (dx < 0.0 ? -1 : 0);
        const int stepZ = dz > 0.0 ? 1 : (dz < 0.0 ? -1 : 0);
        const double infinity = (std::numeric_limits<double>::infinity)();
        double nextX = stepX == 0 ? infinity
            : ((stepX > 0 ? kChunkSize : 0) - FloorMod(a.x, kChunkSize)) / dx;
        double nextZ = stepZ == 0 ? infinity
            : ((stepZ > 0 ? kChunkSize : 0) - FloorMod(a.z, kChunkSize)) / dz;
        const double incrementX = stepX == 0 ? infinity
            : static_cast<double>(kChunkSize) / std::fabs(dx);
        const double incrementZ = stepZ == 0 ? infinity
            : static_cast<double>(kChunkSize) / std::fabs(dz);
        while (current.x != target.x || current.z != target.z)
        {
            const double crossingX = current.x == target.x ? infinity : nextX;
            const double crossingZ = current.z == target.z ? infinity : nextZ;
            const bool moveX = crossingX <= crossingZ;
            const bool moveZ = crossingZ <= crossingX;
            if (moveX)
            {
                current.x += stepX;
                nextX += incrementX;
            }
            if (moveZ)
            {
                current.z += stepZ;
                nextZ += incrementZ;
            }
            add(current);
        }
    }
}
}
