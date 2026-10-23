#include <chrono>
#include <exception>
#include <iostream>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "../SimpleGame/World/TransportAudit.h"

namespace
{
const char* IssueName(world::TransportAuditIssueKind kind)
{
    using Kind = world::TransportAuditIssueKind;
    switch (kind)
    {
    case Kind::DuplicateRegion: return "duplicate region";
    case Kind::ConflictingSettlement: return "conflicting settlement";
    case Kind::ConflictingLink: return "conflicting link";
    case Kind::DuplicateConnection: return "duplicate connection";
    case Kind::MissingEndpoint: return "missing endpoint";
    case Kind::InvalidRoute: return "invalid route";
    case Kind::InvalidSurfaces: return "invalid surfaces";
    case Kind::InvalidFreightRail: return "invalid freight rail";
    case Kind::InvalidChunkCoverage: return "invalid chunk coverage";
    case Kind::GatewaySearchExhausted: return "gateway search exhausted";
    case Kind::DisconnectedObservedGraph: return "disconnected observed graph";
    case Kind::DisconnectedMajorCities: return "disconnected major cities";
    case Kind::InvalidRegionReference: return "invalid region reference";
    case Kind::MissingReciprocalLink: return "missing reciprocal link";
    case Kind::ConflictingJunction: return "conflicting junction";
    case Kind::IncompleteBackbone: return "incomplete backbone";
    }
    return "unknown";
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 5 && argc != 6)
        {
            std::cerr << "Usage: TransportSurvey minX minZ width height [seed]\n";
            return 2;
        }
        const std::int64_t minX = std::stoll(argv[1]);
        const std::int64_t minZ = std::stoll(argv[2]);
        const int width = std::stoi(argv[3]);
        const int height = std::stoi(argv[4]);
        const std::uint64_t seed = argc == 6 ? std::stoull(argv[5])
            : world::kWorldSeed;
        if (width < 1 || height < 1 || width > 32 || height > 32)
            return 2;
        const world::TerrainGenerator terrain(seed);
        const world::CityGenerator cities(terrain, seed);
        const world::TransportGenerator transport(terrain, cities, seed);
        std::vector<world::TransportRegionSnapshot> snapshots;
        const auto start = std::chrono::steady_clock::now();
        double lookupMs = 0.0;
        double routeMs = 0.0;
        double planningMs = 0.0;
        std::size_t cachedPlans = 0;
        std::size_t computed = 0;
        std::size_t reused = 0;
        for (int z = 0; z < height; ++z)
        {
            for (int x = 0; x < width; ++x)
            {
                world::TransportRegionSnapshot snapshot;
                if (!world::TryAdd(minX, x, snapshot.coordinate.x)
                    || !world::TryAdd(minZ, z, snapshot.coordinate.z))
                    return 2;
                world::TransportGenerationStats stats;
                if (!transport.TryGenerateConnectedMacroRegion(snapshot.coordinate,
                    snapshot.network, &stats))
                {
                    std::cerr << "Generation failed at "
                        << snapshot.coordinate.x << ',' << snapshot.coordinate.z
                        << '\n';
                    return 1;
                }
                lookupMs += stats.cityLookupMilliseconds;
                routeMs += stats.routeMilliseconds;
                planningMs += stats.planningMilliseconds;
                cachedPlans += stats.planningCacheHits;
                computed += stats.routeComputations;
                reused += stats.routeCacheHits;
                snapshots.push_back(std::move(snapshot));
            }
        }
        const world::TransportAuditReport report =
            world::AuditTransportRegions(snapshots);
        const double elapsed = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
        std::cout << "seed " << seed << " | version "
            << world::kTransportGeneratorVersion << " | regions " << snapshots.size()
            << " | cities " << report.ownedSettlements << " | links "
            << report.uniqueLinks << " | components " << report.observedComponents
            << " | major components " << report.observedMajorComponents
            << " | open boundary " << report.hasOpenBoundary
            << " | total ms " << elapsed << " | city lookup ms " << lookupMs
            << " | routes ms " << routeMs << " | computed " << computed
            << " | cached " << reused << " | planning ms " << planningMs
            << " | cached plans " << cachedPlans << '\n';
        std::map<world::TransportAuditIssueKind, std::size_t> counts;
        std::map<std::uint64_t, world::CityAnchor> anchors;
        std::map<std::uint64_t, const world::TransportLink*> links;
        for (const auto& snapshot : snapshots)
        {
            for (const auto& city : snapshot.network.settlements)
                anchors.emplace(city.id, city);
            for (const auto& link : snapshot.network.links)
                links.emplace(link.id, &link);
        }
        bool invalid = false;
        if (report.verifiedBackboneRegions != snapshots.size())
        {
            std::cerr << "Not every requested region has a complete global backbone.\n";
            invalid = true;
        }
        for (const world::TransportAuditIssue& issue : report.issues)
        {
            ++counts[issue.kind];
            const bool boundaryWarning = report.hasOpenBoundary
                && (issue.kind == world::TransportAuditIssueKind::DisconnectedObservedGraph
                    || issue.kind == world::TransportAuditIssueKind::DisconnectedMajorCities);
            if (!boundaryWarning)
            {
                invalid = true;
                std::cout << "  " << IssueName(issue.kind) << " at "
                    << issue.region.x << ',' << issue.region.z
                    << " feature " << issue.featureId << '\n';
                const auto found = links.find(issue.featureId);
                if (found != links.end())
                {
                    for (std::uint64_t id : { found->second->settlementA,
                        found->second->settlementB })
                    {
                        const auto city = anchors.find(id);
                        if (city != anchors.end())
                        {
                            const auto owner = world::GridAt(city->second.position,
                                world::kMacroRegionSize);
                            std::cout << "    endpoint " << id << " owner "
                                << owner.x << ',' << owner.z << " position "
                                << city->second.position.x << ','
                                << city->second.position.z << '\n';
                        }
                    }
                }
            }
        }
        for (const auto& count : counts)
            std::cout << IssueName(count.first) << ": " << count.second << '\n';
        return invalid ? 1 : 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
