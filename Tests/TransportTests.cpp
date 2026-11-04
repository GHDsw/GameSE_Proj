#include <algorithm>
#include <cmath>
#include <cstdint>
#include <future>
#include <iostream>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "../SimpleGame/World/Transport.h"
#include "../SimpleGame/World/TransportAudit.h"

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

world::CityAnchor MakeCity(std::uint64_t id, std::int64_t x,
    std::int64_t z, world::SettlementType type,
    world::IndustryType industry)
{
    world::CityAnchor city;
    city.id = id;
    city.position = { x, z };
    city.type = type;
    city.populationPotential = 0.75f;
    city.site.resourceAccess = 0.7f;
    city.profile.primaryIndustry = industry;
    city.profile.corporateControl = 0.4f;
    return city;
}

std::uint64_t Fingerprint(const world::TransportNetwork& network)
{
    std::uint64_t hash = world::Mix64(
        network.gatewaySearchExhausted ? 1ULL : 0ULL);
    for (const world::TransportLink& link : network.links)
    {
        hash = world::Mix64(hash ^ link.id);
        hash = world::Mix64(hash ^ link.settlementA);
        hash = world::Mix64(hash ^ link.settlementB);
        hash = world::Mix64(hash ^ static_cast<std::uint64_t>(link.roadClass));
        hash = world::Mix64(hash ^ (link.hasFreightRail ? 1 : 0));
        for (world::RouteSurface surface : link.routeSurfaces)
            hash = world::Mix64(hash ^ static_cast<std::uint64_t>(surface));
        for (world::WorldPosition point : link.route)
        {
            hash = world::Mix64(hash ^ static_cast<std::uint64_t>(point.x));
            hash = world::Mix64(hash ^ static_cast<std::uint64_t>(point.z));
        }
        for (world::GridCoordinate chunk : link.crossedChunks)
        {
            hash = world::Mix64(hash ^ static_cast<std::uint64_t>(chunk.x));
            hash = world::Mix64(hash ^ static_cast<std::uint64_t>(chunk.z));
        }
    }
    return hash;
}

void TestTransport()
{
    const world::TerrainGenerator terrain;
    const world::CityGenerator cities(terrain);
    const world::TransportGenerator generator(terrain, cities);
    const std::vector<world::CityAnchor> settlements = {
        MakeCity(11, -42000, -18000, world::SettlementType::City,
            world::IndustryType::Extraction),
        MakeCity(22, 12000, -10000, world::SettlementType::MajorCity,
            world::IndustryType::Manufacturing),
        MakeCity(33, 61000, 14000, world::SettlementType::Town,
            world::IndustryType::Logistics),
        MakeCity(44, 20000, 63000, world::SettlementType::MegaCity,
            world::IndustryType::Services)
    };
    world::TransportNetwork network;
    Check(generator.TryBuildNetwork(settlements, network),
        "transport network generation succeeds");
    Check(network.links.size() >= settlements.size() - 1,
        "minimum connection count is present");

    std::map<std::uint64_t, world::WorldPosition> positions;
    for (const world::CityAnchor& city : settlements)
        positions[city.id] = city.position;
    std::map<std::uint64_t, std::set<std::uint64_t>> adjacency;
    std::set<std::uint64_t> ids;
    for (const world::TransportLink& link : network.links)
    {
        Check(ids.insert(link.id).second, "link IDs are unique");
        Check(link.settlementA != link.settlementB, "no self links");
        Check(link.route.size() >= 2, "route contains endpoints");
        Check(link.routeSurfaces.size() + 1 == link.route.size(),
            "each route segment has a surface type");
        if (link.route.size() >= 2)
        {
            const world::WorldPosition a = positions[link.settlementA];
            const world::WorldPosition b = positions[link.settlementB];
            Check(link.route.front().x == a.x && link.route.front().z == a.z,
                "route starts at first settlement");
            Check(link.route.back().x == b.x && link.route.back().z == b.z,
                "route ends at second settlement");
            const world::GridCoordinate first = world::GridAt(a, world::kChunkSize);
            const world::GridCoordinate last = world::GridAt(b, world::kChunkSize);
            const auto contains = [&link](world::GridCoordinate chunk)
            {
                return std::any_of(link.crossedChunks.begin(),
                    link.crossedChunks.end(), [chunk](world::GridCoordinate value)
                    { return value.x == chunk.x && value.z == chunk.z; });
            };
            Check(contains(first) && contains(last),
                "chunk coverage contains both route endpoints");
        }
        adjacency[link.settlementA].insert(link.settlementB);
        adjacency[link.settlementB].insert(link.settlementA);
    }
    std::set<std::uint64_t> reached;
    std::vector<std::uint64_t> pending = { settlements.front().id };
    while (!pending.empty())
    {
        const std::uint64_t current = pending.back();
        pending.pop_back();
        if (!reached.insert(current).second)
            continue;
        for (std::uint64_t neighbor : adjacency[current])
            pending.push_back(neighbor);
    }
    Check(reached.size() == settlements.size(),
        "all settlements are graph-connected");

    std::vector<world::CityAnchor> reversed = settlements;
    std::reverse(reversed.begin(), reversed.end());
    world::TransportNetwork reverseNetwork;
    Check(generator.TryBuildNetwork(reversed, reverseNetwork),
        "reverse-order generation succeeds");
    Check(Fingerprint(network) == Fingerprint(reverseNetwork),
        "input order does not change transport data");

    const auto worker = [&generator, &settlements]()
    {
        world::TransportNetwork generated;
        return generator.TryBuildNetwork(settlements, generated)
            ? Fingerprint(generated) : 0ULL;
    };
    auto first = std::async(std::launch::async, worker);
    auto second = std::async(std::launch::async, worker);
    Check(first.get() == second.get(),
        "parallel transport generation is deterministic");

    reversed.push_back(reversed.front());
    world::TransportNetwork untouched = network;
    Check(!generator.TryBuildNetwork(reversed, untouched),
        "duplicate settlement IDs are rejected");
    Check(Fingerprint(untouched) == Fingerprint(network),
        "failed generation preserves prior output");
}

