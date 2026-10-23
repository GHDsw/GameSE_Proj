#include <chrono>
#include <cstdint>
#include <iostream>
#include <vector>

#include "../SimpleGame/World/Transport.h"

namespace
{
std::uint64_t Fingerprint(const world::TransportNetwork& network)
{
    std::uint64_t hash = 0;
    for (const auto& city : network.settlements)
    {
        hash = world::Mix64(hash ^ city.id);
        hash = world::Mix64(hash ^ static_cast<std::uint64_t>(city.position.x));
        hash = world::Mix64(hash ^ static_cast<std::uint64_t>(city.position.z));
    }
    for (const auto& link : network.links)
    {
        hash = world::Mix64(hash ^ link.id ^ link.settlementA ^ link.settlementB);
        hash = world::Mix64(hash ^ static_cast<std::uint64_t>(link.roadClass));
        hash = world::Mix64(hash ^ (link.hasFreightRail ? 1ULL : 0ULL));
        for (const auto point : link.route)
        {
            hash = world::Mix64(hash ^ static_cast<std::uint64_t>(point.x));
            hash = world::Mix64(hash ^ static_cast<std::uint64_t>(point.z));
        }
        for (const auto surface : link.routeSurfaces)
            hash = world::Mix64(hash ^ static_cast<std::uint64_t>(surface));
        for (const auto chunk : link.crossedChunks)
        {
            hash = world::Mix64(hash ^ static_cast<std::uint64_t>(chunk.x));
            hash = world::Mix64(hash ^ static_cast<std::uint64_t>(chunk.z));
        }
    }
    return hash;
}
}

int main()
{
    // Three fresh generators; representative discovery mirrors the runtime
    // verification setup and is deliberately outside the measured interval.
    for (int trial = 0; trial < 3; ++trial)
    {
        const world::TerrainGenerator terrain;
        const world::CityGenerator cities(terrain);
        const world::TransportGenerator transport(terrain, cities);
        const int span = world::TransportParameters{}.planningRegionMacroRegions;
        std::vector<world::CityAnchor> anchors;
        for (int z = 0; z < span; ++z)
        {
            for (int x = 0; x < span; ++x)
            {
                std::vector<world::CityAnchor> region;
                if (!cities.TryGenerateMacroRegion({ x, z }, region))
                    return 1;
                anchors.insert(anchors.end(), region.begin(), region.end());
            }
        }
        const auto* representative = world::SelectRegionalRepresentative(anchors);
        if (!representative)
            return 1;
        const auto owner = world::GridAt(representative->position, world::kMacroRegionSize);
        std::uint64_t coldFingerprint = 0;
        for (const bool warm : { false, true })
        {
            world::TransportNetwork network;
            world::TransportGenerationStats stats;
            const auto start = std::chrono::steady_clock::now();
            if (!transport.TryGenerateConnectedMacroRegion(owner, network, &stats))
                return 1;
            const double elapsed = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - start).count();
            const auto fingerprint = Fingerprint(network);
            // Cold/warm identity is invariant; a generator-version change may
            // intentionally change link IDs and topology from older versions.
            if (warm && fingerprint != coldFingerprint)
                return 1;
            coldFingerprint = fingerprint;
            std::cout << "trial " << trial << " | warm " << warm << " | owner "
                << owner.x << ',' << owner.z << " | total ms " << elapsed
                << " | city lookup ms " << stats.cityLookupMilliseconds
                << " | planning ms " << stats.planningMilliseconds
                << " | routes ms " << stats.routeMilliseconds
                << " | fingerprint " << fingerprint << '\n';
        }
    }
}
