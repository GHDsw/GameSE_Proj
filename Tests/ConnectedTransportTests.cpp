#include <algorithm>
#include <iostream>
#include <future>
#include <map>
#include <utility>

#include "../SimpleGame/World/TransportAudit.h"

namespace
{
int failures = 0;
void Check(bool value, const char* message)
{
    if (!value) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}
world::CityAnchor City(std::uint64_t id, world::GridCoordinate macro)
{
    world::CityAnchor city;
    city.id = id;
    city.position = { macro.x * world::kMacroRegionSize + 10000,
        macro.z * world::kMacroRegionSize + 10000 };
    city.type = world::SettlementType::MajorCity;
    city.populationPotential = 0.8f;
    return city;
}
bool Has(const world::TransportAuditReport& report, world::TransportAuditIssueKind kind)
{
    return std::any_of(report.issues.begin(), report.issues.end(),
        [kind](const world::TransportAuditIssue& issue) { return issue.kind == kind; });
}

std::uint64_t Fingerprint(const world::TransportNetwork& network)
{
    std::uint64_t hash = network.globalBackbone ? 1 : 0;
    for (const auto& junction : network.junctions)
    {
        hash = world::Mix64(hash ^ junction.id);
        hash = world::Mix64(hash ^ static_cast<std::uint64_t>(junction.position.x));
        hash = world::Mix64(hash ^ static_cast<std::uint64_t>(junction.position.z));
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

void TestCorridor(bool ocean)
{
    const auto first = ocean ? world::GridCoordinate{ -32, -32 }
        : world::GridCoordinate{ 0, 0 };
    const auto last = ocean ? world::GridCoordinate{ 32, 32 }
        : world::GridCoordinate{ 384, 0 };
    const std::vector<world::CityAnchor> cities = { City(3001, first), City(3002, last) };
    const auto source = [&cities](world::GridCoordinate region,
        std::vector<world::CityAnchor>& output)
    {
        output.clear();
        for (const auto& city : cities)
        {
            const auto owner = world::GridAt(city.position, world::kMacroRegionSize);
            if (owner.x == region.x && owner.z == region.z)
                output.push_back(city);
        }
        return true;
    };
    const auto terrain = [ocean](world::WorldPosition)
    { world::TerrainSample sample; sample.ocean = ocean; return sample; };
    const world::TransportGenerator generator(terrain, source);
    std::vector<world::TransportRegionSnapshot> snapshots;
    const auto add = [&](world::GridCoordinate macro)
    {
        world::TransportRegionSnapshot snapshot;
        snapshot.coordinate = macro;
        Check(generator.TryGenerateMacroRegion(macro, snapshot.network),
            "connected corridor generation succeeds");
        Check(!snapshot.network.gatewaySearchExhausted && snapshot.network.globalBackbone,
            "empty regions retain a global route instead of exhausted city search");
        if (ocean)
        {
            for (const auto& link : snapshot.network.links)
                Check(!link.hasFreightRail && std::all_of(link.routeSurfaces.begin(),
                    link.routeSurfaces.end(), [](world::RouteSurface surface)
                    { return surface == world::RouteSurface::Ferry; }),
                    "ocean backbone remains a ferry route without through rail");
        }
        snapshots.push_back(std::move(snapshot));
    };
    for (auto x = first.x; x <= last.x; x += world::kBackboneCellMacroRegions)
        add({ x, first.z });
    for (auto z = first.z + world::kBackboneCellMacroRegions; z <= last.z;
        z += world::kBackboneCellMacroRegions)
        add({ last.x, z });
    const auto report = world::AuditTransportRegions(snapshots);
    Check(report.ownedSettlements == 2 && report.observedMajorComponents == 1
        && report.issues.empty() && report.junctions > 2,
        "explicit empty-cell witness path connects distant major cities without inventing cities");
    auto broken = snapshots;
    broken.front().network.links.pop_back();
    Check(!world::AuditTransportRegions(broken).issues.empty(),
        "deleted backbone or city attachment is detected");
    broken = snapshots;
    broken.front().network.junctions.front().position.x += world::kBackboneCellMeters;
    Check(Has(world::AuditTransportRegions(broken), world::TransportAuditIssueKind::ConflictingJunction),
        "junction position/cell corruption is detected");
    // Regenerating a cell must reproduce every route even after visiting the
    // corridor in a different order. Audit compares the complete shared data.
    for (auto it = snapshots.rbegin(); it != snapshots.rend(); ++it)
    {
        world::TransportNetwork repeated;
        Check(generator.TryGenerateMacroRegion(it->coordinate, repeated),
            "reverse corridor generation succeeds");
        Check(Fingerprint(repeated) == Fingerprint(it->network),
            "reverse generation preserves all routes, junctions, surfaces and chunks");
        it->network = std::move(repeated);
    }
    Check(world::AuditTransportRegions(snapshots).issues.empty(),
        "reverse generation reproduces reciprocal routes and junctions");
}

void TestEmptyAndTransfer()
{
    const auto empty = [](world::GridCoordinate, std::vector<world::CityAnchor>& output)
    { output.clear(); return true; };
    const auto flat = [](world::WorldPosition) { return world::TerrainSample{}; };
    const world::TransportGenerator emptyGenerator(flat, empty);
    world::TransportNetwork network;
    Check(emptyGenerator.TryGenerateMacroRegion({ 0, 0 }, network)
        && network.settlements.empty() && network.links.size() == 4
        && network.junctions.size() == 5,
        "an entirely empty world still has a finite, lazily generated routing backbone");
    auto duplicate = network;
    duplicate.links.push_back(duplicate.links.front());
    Check(Has(world::AuditTransportRegions(
        std::vector<world::TransportRegionSnapshot>{ { { 0, 0 }, duplicate } }),
        world::TransportAuditIssueKind::DuplicateConnection),
        "duplicate links inside one region are detected");
    duplicate = network;
    duplicate.junctions.push_back(duplicate.junctions.front());
    Check(Has(world::AuditTransportRegions(
        std::vector<world::TransportRegionSnapshot>{ { { 0, 0 }, duplicate } }),
        world::TransportAuditIssueKind::ConflictingJunction),
        "duplicate junctions inside one region are detected");
    world::TransportJunction junction;
    Check(world::TryMakeTransportJunction({ 0, 0 }, world::kWorldSeed,
        world::kTransportGeneratorVersion, junction), "transfer junction generates");
    auto city = City(0, { 0, 0 }); // Zero is a valid stable endpoint ID.
    city.position = junction.position;
    const auto owner = world::GridAt(city.position, world::kMacroRegionSize);
    const auto source = [city, owner](world::GridCoordinate region,
        std::vector<world::CityAnchor>& output)
    {
        output.clear();
        if (region.x == owner.x && region.z == owner.z) output.push_back(city);
        return true;
    };
    const world::TransportGenerator generator(flat, source);
    Check(generator.TryGenerateMacroRegion(owner, network)
        && network.backboneRepresentative.has_value()
        && *network.backboneRepresentative == 0,
        "co-located city and junction preserve a zero-valued city ID");
    auto report = world::AuditTransportRegions(
        std::vector<world::TransportRegionSnapshot>{ { owner, network } });
    Check(report.issues.empty() && report.ownedSettlements == 1,
        "co-located transfer is valid and junctions are not counted as cities");
    network.links.erase(std::remove_if(network.links.begin(), network.links.end(),
        [](const world::TransportLink& link)
        { return link.settlementA == 0 || link.settlementB == 0; }), network.links.end());
    Check(Has(world::AuditTransportRegions(
        std::vector<world::TransportRegionSnapshot>{ { owner, network } }),
        world::TransportAuditIssueKind::IncompleteBackbone),
        "missing representative attachment is detected even for a single city");
    world::TransportNetwork unchanged;
    unchanged.globalBackbone = true;
    const world::TransportGenerator failed(flat,
        [](world::GridCoordinate, std::vector<world::CityAnchor>&) { return false; });
    Check(!failed.TryGenerateMacroRegion({ 0, 0 }, unchanged)
        && unchanged.globalBackbone && unchanged.links.empty(),
        "failed connected generation preserves the caller's output");
    constexpr auto minimum = (std::numeric_limits<std::int64_t>::min)() / world::kMacroRegionSize;
    constexpr auto maximum = (std::numeric_limits<std::int64_t>::max)() / world::kMacroRegionSize;
    const world::GridCoordinate corner = { minimum, maximum };
    Check(emptyGenerator.TryGenerateMacroRegion(corner, network)
        && network.links.size() == 2,
        "signed world corner generates bounded routes without overflow");
    Check(world::AuditTransportRegions(
        std::vector<world::TransportRegionSnapshot>{ { corner, network } }).issues.empty(),
        "world-edge surfaces, short deltas and chunk traversal remain valid");
}

void TestProceduralCaches()
{
    const world::TerrainGenerator terrain;
    const world::CityGenerator cities(terrain);
    const world::TransportGenerator generator(terrain, cities);
    const auto worker = [&generator]()
    {
        world::TransportNetwork network;
        return generator.TryGenerateMacroRegion({ 0, 0 }, network)
            ? Fingerprint(network) : 0ULL;
    };
    auto first = std::async(std::launch::async, worker);
    auto second = std::async(std::launch::async, worker);
    const auto fingerprint = first.get();
    Check(fingerprint != 0 && fingerprint == second.get() && fingerprint == worker(),
        "concurrent cold backbone generation and warm caches produce identical routes");
}
}

int main()
{
    TestCorridor(false);
    TestCorridor(true);
    TestEmptyAndTransfer();
    TestProceduralCaches();
    if (failures == 0) std::cout << "Connected transport tests passed.\n";
    return failures == 0 ? 0 : 1;
}