void TestMacroRegionOwnership()
{
    const world::TerrainGenerator terrain;
    const world::CityGenerator cities(terrain);
    const world::TransportGenerator generator(terrain, cities);
    const std::vector<world::GridCoordinate> coordinates = {
        { -1, -1 }, { 0, -1 }, { 1, -1 },
        { -1, 0 }, { 0, 0 }, { 1, 0 },
        { -1, 1 }, { 0, 1 }, { 1, 1 }
    };
    std::map<std::pair<std::int64_t, std::int64_t>, std::uint64_t> snapshots;
    std::map<std::uint64_t, std::uint64_t> sharedLinks;
    std::map<std::pair<std::int64_t, std::int64_t>, std::set<std::uint64_t>> owned;
    std::map<std::uint64_t, std::pair<std::int64_t, std::int64_t>> ownersById;
    std::set<std::pair<std::uint64_t, std::uint64_t>> edges;
    for (world::GridCoordinate coordinate : coordinates)
    {
        world::TransportNetwork network;
        Check(generator.TryGenerateRegionalPlan(coordinate, network),
            "owned macro-region transport generates");
        snapshots[{ coordinate.x, coordinate.z }] = Fingerprint(network);
        std::map<std::uint64_t, world::GridCoordinate> owners;
        for (const world::CityAnchor& city : network.settlements)
        {
            const world::GridCoordinate owner = world::GridAt(city.position,
                world::kMacroRegionSize);
            owners[city.id] = owner;
            ownersById[city.id] = { owner.x, owner.z };
            if (owner.x == coordinate.x && owner.z == coordinate.z)
                owned[{ coordinate.x, coordinate.z }].insert(city.id);
        }
        std::set<std::uint64_t> localIds;
        for (const world::TransportLink& link : network.links)
        {
            const world::GridCoordinate a = owners[link.settlementA];
            const world::GridCoordinate b = owners[link.settlementB];
            Check((a.x == coordinate.x && a.z == coordinate.z)
                || (b.x == coordinate.x && b.z == coordinate.z),
                "macro region emits only incident links");
            Check(localIds.insert(link.id).second,
                "no duplicate link within a macro region");
            edges.insert({ link.settlementA, link.settlementB });
            world::TransportNetwork oneLink;
            oneLink.links.push_back(link);
            const std::uint64_t fingerprint = Fingerprint(oneLink);
            const auto previous = sharedLinks.find(link.id);
            if (previous != sharedLinks.end())
                Check(previous->second == fingerprint,
                    "shared border link has identical route and chunk coverage");
            else
                sharedLinks[link.id] = fingerprint;
        }
    }
    for (const auto& region : owned)
    {
        if (region.second.empty())
            continue;
        std::set<std::uint64_t> reached;
        std::vector<std::uint64_t> pending = { *region.second.begin() };
        while (!pending.empty())
        {
            const std::uint64_t current = pending.back();
            pending.pop_back();
            if (!reached.insert(current).second)
                continue;
            for (const auto& edge : edges)
            {
                if (edge.first == current && region.second.count(edge.second))
                    pending.push_back(edge.second);
                if (edge.second == current && region.second.count(edge.first))
                    pending.push_back(edge.first);
            }
        }
        Check(reached.size() == region.second.size(),
            "all cities within a macro region are connected");
    }
    for (std::size_t first = 0; first < coordinates.size(); ++first)
    {
        for (std::size_t second = first + 1; second < coordinates.size(); ++second)
        {
            const auto a = std::make_pair(coordinates[first].x,
                coordinates[first].z);
            const auto b = std::make_pair(coordinates[second].x,
                coordinates[second].z);
            if (std::max(a.first, b.first) - std::min(a.first, b.first) > 1
                || std::max(a.second, b.second) - std::min(a.second, b.second) > 1
                || owned[a].empty() || owned[b].empty())
                continue;
            bool connected = false;
            for (const auto& edge : edges)
            {
                const auto ownerA = ownersById[edge.first];
                const auto ownerB = ownersById[edge.second];
                if ((ownerA == a && ownerB == b)
                    || (ownerA == b && ownerB == a))
                    connected = true;
            }
            Check(connected, "adjacent occupied macro regions have a gateway");
        }
    }
    std::size_t reusedRoutes = 0;
    for (auto region = coordinates.rbegin(); region != coordinates.rend(); ++region)
    {
        world::TransportNetwork network;
        world::TransportGenerationStats stats;
        Check(generator.TryGenerateRegionalPlan(*region, network, &stats),
            "reverse-order macro transport generates");
        Check(snapshots[{ region->x, region->z }] == Fingerprint(network),
            "macro transport is independent of camera visit order");
        reusedRoutes += stats.routeCacheHits;
    }
    if (!owned.empty())
    {
        if (!sharedLinks.empty())
            Check(reusedRoutes > 0,
                "reverse-order transport reuses generated routes");
        const auto source = [&cities](world::GridCoordinate coordinate,
            std::vector<world::CityAnchor>& output)
        { return cities.TryGenerateMacroRegion(coordinate, output); };
        const world::TransportGenerator uncached(terrain, source);
        const world::GridCoordinate coordinate = {
            owned.begin()->first.first, owned.begin()->first.second
        };
        world::TransportNetwork direct;
        Check(uncached.TryGenerateRegionalPlan(coordinate, direct)
            && snapshots[{ coordinate.x, coordinate.z }]
                == Fingerprint(direct),
            "cached routes match uncached regional generation");
    }
}

