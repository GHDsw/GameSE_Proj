#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Transport.h"

namespace world
{
struct TransportRegionSnapshot
{
    GridCoordinate coordinate;
    TransportNetwork network;
};

struct TransportRegionView
{
    GridCoordinate coordinate;
    const TransportNetwork* network = nullptr;
};

enum class TransportAuditIssueKind : std::uint8_t
{
    DuplicateRegion,
    ConflictingSettlement,
    ConflictingLink,
    DuplicateConnection,
    MissingEndpoint,
    InvalidRoute,
    InvalidSurfaces,
    InvalidFreightRail,
    InvalidChunkCoverage,
    GatewaySearchExhausted,
    DisconnectedObservedGraph,
    DisconnectedMajorCities,
    InvalidRegionReference,
    MissingReciprocalLink,
    ConflictingJunction,
    IncompleteBackbone
};

struct TransportAuditIssue
{
    TransportAuditIssueKind kind = TransportAuditIssueKind::InvalidRoute;
    GridCoordinate region;
    std::uint64_t featureId = 0;
};

struct TransportAuditReport
{
    std::size_t ownedSettlements = 0;
    std::size_t uniqueLinks = 0;
    std::size_t junctions = 0;
    std::size_t verifiedBackboneRegions = 0;
    std::size_t observedComponents = 0;
    std::size_t observedMajorComponents = 0;
    // An observed component can still connect through uninspected regions.
    bool hasOpenBoundary = false;
    std::vector<TransportAuditIssue> issues;
};

struct TransportAuditParameters
{
    double maximumRouteSegmentMeters = 12288.0;
};

// Audits only the supplied snapshots. A disconnected observed graph is not
// proof of global isolation when hasOpenBoundary is true.
TransportAuditReport AuditTransportRegions(
    const std::vector<TransportRegionSnapshot>& snapshots,
    TransportAuditParameters parameters = {});

// The networks must remain alive for the duration of this call. This form
// avoids copying route data from the live debug-view cache.
TransportAuditReport AuditTransportRegions(
    const std::vector<TransportRegionView>& regions,
    TransportAuditParameters parameters = {});
}
