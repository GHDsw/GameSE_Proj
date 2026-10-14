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
        for (const CityAnchor& city : snapshot->network->settlements)
        {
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
        for (const TransportLink& link : snapshot->network->links)
        {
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
    }
    report.ownedSettlements = ownedIds.size();
    report.uniqueLinks = links.size();

    std::map<std::uint64_t, std::uint64_t> parents;
    for (const auto& city : cities)
        parents.emplace(city.first, city.first);
    for (const auto& entry : links)
    {
        const TransportLink& link = entry.second;
        GridCoordinate region;
        const auto a = cities.find(link.settlementA);
        const auto b = cities.find(link.settlementB);
        if (a == cities.end() || b == cities.end())
        {
            issue(TransportAuditIssueKind::MissingEndpoint, region, link.id);
            continue;
        }
        region = GridAt(a->second.position, kMacroRegionSize);
        const RegionKey ownerA = Key(region);
        const RegionKey ownerB = Key(GridAt(b->second.position,
            kMacroRegionSize));
        if (ownerA != ownerB)
        {
            if (sampledRegions.count(ownerA) != 0
                && linkRegions[link.id].count(ownerA) == 0)
                issue(TransportAuditIssueKind::MissingReciprocalLink,
                    region, link.id);
            if (sampledRegions.count(ownerB) != 0
                && linkRegions[link.id].count(ownerB) == 0)
                issue(TransportAuditIssueKind::MissingReciprocalLink,
                    GridAt(b->second.position, kMacroRegionSize), link.id);
        }
        bool valid = true;
        if (link.settlementA == link.settlementB || link.route.size() < 2
            || !SamePosition(link.route.front(), a->second.position)
            || !SamePosition(link.route.back(), b->second.position))
            valid = false;
        if (valid)
        {
            for (std::size_t i = 1; i < link.route.size(); ++i)
            {
                const double length = std::hypot(
                    static_cast<double>(link.route[i].x)
                        - link.route[i - 1].x,
                    static_cast<double>(link.route[i].z)
                        - link.route[i - 1].z);
                if (length <= 0.0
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