void TestSparseBackbone()
{
    using Key = std::pair<std::int64_t, std::int64_t>;
    std::map<Key, std::vector<world::CityAnchor>> citiesByMacro;
    const auto source = [&citiesByMacro](world::GridCoordinate coordinate,
        std::vector<world::CityAnchor>& output)
    {
        const auto found = citiesByMacro.find({ coordinate.x, coordinate.z });
        output = found == citiesByMacro.end()
            ? std::vector<world::CityAnchor>{} : found->second;
        return true;
    };
    const auto flatTerrain = [](world::WorldPosition)
    { return world::TerrainSample{}; };
    const world::TransportGenerator generator(flatTerrain, source);
    const std::int64_t macro = world::kMacroRegionSize;
    citiesByMacro[{ 0, 0 }] = {
        MakeCity(101, 10000, 10000, world::SettlementType::City,
            world::IndustryType::Manufacturing)
    };
    citiesByMacro[{ 3, 0 }] = {
        MakeCity(202, 3 * macro + 10000, 10000,
            world::SettlementType::Town, world::IndustryType::Logistics)
    };
    world::TransportNetwork east;
    world::TransportNetwork west;
    world::TransportGenerationStats stats;
    Check(generator.TryGenerateRegionalPlan({ 0, 0 }, east, &stats),
        "backbone crosses two empty macro regions");
    Check(stats.cityRegionQueries > 0
        && stats.routeComputations == east.links.size()
        && stats.routeCacheHits == 0
        && stats.cityLookupMilliseconds >= 0.0
        && stats.topologyMilliseconds >= 0.0
        && stats.gatewayMilliseconds >= 0.0
        && stats.routeMilliseconds >= 0.0,
        "transport diagnostics count uncached work without changing links");
    Check(generator.TryGenerateRegionalPlan({ 3, 0 }, west),
        "reverse-side sparse region generates");
    Check(east.links.size() == 1 && west.links.size() == 1,
        "sparse corridor contains one shared link");
    Check(Fingerprint(east) == Fingerprint(west),
        "both ends agree on sparse corridor route and chunk coverage");
    world::TransportNetwork repeated;
    Check(generator.TryGenerateRegionalPlan({ 0, 0 }, repeated)
        && Fingerprint(east) == Fingerprint(repeated),
        "sparse corridor is independent of generation order");

    citiesByMacro.clear();
    citiesByMacro[{ -2, -2 }] = {
        MakeCity(303, -2 * macro + 10000, -2 * macro + 10000,
            world::SettlementType::Town, world::IndustryType::Agriculture)
    };
    citiesByMacro[{ 0, -1 }] = {
        MakeCity(404, 10000, -macro + 10000,
            world::SettlementType::Town, world::IndustryType::Medical)
    };
    world::TransportNetwork offAxis;
    Check(generator.TryGenerateRegionalPlan({ -2, -2 }, offAxis),
        "off-axis sparse region generates");
    Check(offAxis.links.size() == 1,
        "isolated city connects to first populated outer ring");
    Check(!offAxis.gatewaySearchExhausted,
        "off-axis gateway search reports a connection");

    citiesByMacro.clear();
    citiesByMacro[{ 0, 0 }] = {
        MakeCity(405, 10000, 10000, world::SettlementType::Town,
            world::IndustryType::Services)
    };
    citiesByMacro[{ 5, 3 }] = {
        MakeCity(406, 5 * macro + 10000, 3 * macro + 10000,
            world::SettlementType::Town, world::IndustryType::Services)
    };
    citiesByMacro[{ 5, 4 }] = {
        MakeCity(407, 5 * macro + 10000, 4 * macro + 10000,
            world::SettlementType::Town, world::IndustryType::Services)
    };
    world::TransportNetwork offAxisSource;
    world::TransportNetwork offAxisDestination;
    Check(generator.TryGenerateRegionalPlan({ 0, 0 }, offAxisSource)
        && generator.TryGenerateRegionalPlan({ 5, 3 }, offAxisDestination),
        "off-axis gateway generates beside a populated destination neighbor");
    const auto sourceLink = std::find_if(offAxisSource.links.begin(),
        offAxisSource.links.end(), [](const world::TransportLink& link)
        { return link.settlementA == 405 && link.settlementB == 406; });
    const auto destinationLink = sourceLink == offAxisSource.links.end()
        ? offAxisDestination.links.end()
        : std::find_if(offAxisDestination.links.begin(),
            offAxisDestination.links.end(), [&sourceLink](
                const world::TransportLink& link)
            { return link.id == sourceLink->id; });
    Check(sourceLink != offAxisSource.links.end()
        && destinationLink != offAxisDestination.links.end(),
        "off-axis gateway is reproduced by both endpoint regions");
    if (sourceLink != offAxisSource.links.end()
        && destinationLink != offAxisDestination.links.end())
    {
        world::TransportNetwork first;
        world::TransportNetwork second;
        first.links.push_back(*sourceLink);
        second.links.push_back(*destinationLink);
        Check(Fingerprint(first) == Fingerprint(second),
            "off-axis endpoints agree on route and chunk coverage");
    }
    std::vector<world::TransportRegionSnapshot> offAxisSnapshots(2);
    offAxisSnapshots[0].coordinate = { 0, 0 };
    offAxisSnapshots[0].network = offAxisSource;
    offAxisSnapshots[1].coordinate = { 5, 3 };
    offAxisSnapshots[1].network = offAxisDestination;
    const world::TransportAuditReport offAxisAudit =
        world::AuditTransportRegions(offAxisSnapshots);
    const bool missingReciprocal = std::any_of(offAxisAudit.issues.begin(),
        offAxisAudit.issues.end(), [](const world::TransportAuditIssue& issue)
        { return issue.kind ==
            world::TransportAuditIssueKind::MissingReciprocalLink; });
    Check(!missingReciprocal,
        "off-axis gateway passes reciprocal-link audit");

    citiesByMacro.clear();
    citiesByMacro[{ 0, 0 }] = {
        MakeCity(411, 10000, 10000, world::SettlementType::Town,
            world::IndustryType::Services)
    };
    citiesByMacro[{ 10, 5 }] = {
        MakeCity(412, 10 * macro + 10000, 5 * macro + 10000,
            world::SettlementType::Town, world::IndustryType::Services)
    };
    citiesByMacro[{ 10, 6 }] = {
        MakeCity(413, 10 * macro + 10000, 6 * macro + 10000,
            world::SettlementType::Town, world::IndustryType::Services)
    };
    world::TransportNetwork slantedSource;
    world::TransportNetwork slantedDestination;
    Check(generator.TryGenerateRegionalPlan({ 0, 0 }, slantedSource)
        && generator.TryGenerateRegionalPlan({ 10, 5 }, slantedDestination),
        "distant 2:1 corridor generates from both ends");
    const auto outgoing = std::find_if(slantedSource.links.begin(),
        slantedSource.links.end(), [](const world::TransportLink& link)
        { return link.settlementA == 411 && link.settlementB == 412; });
    const auto incoming = outgoing == slantedSource.links.end()
        ? slantedDestination.links.end()
        : std::find_if(slantedDestination.links.begin(),
            slantedDestination.links.end(), [&outgoing](
                const world::TransportLink& link)
            { return link.id == outgoing->id; });
    Check(outgoing != slantedSource.links.end()
        && incoming != slantedDestination.links.end(),
        "2:1 corridor is reproduced despite a nearer destination neighbor");
    if (outgoing != slantedSource.links.end()
        && incoming != slantedDestination.links.end())
    {
        world::TransportNetwork first;
        world::TransportNetwork second;
        first.links.push_back(*outgoing);
        second.links.push_back(*incoming);
        Check(Fingerprint(first) == Fingerprint(second),
            "both endpoints agree on the 2:1 route and chunk coverage");
    }

    citiesByMacro.clear();
    citiesByMacro[{ 0, 0 }] = {
        MakeCity(505, 10000, 10000, world::SettlementType::Town,
            world::IndustryType::Services)
    };
    citiesByMacro[{ 5, 0 }] = {
        MakeCity(606, 5 * macro + 10000, 10000,
            world::SettlementType::Town, world::IndustryType::Services)
    };
    citiesByMacro[{ 5, 1 }] = {
        MakeCity(607, 5 * macro + 10000, macro + 10000,
            world::SettlementType::Town, world::IndustryType::Services)
    };
    world::TransportNetwork longGapSource;
    world::TransportNetwork longGapDestination;
    Check(generator.TryGenerateRegionalPlan({ 0, 0 }, longGapSource),
        "gateway crosses four empty macro regions");
    Check(generator.TryGenerateRegionalPlan({ 5, 0 }, longGapDestination),
        "populated far endpoint regenerates its gateway");
    Check(!longGapSource.gatewaySearchExhausted
        && !longGapDestination.gatewaySearchExhausted,
        "both endpoint searches find an external gateway");
    if (!longGapSource.links.empty())
    {
        const world::TransportLink& shared = longGapSource.links.front();
        const auto counterpart = std::find_if(longGapDestination.links.begin(),
            longGapDestination.links.end(), [&shared](
                const world::TransportLink& link)
            { return link.id == shared.id; });
        Check(counterpart != longGapDestination.links.end(),
            "both long-gap endpoints emit the same link");
        if (counterpart != longGapDestination.links.end())
        {
            world::TransportNetwork a;
            world::TransportNetwork b;
            a.links.push_back(shared);
            b.links.push_back(*counterpart);
            Check(Fingerprint(a) == Fingerprint(b),
                "long-gap endpoints agree on route and surfaces");
        }
    }

    citiesByMacro.clear();
    citiesByMacro[{ 0, 0 }] = {
        MakeCity(701, 10000, 10000, world::SettlementType::Town,
            world::IndustryType::Services)
    };
    citiesByMacro[{ 8, 0 }] = {
        MakeCity(702, 8 * macro + 10000, 10000,
            world::SettlementType::Town, world::IndustryType::Services)
    };
    world::TransportNetwork maximumGap;
    Check(generator.TryGenerateRegionalPlan({ 0, 0 }, maximumGap),
        "maximum supported sparse gap fits the route window");
    Check(maximumGap.links.size() == 1
        && !maximumGap.gatewaySearchExhausted,
        "gateway reaches the eighth macro region");

    citiesByMacro.clear();
    citiesByMacro[{ 0, 0 }] = {
        MakeCity(707, 10000, 10000, world::SettlementType::Town,
            world::IndustryType::Services)
    };
    citiesByMacro[{ 12, 0 }] = {
        MakeCity(808, 12 * macro + 10000, 10000,
            world::SettlementType::Town, world::IndustryType::Services)
    };
    world::TransportNetwork regional;
    Check(generator.TryGenerateRegionalPlan({ 0, 0 }, regional),
        "regional gateway spans more than eight macro regions");
    Check(regional.links.size() == 1
        && !regional.gatewaySearchExhausted,
        "regional search finds a distant city");
    world::TransportNetwork regionalReverse;
    Check(generator.TryGenerateRegionalPlan({ 12, 0 }, regionalReverse),
        "distant endpoint regenerates regional gateway");
    Check(Fingerprint(regional) == Fingerprint(regionalReverse),
        "regional gateway is independent of endpoint visit order");
    if (!regional.links.empty())
    {
        const world::TransportLink& link = regional.links.front();
        Check(link.route.size() > 2
            && link.routeSurfaces.size() + 1 == link.route.size(),
            "coarse regional route is refined into classified segments");
        bool fineSegments = true;
        for (std::size_t i = 1; i < link.route.size(); ++i)
        {
            const double length = std::hypot(
                static_cast<double>(link.route[i].x) - link.route[i - 1].x,
                static_cast<double>(link.route[i].z) - link.route[i - 1].z);
            fineSegments = fineSegments && length < 12000.0;
        }
        Check(fineSegments, "regional route contains no coarse map jumps");
    }

    citiesByMacro.clear();
    citiesByMacro[{ 0, 0 }] = {
        MakeCity(811, 10000, 10000, world::SettlementType::Town,
            world::IndustryType::Services)
    };
    citiesByMacro[{ 16, 0 }] = {
        MakeCity(812, 16 * macro + 10000, 10000,
            world::SettlementType::Town, world::IndustryType::Services)
    };
    world::TransportNetwork regionalLimit;
    Check(generator.TryGenerateRegionalPlan({ 0, 0 }, regionalLimit)
        && regionalLimit.links.size() == 1,
        "regional search reaches its sixteenth macro region");

    citiesByMacro.clear();
    citiesByMacro[{ 0, 0 }] = {
        MakeCity(901, 10000, 10000, world::SettlementType::Town,
            world::IndustryType::Services)
    };
    citiesByMacro[{ 17, 0 }] = {
        MakeCity(902, 17 * macro + 10000, 10000,
            world::SettlementType::Town, world::IndustryType::Services)
    };
    world::TransportNetwork beyondLimit;
    Check(generator.TryGenerateRegionalPlan({ 0, 0 }, beyondLimit),
        "planning region extends the old corridor search");
    Check(beyondLimit.links.size() == 1 && !beyondLimit.gatewaySearchExhausted,
        "regional MST connects a city beyond sixteen macro regions");
}

