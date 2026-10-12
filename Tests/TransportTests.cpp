#include <algorithm>
#include <cstdint>
#include <future>
#include <iostream>
#include <map>
#include <set>
#include <vector>

#include "../SimpleGame/World/Transport.h"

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
    std::uint64_t hash = 0;
    for (const world::TransportLink& link : network.links)
    {
        hash = world::Mix64(hash ^ link.id);
        hash = world::Mix64(hash ^ link.settlementA);
        hash = world::Mix64(hash ^ link.settlementB);
        hash = world::Mix64(hash ^ static_cast<std::uint64_t>(link.roadClass));
        hash = world::Mix64(hash ^ (link.hasFreightRail ? 1 : 0));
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
        Check(generator.TryGenerateMacroRegion(coordinate, network),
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
    for (auto region = coordinates.rbegin(); region != coordinates.rend(); ++region)
    {
        world::TransportNetwork network;
        Check(generator.TryGenerateMacroRegion(*region, network),
            "reverse-order macro transport generates");
        Check(snapshots[{ region->x, region->z }] == Fingerprint(network),
            "macro transport is independent of camera visit order");
    }
}
}

int main()
{
    TestTransport();
    TestMacroRegionOwnership();
    if (failures == 0)
        std::cout << "Transport tests passed.\n";
    return failures == 0 ? 0 : 1;
}
