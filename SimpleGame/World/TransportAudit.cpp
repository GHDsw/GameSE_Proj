#include "TransportAudit.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <tuple>
#include <utility>

namespace world
{
namespace
{
using RegionKey = std::pair<std::int64_t, std::int64_t>;

RegionKey Key(GridCoordinate coordinate)
{
    return { coordinate.x, coordinate.z };
}

bool SamePosition(WorldPosition a, WorldPosition b)
{
    return a.x == b.x && a.z == b.z;
}

bool SameSettlement(const CityAnchor& a, const CityAnchor& b)
{
    return std::tie(a.id, a.candidateCell.x, a.candidateCell.z,
        a.position.x, a.position.z, a.type, a.influenceRadiusMeters,
        a.populationPotential, a.site.flatness, a.site.waterAccess,
        a.site.resourceAccess, a.site.transportPotential,
        a.site.mountainPenalty, a.site.hazardPenalty, a.site.total,
        a.site.viable, a.profile.density, a.profile.wealth,
        a.profile.corporateControl, a.profile.crime, a.profile.pollution,
        a.profile.industrialization, a.profile.verticality,
        a.profile.roadRegularity, a.profile.primaryIndustry)
        == std::tie(b.id, b.candidateCell.x, b.candidateCell.z,
        b.position.x, b.position.z, b.type, b.influenceRadiusMeters,
        b.populationPotential, b.site.flatness, b.site.waterAccess,
        b.site.resourceAccess, b.site.transportPotential,
        b.site.mountainPenalty, b.site.hazardPenalty, b.site.total,
        b.site.viable, b.profile.density, b.profile.wealth,
        b.profile.corporateControl, b.profile.crime, b.profile.pollution,
        b.profile.industrialization, b.profile.verticality,
        b.profile.roadRegularity, b.profile.primaryIndustry);
}

bool SameLink(const TransportLink& a, const TransportLink& b)
{
    if (a.id != b.id || a.settlementA != b.settlementA
        || a.settlementB != b.settlementB || a.roadClass != b.roadClass
        || a.hasFreightRail != b.hasFreightRail
        || a.routeSurfaces != b.routeSurfaces
        || a.route.size() != b.route.size()
        || a.crossedChunks.size() != b.crossedChunks.size())
        return false;
    for (std::size_t i = 0; i < a.route.size(); ++i)
    {
        if (!SamePosition(a.route[i], b.route[i]))
            return false;
    }
    for (std::size_t i = 0; i < a.crossedChunks.size(); ++i)
    {
        if (Key(a.crossedChunks[i]) != Key(b.crossedChunks[i]))
            return false;
    }
    return true;
}

std::uint64_t Root(std::map<std::uint64_t, std::uint64_t>& parents,
    std::uint64_t id)
{
    while (parents[id] != id)
    {
        parents[id] = parents[parents[id]];
        id = parents[id];
    }
    return id;
}
}

TransportAuditReport AuditTransportRegions(
    const std::vector<TransportRegionView>& regions,
    TransportAuditParameters parameters)
{
    TransportAuditReport report;
    std::vector<const TransportRegionView*> ordered;
    ordered.reserve(regions.size());
    for (const TransportRegionView& region : regions)
        ordered.push_back(&region);
    std::sort(ordered.begin(), ordered.end(),
        [](const TransportRegionView* a,
            const TransportRegionView* b)
        { return Key(a->coordinate) < Key(b->coordinate); });

    std::set<RegionKey> sampledRegions;
    std::map<std::uint64_t, CityAnchor> cities;
    std::map<std::uint64_t, TransportJunction> junctions;
    std::map<RegionKey, std::uint64_t> junctionCells;
    std::map<std::uint64_t, TransportLink> links;
    std::map<std::uint64_t, std::set<RegionKey>> linkRegions;
    std::map<std::pair<std::uint64_t, std::uint64_t>, std::uint64_t> connections;
    std::set<std::uint64_t> ownedIds;
    std::set<std::uint64_t> ownedMajorIds;
    const auto issue = [&report](TransportAuditIssueKind kind,
        GridCoordinate region, std::uint64_t featureId)
    { report.issues.push_back({ kind, region, featureId }); };

    for (const TransportRegionView* snapshot : ordered)
    {
        const GridCoordinate region = snapshot->coordinate;
        if (!snapshot->network)
        {
            issue(TransportAuditIssueKind::InvalidRegionReference, region, 0);
            continue;
        }
        if (!sampledRegions.insert(Key(region)).second)
        {
            issue(TransportAuditIssueKind::DuplicateRegion, region, 0);
            continue;
        }
        bool ownsSettlement = false;
        std::set<std::uint64_t> localCities;
        std::set<std::uint64_t> localJunctions;
        std::set<std::uint64_t> localLinks;
        for (const CityAnchor& city : snapshot->network->settlements)
        {
            if (!localCities.insert(city.id).second)
                issue(TransportAuditIssueKind::ConflictingSettlement, region, city.id);
            const auto inserted = cities.emplace(city.id, city);
            if (!inserted.second
                && !SameSettlement(inserted.first->second, city))
                issue(TransportAuditIssueKind::ConflictingSettlement,
                    region, city.id);
            if (Key(GridAt(city.position, kMacroRegionSize)) == Key(region))
            {
                ownsSettlement = true;
                ownedIds.insert(city.id);
                if (city.type >= SettlementType::MajorCity)
                    ownedMajorIds.insert(city.id);
            }
        }
        if (ownsSettlement && snapshot->network->gatewaySearchExhausted)
            issue(TransportAuditIssueKind::GatewaySearchExhausted,
                region, 0);
        for (const auto& junction : snapshot->network->junctions)
        {
            if (!localJunctions.insert(junction.id).second)
                issue(TransportAuditIssueKind::ConflictingJunction, region, junction.id);
            const auto inserted = junctions.emplace(junction.id, junction);
            const auto cell = junctionCells.emplace(Key(junction.cell), junction.id);
            if ((!inserted.second
                && (!SamePosition(inserted.first->second.position, junction.position)
                    || Key(inserted.first->second.cell) != Key(junction.cell)))
                || (!cell.second && cell.first->second != junction.id)
                || Key(GridAt(junction.position, kBackboneCellMeters)) != Key(junction.cell))
                issue(TransportAuditIssueKind::ConflictingJunction, region, junction.id);
        }
        for (const TransportLink& link : snapshot->network->links)
        {
            if (!localLinks.insert(link.id).second)
                issue(TransportAuditIssueKind::DuplicateConnection, region, link.id);
            linkRegions[link.id].insert(Key(region));
            const auto inserted = links.emplace(link.id, link);
            if (!inserted.second && !SameLink(inserted.first->second, link))
                issue(TransportAuditIssueKind::ConflictingLink,
                    region, link.id);
            const auto pair = std::make_pair(
                (std::min)(link.settlementA, link.settlementB),
                (std::max)(link.settlementA, link.settlementB));
            const auto connection = connections.emplace(pair, link.id);
            if (!connection.second && connection.first->second != link.id)
                issue(TransportAuditIssueKind::DuplicateConnection,
                    region, link.id);
        }
        if (snapshot->network->globalBackbone)
        {
            const auto& network = *snapshot->network;
            const GridCoordinate expected = {
                FloorDiv(region.x, kBackboneCellMacroRegions),
                FloorDiv(region.z, kBackboneCellMacroRegions) };
            const auto hub = std::find_if(network.junctions.begin(), network.junctions.end(),
                [&expected](const TransportJunction& j) { return Key(j.cell) == Key(expected); });
            bool complete = Key(network.backboneCell) == Key(expected)
                && hub != network.junctions.end();
            if (complete)
            {
                if (network.backboneRepresentative)
                {
                    const auto id = *network.backboneRepresentative;
                    const auto city = std::find_if(network.settlements.begin(), network.settlements.end(),
                        [id](const CityAnchor& c) { return c.id == id; });
                    if (city == network.settlements.end()
                        || Key(GridAt(city->position, kMacroRegionSize)) != Key(region)
                        || std::none_of(network.links.begin(), network.links.end(),
                            [&](const TransportLink& link)
                            { return link.settlementA == (std::min)(id, hub->id)
                                && link.settlementB == (std::max)(id, hub->id); }))
                        complete = false;
                }
                for (const auto neighbor : TransportBackboneNeighbors(expected))
                {
                    const auto other = std::find_if(network.junctions.begin(), network.junctions.end(),
                        [&neighbor](const TransportJunction& j) { return Key(j.cell) == Key(neighbor); });
                    if (other == network.junctions.end()
                        || std::none_of(network.links.begin(), network.links.end(),
                            [&](const TransportLink& link)
                            { return link.settlementA == (std::min)(hub->id, other->id)
                                && link.settlementB == (std::max)(hub->id, other->id); }))
                        complete = false;
                }
            }
            if (!complete)
                issue(TransportAuditIssueKind::IncompleteBackbone, region, 0);
            else
                ++report.verifiedBackboneRegions;
        }
    }
    report.ownedSettlements = ownedIds.size();
    report.uniqueLinks = links.size();
    report.junctions = junctions.size();

    std::map<std::uint64_t, std::uint64_t> parents;
    std::map<std::uint64_t, WorldPosition> positions;
    for (const auto& city : cities)
    {
        parents.emplace(city.first, city.first);
        positions.emplace(city.first, city.second.position);
    }
    for (const auto& junction : junctions)
    {
        if (!positions.emplace(junction.first, junction.second.position).second)
            issue(TransportAuditIssueKind::ConflictingJunction, {}, junction.first);
        parents.emplace(junction.first, junction.first);
    }
    for (const auto& entry : links)
    {
        const TransportLink& link = entry.second;
        GridCoordinate region;
        const auto a = positions.find(link.settlementA);
        const auto b = positions.find(link.settlementB);
        if (a == positions.end() || b == positions.end())
        {
            issue(TransportAuditIssueKind::MissingEndpoint, region, link.id);
            continue;
        }
        region = GridAt(a->second, kMacroRegionSize);
        const RegionKey ownerA = Key(region);
        const RegionKey ownerB = Key(GridAt(b->second,
            kMacroRegionSize));
        if (ownerA != ownerB)
        {
            if (sampledRegions.count(ownerA) != 0
                && (cities.count(a->first) != 0 || junctions.count(b->first) != 0)
                && linkRegions[link.id].count(ownerA) == 0)
                issue(TransportAuditIssueKind::MissingReciprocalLink,
                    region, link.id);
            if (sampledRegions.count(ownerB) != 0
                && (cities.count(b->first) != 0 || junctions.count(a->first) != 0)
                && linkRegions[link.id].count(ownerB) == 0)
                issue(TransportAuditIssueKind::MissingReciprocalLink,
                    GridAt(b->second, kMacroRegionSize), link.id);
        }
        bool valid = true;
        if (link.settlementA == link.settlementB || link.route.size() < 2
            || !SamePosition(link.route.front(), a->second)
            || !SamePosition(link.route.back(), b->second))
            valid = false;
        if (valid)
        {
            for (std::size_t i = 1; i < link.route.size(); ++i)
            {
                const double length = std::hypot(
                    TransportCoordinateDelta(link.route[i - 1].x, link.route[i].x),
                    TransportCoordinateDelta(link.route[i - 1].z, link.route[i].z));
                const bool transfer = link.route.size() == 2 && length == 0.0
                    && (junctions.count(a->first) != 0 || junctions.count(b->first) != 0);
                if ((!transfer && length <= 0.0)
                    || length > parameters.maximumRouteSegmentMeters)
                    valid = false;
            }
        }
        if (!valid)
            issue(TransportAuditIssueKind::InvalidRoute, region, link.id);
        const bool validSurfaces = !link.route.empty()
            && link.routeSurfaces.size() + 1 == link.route.size()
            && std::all_of(link.routeSurfaces.begin(),
                link.routeSurfaces.end(), [](RouteSurface surface)
                {
                    return surface == RouteSurface::Land
                        || surface == RouteSurface::Bridge
                        || surface == RouteSurface::Ferry;
                });
        if (!validSurfaces)
        {
            issue(TransportAuditIssueKind::InvalidSurfaces, region, link.id);
            valid = false;
        }
        if (link.hasFreightRail
            && std::find(link.routeSurfaces.begin(), link.routeSurfaces.end(),
                RouteSurface::Ferry) != link.routeSurfaces.end())
        {
            issue(TransportAuditIssueKind::InvalidFreightRail,
                region, link.id);
            valid = false;
        }
        if (valid)
        {
            std::vector<GridCoordinate> expected;
            CollectTransportChunks(link.route, expected);
            bool matches = expected.size() == link.crossedChunks.size();
            if (matches)
            {
                for (std::size_t i = 0; i < expected.size(); ++i)
                {
                    if (Key(expected[i]) != Key(link.crossedChunks[i]))
                        matches = false;
                }
            }
            if (!matches)
            {
                issue(TransportAuditIssueKind::InvalidChunkCoverage,
                    region, link.id);
                valid = false;
            }
        }
        if (valid)
            parents[Root(parents, link.settlementB)] = Root(parents,
                link.settlementA);
    }
    std::set<std::uint64_t> components;
    std::set<std::uint64_t> majorComponents;
    for (std::uint64_t id : ownedIds)
    {
        if (parents.count(id) == 0)
            continue;
        const std::uint64_t root = Root(parents, id);
        components.insert(root);
        if (ownedMajorIds.count(id) != 0)
            majorComponents.insert(root);
    }
    report.observedComponents = components.size();
    report.observedMajorComponents = majorComponents.size();
    if (components.size() > 1)
        issue(TransportAuditIssueKind::DisconnectedObservedGraph, {}, 0);
    if (majorComponents.size() > 1)
        issue(TransportAuditIssueKind::DisconnectedMajorCities, {}, 0);
    for (const auto& city : cities)
    {
        if (sampledRegions.count(Key(GridAt(city.second.position,
            kMacroRegionSize))) == 0)
            report.hasOpenBoundary = true;
    }
    for (const auto& junction : junctions)
    {
        if (sampledRegions.count(Key(GridAt(junction.second.position,
            kMacroRegionSize))) == 0)
            report.hasOpenBoundary = true;
    }
    std::sort(report.issues.begin(), report.issues.end(),
        [](const TransportAuditIssue& a, const TransportAuditIssue& b)
        {
            return std::tie(a.kind, a.region.x, a.region.z, a.featureId)
                < std::tie(b.kind, b.region.x, b.region.z, b.featureId);
        });
    return report;
}

TransportAuditReport AuditTransportRegions(
    const std::vector<TransportRegionSnapshot>& snapshots,
    TransportAuditParameters parameters)
{
    std::vector<TransportRegionView> regions;
    regions.reserve(snapshots.size());
    for (const TransportRegionSnapshot& snapshot : snapshots)
        regions.push_back({ snapshot.coordinate, &snapshot.network });
    return AuditTransportRegions(regions, parameters);
}
}