void TestRegionalMajorCityAudit()
{
    using Key = std::pair<std::int64_t, std::int64_t>;
    const std::int64_t macro = world::kMacroRegionSize;
    const std::vector<world::GridCoordinate> coordinates = {
        { 0, 0 }, { 5, 3 }, { 5, 4 }, { 8, 4 }, { 9, 6 }
    };
    std::map<Key, std::vector<world::CityAnchor>> cities;
    std::uint64_t id = 1201;
    for (world::GridCoordinate coordinate : coordinates)
    {
        cities[{ coordinate.x, coordinate.z }] = {
            MakeCity(id++, coordinate.x * macro + 10000,
                coordinate.z * macro + 10000,
                world::SettlementType::MajorCity,
                world::IndustryType::Services)
        };
    }
    const auto source = [&cities](world::GridCoordinate coordinate,
        std::vector<world::CityAnchor>& output)
    {
        const auto found = cities.find({ coordinate.x, coordinate.z });
        output = found == cities.end()
            ? std::vector<world::CityAnchor>{} : found->second;
        return true;
    };
    const auto flatTerrain = [](world::WorldPosition)
    { return world::TerrainSample{}; };
    const world::TransportGenerator generator(flatTerrain, source);
    std::vector<world::TransportRegionSnapshot> snapshots;
    for (world::GridCoordinate coordinate : coordinates)
    {
        world::TransportRegionSnapshot snapshot;
        snapshot.coordinate = coordinate;
        Check(generator.TryGenerateRegionalPlan(coordinate, snapshot.network),
            "regional major-city transport generates");
        snapshots.push_back(std::move(snapshot));
    }
    const world::TransportAuditReport report =
        world::AuditTransportRegions(snapshots);
    Check(report.ownedSettlements == coordinates.size()
        && report.observedMajorComponents == 1,
        "all sampled major cities share one transport component");
    Check(report.issues.empty() && !report.hasOpenBoundary,
        "sampled regional network has no reciprocal or route defects");
    Check(report.uniqueLinks <= coordinates.size() * 2,
        "sparse regional links do not grow into a dense graph");
}

void TestRedundantLongGateway()
{
    const std::int64_t macro = world::kMacroRegionSize;
    std::map<std::pair<std::int64_t, std::int64_t>,
        std::vector<world::CityAnchor>> cities;
    cities[{ 0, 0 }] = { MakeCity(1301, 10000, 10000,
        world::SettlementType::MajorCity, world::IndustryType::Services) };
    cities[{ 5, 0 }] = { MakeCity(1302, 5 * macro + 10000, 10000,
        world::SettlementType::MajorCity, world::IndustryType::Services) };
    cities[{ 3, 1 }] = { MakeCity(1303, 3 * macro + 10000,
        macro + 10000, world::SettlementType::MajorCity,
        world::IndustryType::Services) };
    const auto source = [&cities](world::GridCoordinate coordinate,
        std::vector<world::CityAnchor>& output)
    {
        const auto found = cities.find({ coordinate.x, coordinate.z });
        output = found == cities.end()
            ? std::vector<world::CityAnchor>{} : found->second;
        return true;
    };
    const auto flatTerrain = [](world::WorldPosition)
    { return world::TerrainSample{}; };
    const world::TransportGenerator generator(flatTerrain, source);
    std::vector<world::TransportRegionSnapshot> snapshots(3);
    snapshots[0].coordinate = { 0, 0 };
    snapshots[1].coordinate = { 5, 0 };
    snapshots[2].coordinate = { 3, 1 };
    bool generated = true;
    for (world::TransportRegionSnapshot& snapshot : snapshots)
        generated = generator.TryGenerateRegionalPlan(snapshot.coordinate,
            snapshot.network) && generated;
    Check(generated, "intermediate-city transport generates");
    if (!generated)
        return;
    const world::TransportAuditReport report =
        world::AuditTransportRegions(snapshots);
    Check(report.ownedSettlements == 3
        && report.observedMajorComponents == 1
        && report.issues.empty(),
        "major cities remain reciprocally connected through intermediate city");
    const bool redundant = std::any_of(snapshots[0].network.links.begin(),
        snapshots[0].network.links.end(),
        [](const world::TransportLink& link)
        { return link.settlementA == 1301 && link.settlementB == 1302; });
    Check(!redundant && report.uniqueLinks == 2,
        "intermediate city removes redundant long direct road");

    cities.erase({ 5, 0 });
    cities[{ 16, 0 }] = { MakeCity(1302, 16 * macro + 10000, 10000,
        world::SettlementType::MajorCity, world::IndustryType::Services) };
    world::TransportNetwork distantSource;
    world::TransportNetwork distantDestination;
    Check(generator.TryGenerateRegionalPlan({ 0, 0 }, distantSource)
        && generator.TryGenerateRegionalPlan({ 16, 0 }, distantDestination),
        "long regional corridor with off-axis city generates");
    const auto hasLongLink = [](const world::TransportNetwork& network)
    {
        return std::any_of(network.links.begin(), network.links.end(),
            [](const world::TransportLink& link)
            { return link.settlementA == 1301 && link.settlementB == 1302; });
    };
    Check(hasLongLink(distantSource) && hasLongLink(distantDestination),
        "long direct road remains when intermediary cannot bridge both ends");
}

void TestGatewayTieBreaking()
{
    const std::int64_t macro = world::kMacroRegionSize;
    const auto source = [macro](world::GridCoordinate coordinate,
        std::vector<world::CityAnchor>& output)
    {
        output.clear();
        if (coordinate.x == 0 && coordinate.z == 0)
            output = {
                MakeCity(10, 10000, 10000, world::SettlementType::Town,
                    world::IndustryType::Services),
                MakeCity(40, 10000, 20000, world::SettlementType::Town,
                    world::IndustryType::Services)
            };
        if (coordinate.x == 1 && coordinate.z == 0)
            output = {
                MakeCity(30, macro + 10000, 10000, world::SettlementType::Town,
                    world::IndustryType::Services),
                MakeCity(20, macro + 10000, 20000, world::SettlementType::Town,
                    world::IndustryType::Services)
            };
        return true;
    };
    const auto flatTerrain = [](world::WorldPosition)
    { return world::TerrainSample{}; };
    world::TransportParameters parameters;
    parameters.economicLinkMinimumValue = 100.0f;
    const world::TransportGenerator generator(flatTerrain, source,
        world::kWorldSeed, world::kTransportGeneratorVersion, parameters);
    std::vector<world::TransportRegionSnapshot> snapshots(2);
    snapshots[0].coordinate = { 0, 0 };
    snapshots[1].coordinate = { 1, 0 };
    Check(generator.TryGenerateRegionalPlan(snapshots[0].coordinate,
        snapshots[0].network)
        && generator.TryGenerateRegionalPlan(snapshots[1].coordinate,
            snapshots[1].network), "equal-distance gateways generate");
    const auto report = world::AuditTransportRegions(snapshots);
    Check(report.issues.empty() && report.uniqueLinks == 3
        && report.observedComponents == 1,
        "equal-distance gateways choose the same city pair from both ends");
}

void TestProceduralReciprocityRegression()
{
    const world::TerrainGenerator terrain;
    const world::CityGenerator cities(terrain);
    const world::TransportGenerator generator(terrain, cities);
    std::vector<world::TransportRegionSnapshot> snapshots(2);
    snapshots[0].coordinate = { -9, 15 };
    snapshots[1].coordinate = { -8, 16 };
    Check(generator.TryGenerateRegionalPlan(snapshots[0].coordinate,
        snapshots[0].network)
        && generator.TryGenerateRegionalPlan(snapshots[1].coordinate,
            snapshots[1].network), "procedural reciprocal regression generates");
    const auto report = world::AuditTransportRegions(snapshots);
    Check(std::none_of(report.issues.begin(), report.issues.end(),
        [](const world::TransportAuditIssue& issue)
        { return issue.kind == world::TransportAuditIssueKind::MissingReciprocalLink; }),
        "procedural adjacent regions reproduce every shared gateway");
}

void TestRegionalPlanning()
{
    const std::vector<std::vector<world::GridCoordinate>> layouts = {
        { { 0, 0 }, { 19, 11 }, { 37, 23 } },
        { { -31, -29 }, { -13, -5 }, { 7, 9 } },
        { { 0, 0 }, { 63, 47 } },
        { { 0, 0 }, { 33, 0 }, { 0, 33 }, { 33, 33 } },
        { { 0, 0 }, { 1, 0 }, { 96, 0 }, { 97, 0 } },
        { { 0, 0 }, { 95, 71 }, { 127, 127 } },
        { { -128, -128 }, { -127, -128 }, { -31, -45 }, { -30, -45 } },
        { { 96, 0 }, { 97, 0 }, { 192, 0 }, { 193, 0 } },
        { { -32, -64 }, { -31, -64 }, { 64, -32 }, { 65, -32 } },
        { { 0, 0 }, { 192, 192 } },
        { { 0, 0 }, { 192, 0 }, { 0, 192 }, { 192, 192 } },
        { { 0, 0 }, { 384, 0 } }
    };
    for (std::size_t trial = 0; trial < layouts.size(); ++trial)
    {
        std::map<std::pair<std::int64_t, std::int64_t>,
            std::vector<world::CityAnchor>> cities;
        std::uint64_t id = 1501;
        for (const auto coordinate : layouts[trial])
        {
            cities[{ coordinate.x, coordinate.z }] = {
                MakeCity(id++, coordinate.x * world::kMacroRegionSize + 10000,
                    coordinate.z * world::kMacroRegionSize + 10000,
                    world::SettlementType::MajorCity,
                    world::IndustryType::Manufacturing)
            };
        }
        const auto source = [&cities](world::GridCoordinate coordinate,
            std::vector<world::CityAnchor>& output)
        {
            const auto found = cities.find({ coordinate.x, coordinate.z });
            output = found == cities.end()
                ? std::vector<world::CityAnchor>{} : found->second;
            return true;
        };
        const auto terrain = [trial](world::WorldPosition)
        {
            world::TerrainSample sample;
            sample.ocean = trial == 2;
            return sample;
        };
        const world::TransportGenerator generator(terrain, source);
        std::vector<world::TransportRegionSnapshot> snapshots;
        for (const auto coordinate : layouts[trial])
        {
            world::TransportRegionSnapshot snapshot;
            snapshot.coordinate = coordinate;
            Check(generator.TryGenerateRegionalPlan(coordinate, snapshot.network),
                "upper regional plan generates sparse arbitrary-direction cities");
            snapshots.push_back(std::move(snapshot));
        }
        const auto report = world::AuditTransportRegions(snapshots);
        if (trial == 11)
        {
            Check(report.observedMajorComponents == 2 && !report.hasOpenBoundary
                && std::any_of(report.issues.begin(), report.issues.end(),
                    [](const world::TransportAuditIssue& issue)
                    { return issue.kind == world::TransportAuditIssueKind::DisconnectedMajorCities; }),
                "closed audit exposes entirely empty parent tiles beyond adjacent gateways");
        }
        else
            Check(report.ownedSettlements == layouts[trial].size()
                && report.observedMajorComponents == 1 && report.issues.empty()
                && !report.hasOpenBoundary,
                "closed regional plans connect every major city without external help");
        if (trial == 3 || trial == 10)
            Check(report.uniqueLinks == 4,
                "occupied corner plans remove redundant diagonal regional roads");
        for (auto snapshot = snapshots.rbegin(); snapshot != snapshots.rend();
            ++snapshot)
        {
            world::TransportNetwork reversed;
            Check(generator.TryGenerateRegionalPlan(snapshot->coordinate, reversed)
                && Fingerprint(reversed) == Fingerprint(snapshot->network),
                "regional plans are independent of endpoint visit order");
        }
        if (trial == 2 && !snapshots[0].network.links.empty())
        {
            const auto& link = snapshots[0].network.links.front();
            Check(!link.hasFreightRail && std::all_of(link.routeSurfaces.begin(),
                link.routeSurfaces.end(), [](world::RouteSurface surface)
                { return surface == world::RouteSurface::Ferry; }),
                "long ocean corridor retains ferry classification after refinement");
        }
    }
}

void TestRegionalPlanningFailure()
{
    bool fail = true;
    world::GridCoordinate failureCoordinate = { 31, 31 };
    const auto source = [&fail, &failureCoordinate](world::GridCoordinate coordinate,
        std::vector<world::CityAnchor>& output)
    {
        if (fail && coordinate.x == failureCoordinate.x
            && coordinate.z == failureCoordinate.z)
            return false;
        output.clear();
        if (coordinate.x == 0 && coordinate.z == 0)
            output.push_back(MakeCity(1601, 10000, 10000,
                world::SettlementType::MajorCity, world::IndustryType::Services));
        return true;
    };
    const auto flatTerrain = [](world::WorldPosition)
    { return world::TerrainSample{}; };
    const world::TransportGenerator generator(flatTerrain, source);
    for (const auto coordinate : { world::GridCoordinate{ 31, 31 },
        world::GridCoordinate{ 96, 96 }, world::GridCoordinate{ 128, 128 } })
    {
        failureCoordinate = coordinate;
        fail = true;
        world::TransportNetwork previous;
        previous.gatewaySearchExhausted = true;
        Check(!generator.TryGenerateRegionalPlan({ 0, 0 }, previous)
            && previous.gatewaySearchExhausted && previous.settlements.empty(),
            "failed child or parent planning preserves the previous output");
        fail = false;
        world::TransportGenerationStats stats;
        Check(generator.TryGenerateRegionalPlan({ 0, 0 }, previous, &stats)
            && previous.settlements.size() == 1 && previous.gatewaySearchExhausted,
            "child or parent planning retries cleanly after a failed source query");
        Check(stats.cityRegionQueries < 180224,
            "isolated-city planning has a bounded source-query budget");
    }
    for (const int side : { 0, 5 })
    {
        world::TransportParameters parameters;
        parameters.parentPlanningRegionSide = side;
        const world::TransportGenerator invalid(flatTerrain, source,
            world::kWorldSeed, world::kTransportGeneratorVersion, parameters);
        world::TransportNetwork previous;
        previous.gatewaySearchExhausted = true;
        Check(!invalid.TryGenerateRegionalPlan({ 0, 0 }, previous)
            && previous.gatewaySearchExhausted,
            "invalid parent planning dimensions fail without changing output");
    }
}

void TestRegionalPlanningParallel()
{
    const world::TerrainGenerator terrain;
    const world::CityGenerator cities(terrain);
    const world::TransportGenerator generator(terrain, cities);
    std::vector<world::CityAnchor> anchors;
    for (int z = 0; z < 32; ++z)
    {
        for (int x = 0; x < 32; ++x)
        {
            std::vector<world::CityAnchor> region;
            Check(cities.TryGenerateMacroRegion({ x, z }, region),
                "parallel-plan fixture loads its child cities");
            anchors.insert(anchors.end(), region.begin(), region.end());
        }
    }
    const auto* representative = world::SelectRegionalRepresentative(anchors);
    Check(representative != nullptr, "parallel-plan fixture has a representative");
    if (!representative)
        return;
    const auto owner = world::GridAt(representative->position, world::kMacroRegionSize);
    for (const auto coordinate : { world::GridCoordinate{ 0, 0 }, owner })
    {
        const auto worker = [&generator, coordinate]()
        {
            world::TransportNetwork network;
            const bool success = generator.TryGenerateRegionalPlan(coordinate, network);
            return std::make_pair(success, Fingerprint(network));
        };
        auto first = std::async(std::launch::async, worker);
        auto second = std::async(std::launch::async, worker);
        const auto a = first.get();
        const auto b = second.get();
        Check(a.first && b.first && a.second == b.second,
            "concurrent child and parent caches produce identical world data");
        world::TransportNetwork warmed;
        world::TransportGenerationStats stats;
        const bool warmSuccess = generator.TryGenerateRegionalPlan(coordinate, warmed, &stats);
        // A region without settlements returns before requesting any plan.
        // New terrain can make the former occupied fixture (0,0) empty.
        Check(warmSuccess && Fingerprint(warmed) == a.second
            && (warmed.settlements.empty() ? stats.planningCacheHits == 0 : stats.planningCacheHits > 0),
            "warm child and parent caches preserve topology and route fingerprints");
    }
}

void TestRegionalRepresentative()
{
    std::vector<world::CityAnchor> cities = {
        MakeCity(1, 10000, 10000, world::SettlementType::Town,
            world::IndustryType::Services),
        MakeCity(2, 20000, 10000, world::SettlementType::MajorCity,
            world::IndustryType::Services),
        MakeCity(3, 30000, 10000, world::SettlementType::MajorCity,
            world::IndustryType::Services),
        MakeCity(4, 40000, 10000, world::SettlementType::MajorCity,
            world::IndustryType::Services)
    };
    cities[0].populationPotential = 0.99f;
    cities[1].populationPotential = 0.6f;
    const auto first = world::SelectRegionalRepresentative(cities);
    Check(first && first->id == 3,
        "regional representative prefers major hubs and stable population ties");
    std::reverse(cities.begin(), cities.end());
    const auto reversed = world::SelectRegionalRepresentative(cities);
    Check(reversed && reversed->id == 3
        && world::SelectRegionalRepresentative({}) == nullptr,
        "regional representative is input-order independent and handles empty plans");
}

void TestRoadClasses()
{
    const world::TerrainGenerator terrain;
    const world::CityGenerator cities(terrain);
    const world::TransportGenerator generator(terrain, cities);
    world::CityAnchor a = MakeCity(701, -20000, 10000,
        world::SettlementType::MajorCity, world::IndustryType::Extraction);
    world::CityAnchor b = MakeCity(702, 20000, 10000,
        world::SettlementType::MajorCity, world::IndustryType::Logistics);
    world::TransportNetwork network;
    Check(generator.TryBuildNetwork({ a, b }, network)
        && network.links.size() == 1,
        "major-city link generates");
    if (!network.links.empty())
    {
        Check(network.links.front().roadClass == world::RoadClass::Interstate,
            "major cities receive an interstate");
        Check(network.links.front().hasFreightRail,
            "complementary industry receives freight rail eligibility");
    }
    a.profile.corporateControl = 0.9f;
    b.profile.corporateControl = 0.9f;
    Check(generator.TryBuildNetwork({ a, b }, network),
        "corporate link generates");
    if (!network.links.empty())
        Check(network.links.front().roadClass
            == world::RoadClass::CorporateExpressway,
            "corporate major cities receive an expressway");
}

void TestWaterCrossings()
{
    std::int64_t waterStart = 0;
    std::int64_t waterEnd = 0;
    bool ocean = false;
    bool river = false;
    const auto sample = [&waterStart, &waterEnd, &ocean, &river](
        world::WorldPosition position)
    {
        world::TerrainSample terrain;
        const bool withinWater = position.x >= waterStart
            && position.x <= waterEnd;
        terrain.ocean = withinWater && ocean;
        terrain.river = withinWater && river;
        return terrain;
    };
    const world::TransportGenerator generator(sample,
        world::TransportGenerator::SettlementSource{});
    const world::CityAnchor a = MakeCity(801, 0, 0,
        world::SettlementType::MajorCity, world::IndustryType::Extraction);
    const world::CityAnchor b = MakeCity(802, 32768, 0,
        world::SettlementType::MajorCity, world::IndustryType::Logistics);
    const auto hasSurface = [](const world::TransportLink& link,
        world::RouteSurface surface)
    {
        return std::find(link.routeSurfaces.begin(), link.routeSurfaces.end(),
            surface) != link.routeSurfaces.end();
    };
    world::TransportNetwork network;
    Check(generator.TryBuildNetwork({ a, b }, network),
        "dry synthetic transport generates");
    if (network.links.empty())
        return;
    Check(!hasSurface(network.links.front(), world::RouteSurface::Bridge)
        && !hasSurface(network.links.front(), world::RouteSurface::Ferry),
        "dry route stays on land");

    waterStart = 9000;
    waterEnd = 11000;
    river = true;
    Check(generator.TryBuildNetwork({ a, b }, network),
        "river crossing generates");
    Check(hasSurface(network.links.front(), world::RouteSurface::Bridge)
        && !hasSurface(network.links.front(), world::RouteSurface::Ferry),
        "river crossing uses bridge sections");
    Check(network.links.front().hasFreightRail,
        "bridge crossing retains freight rail eligibility");

    river = false;
    ocean = true;
    Check(generator.TryBuildNetwork({ a, b }, network),
        "short coastal crossing generates");
    Check(hasSurface(network.links.front(), world::RouteSurface::Bridge)
        && !hasSurface(network.links.front(), world::RouteSurface::Ferry),
        "short coastal crossing uses a bridge");

    waterStart = 6000;
    waterEnd = 21000;
    Check(generator.TryBuildNetwork({ a, b }, network),
        "open-water crossing generates");
    Check(hasSurface(network.links.front(), world::RouteSurface::Ferry),
        "long open-water crossing uses a ferry");
    Check(!network.links.front().hasFreightRail,
        "ferry crossing disables through freight rail");
    world::TransportNetwork repeated;
    Check(generator.TryBuildNetwork({ b, a }, repeated)
        && Fingerprint(network) == Fingerprint(repeated),
        "ferry classification is independent of settlement input order");
}

void TestRoadTerrainResponse()
{
    const auto mountains = [](world::WorldPosition position)
    {
        world::TerrainSample sample;
        if (std::abs(position.x) < 8192 && std::abs(position.z) < 28672)
            sample.biome = world::BiomeType::Mountain;
        return sample;
    };
    const world::TransportGenerator generator(mountains,
        world::TransportGenerator::SettlementSource{});
    auto a = MakeCity(1401, -32768, 0, world::SettlementType::Village,
        world::IndustryType::Services);
    auto b = MakeCity(1402, 32768, 0, world::SettlementType::Village,
        world::IndustryType::Services);
    world::TransportNetwork local;
    world::TransportNetwork corporate;
    const bool localGenerated = generator.TryBuildNetwork({ a, b }, local);
    a.type = b.type = world::SettlementType::MajorCity;
    a.profile.corporateControl = b.profile.corporateControl = 0.9f;
    const bool corporateGenerated = generator.TryBuildNetwork({ a, b }, corporate);
    Check(localGenerated && corporateGenerated,
        "road grades generate over the same mountain barrier");
    if (!localGenerated || !corporateGenerated)
        return;
    const auto entersMountain = [&mountains](const world::TransportLink& link)
    {
        return std::any_of(link.route.begin(), link.route.end(),
            [&mountains](world::WorldPosition point)
            { return mountains(point).biome == world::BiomeType::Mountain; });
    };
    Check(!entersMountain(local.links.front())
        && entersMountain(corporate.links.front()),
        "local roads detour while corporate roads cross the mountain barrier");
}

void TestTransportAudit()
{
    const std::int64_t macro = world::kMacroRegionSize;
    std::map<std::pair<std::int64_t, std::int64_t>,
        std::vector<world::CityAnchor>> cities;
    cities[{ 0, 0 }] = { MakeCity(1001, 10000, 10000,
        world::SettlementType::MajorCity, world::IndustryType::Extraction) };
    cities[{ 3, 0 }] = { MakeCity(1002, 3 * macro + 10000, 10000,
        world::SettlementType::MajorCity, world::IndustryType::Logistics) };
    const auto source = [&cities](world::GridCoordinate coordinate,
        std::vector<world::CityAnchor>& output)
    {
        const auto found = cities.find({ coordinate.x, coordinate.z });
        output = found == cities.end()
            ? std::vector<world::CityAnchor>{} : found->second;
        return true;
    };
    const auto flatTerrain = [](world::WorldPosition)
    { return world::TerrainSample{}; };
    const world::TransportGenerator generator(flatTerrain, source);
    std::vector<world::TransportRegionSnapshot> snapshots(2);
    snapshots[0].coordinate = { 0, 0 };
    snapshots[1].coordinate = { 3, 0 };
    const bool generated = generator.TryGenerateRegionalPlan(
        snapshots[0].coordinate, snapshots[0].network)
        && generator.TryGenerateRegionalPlan(snapshots[1].coordinate,
            snapshots[1].network);
    Check(generated && snapshots[0].network.links.size() == 1
        && snapshots[1].network.links.size() == 1,
        "audit fixtures generate with one shared link");
    if (!generated || snapshots[0].network.links.size() != 1
        || snapshots[1].network.links.size() != 1)
        return;
    const world::TransportAuditReport healthy =
        world::AuditTransportRegions(snapshots);
    Check(healthy.issues.empty() && healthy.ownedSettlements == 2
        && healthy.uniqueLinks == 1 && healthy.observedComponents == 1
        && healthy.observedMajorComponents == 1
        && !healthy.hasOpenBoundary,
        "complete sampled corridor passes transport audit");

    std::vector<world::TransportRegionSnapshot> oneSided = snapshots;
    oneSided[0].network.links.clear();
    const world::TransportAuditReport asymmetric =
        world::AuditTransportRegions(oneSided);
    Check(std::any_of(asymmetric.issues.begin(), asymmetric.issues.end(),
        [](const world::TransportAuditIssue& issue)
        {
            return issue.kind
                == world::TransportAuditIssueKind::MissingReciprocalLink;
        }), "one-sided link is detected when both owners are sampled");

    const std::vector<world::TransportRegionView> views = {
        { snapshots[0].coordinate, &snapshots[0].network },
        { snapshots[1].coordinate, &snapshots[1].network }
    };
    const world::TransportAuditReport live =
        world::AuditTransportRegions(views);
    Check(live.issues.empty()
        && live.ownedSettlements == healthy.ownedSettlements
        && live.uniqueLinks == healthy.uniqueLinks
        && live.observedComponents == healthy.observedComponents
        && live.observedMajorComponents == healthy.observedMajorComponents
        && live.hasOpenBoundary == healthy.hasOpenBoundary,
        "live region views match owning snapshot audit");
    const std::vector<world::TransportRegionView> invalidView = {
        { { 0, 0 }, nullptr }
    };
    const world::TransportAuditReport invalid =
        world::AuditTransportRegions(invalidView);
    Check(invalid.issues.size() == 1 && invalid.issues.front().kind
        == world::TransportAuditIssueKind::InvalidRegionReference,
        "null live region reference is reported");

    const auto hasIssue = [](const world::TransportAuditReport& report,
        world::TransportAuditIssueKind kind)
    {
        return std::any_of(report.issues.begin(), report.issues.end(),
            [kind](const world::TransportAuditIssue& issue)
            { return issue.kind == kind; });
    };
    std::reverse(snapshots.begin(), snapshots.end());
    const world::TransportAuditReport reversed =
        world::AuditTransportRegions(snapshots);
    Check(reversed.issues.empty()
        && reversed.uniqueLinks == healthy.uniqueLinks
        && reversed.observedComponents == healthy.observedComponents,
        "audit result is independent of snapshot order");
    const world::TransportAuditReport partial =
        world::AuditTransportRegions(
            std::vector<world::TransportRegionSnapshot>{ snapshots.front() });
    Check(partial.hasOpenBoundary,
        "single-endpoint audit cannot claim global connectivity");

    std::vector<world::TransportRegionSnapshot> broken = snapshots;
    broken[0].network.links.front().route[1].x += 1;
    Check(hasIssue(world::AuditTransportRegions(broken),
        world::TransportAuditIssueKind::ConflictingLink),
        "conflicting shared links are detected");

    broken = snapshots;
    broken[0].network.settlements.front().populationPotential += 0.1f;
    Check(hasIssue(world::AuditTransportRegions(broken),
        world::TransportAuditIssueKind::ConflictingSettlement),
        "conflicting shared settlement data is detected");

    broken = snapshots;
    world::TransportLink duplicate = broken[0].network.links.front();
    duplicate.id ^= 1;
    broken[0].network.links.push_back(duplicate);
    Check(hasIssue(world::AuditTransportRegions(broken),
        world::TransportAuditIssueKind::DuplicateConnection),
        "two IDs for the same settlement pair are detected");

    broken = snapshots;
    for (world::TransportRegionSnapshot& snapshot : broken)
        snapshot.network.links.front().crossedChunks.pop_back();
    Check(hasIssue(world::AuditTransportRegions(broken),
        world::TransportAuditIssueKind::InvalidChunkCoverage),
        "missing route chunk coverage is detected");

    broken = snapshots;
    for (world::TransportRegionSnapshot& snapshot : broken)
        snapshot.network.links.front().route.back().x += 1;
    Check(hasIssue(world::AuditTransportRegions(broken),
        world::TransportAuditIssueKind::InvalidRoute),
        "route endpoint discontinuity is detected");

    broken = snapshots;
    for (world::TransportRegionSnapshot& snapshot : broken)
    {
        world::TransportLink& link = snapshot.network.links.front();
        link.route = { link.route.front(), link.route.back() };
        link.routeSurfaces = { world::RouteSurface::Land };
    }
    Check(hasIssue(world::AuditTransportRegions(broken),
        world::TransportAuditIssueKind::InvalidRoute),
        "unrefined long route jumps are detected");

    broken = snapshots;
    for (world::TransportRegionSnapshot& snapshot : broken)
        snapshot.network.links.front().routeSurfaces.pop_back();
    Check(hasIssue(world::AuditTransportRegions(broken),
        world::TransportAuditIssueKind::InvalidSurfaces),
        "missing route surface metadata is detected");

    broken = snapshots;
    for (world::TransportRegionSnapshot& snapshot : broken)
    {
        snapshot.network.links.front().hasFreightRail = true;
        snapshot.network.links.front().routeSurfaces.front() =
            world::RouteSurface::Ferry;
    }
    Check(hasIssue(world::AuditTransportRegions(broken),
        world::TransportAuditIssueKind::InvalidFreightRail),
        "through freight rail on a ferry route is detected");

    broken = snapshots;
    for (world::TransportRegionSnapshot& snapshot : broken)
    {
        auto& anchors = snapshot.network.settlements;
        anchors.erase(std::remove_if(anchors.begin(), anchors.end(),
            [](const world::CityAnchor& city) { return city.id == 1002; }),
            anchors.end());
    }
    Check(hasIssue(world::AuditTransportRegions(broken),
        world::TransportAuditIssueKind::MissingEndpoint),
        "link endpoints missing from sampled city data are detected");

    broken = snapshots;
    for (world::TransportRegionSnapshot& snapshot : broken)
        snapshot.network.links.clear();
    const world::TransportAuditReport disconnected =
        world::AuditTransportRegions(broken);
    Check(disconnected.observedComponents == 2
        && disconnected.observedMajorComponents == 2
        && !disconnected.hasOpenBoundary
        && hasIssue(disconnected,
            world::TransportAuditIssueKind::DisconnectedMajorCities),
        "disconnected major cities are detected");

    for (world::TransportRegionSnapshot& snapshot : broken)
        snapshot.network.gatewaySearchExhausted = true;
    Check(hasIssue(world::AuditTransportRegions(broken),
        world::TransportAuditIssueKind::GatewaySearchExhausted),
        "bounded gateway search exhaustion is reported separately");

    broken = snapshots;
    broken.push_back(broken.front());
    Check(hasIssue(world::AuditTransportRegions(broken),
        world::TransportAuditIssueKind::DuplicateRegion),
        "duplicate region snapshots are detected");
}
}

int main()
{
    TestTransport();
    TestMacroRegionOwnership();
    TestSparseBackbone();
    TestRegionalMajorCityAudit();
    TestRedundantLongGateway();
    TestGatewayTieBreaking();
    TestProceduralReciprocityRegression();
    TestRegionalPlanning();
    TestRegionalPlanningFailure();
    TestRegionalPlanningParallel();
    TestRegionalRepresentative();
    TestRoadClasses();
    TestWaterCrossings();
    TestRoadTerrainResponse();
    TestTransportAudit();
    if (failures == 0)
        std::cout << "Transport tests passed.\n";
    return failures == 0 ? 0 : 1;
}
