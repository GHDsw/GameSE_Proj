#pragma once

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "CityPlacement.h"

namespace world
{
// v6 adds regional gateways and coarse-to-fine route planning.
constexpr std::uint32_t kTransportGeneratorVersion = 6;

enum class RoadClass : std::uint8_t
{
    LocalRoad,
    Highway,
    Interstate,
    CorporateExpressway
};

enum class RouteSurface : std::uint8_t
{
    Land,
    Bridge,
    Ferry
};

struct TransportLink
{
    std::uint64_t id = 0;
    std::uint64_t settlementA = 0;
    std::uint64_t settlementB = 0;
    RoadClass roadClass = RoadClass::LocalRoad;
    bool hasFreightRail = false;
    std::vector<WorldPosition> route;
    // One surface per pair of consecutive route waypoints.
    std::vector<RouteSurface> routeSurfaces;
    std::vector<GridCoordinate> crossedChunks;
};

struct TransportNetwork
{
    std::vector<CityAnchor> settlements;
    std::vector<TransportLink> links;
    // Only meaningful for a generated macro region with owned settlements.
    bool gatewaySearchExhausted = false;
};

// Returns the exact ordered set of chunks traversed by a materialized route.
void CollectTransportChunks(const std::vector<WorldPosition>& route,
    std::vector<GridCoordinate>& output);

struct TransportParameters
{
    std::int64_t routeCellMeters = 4096;
    int routeMarginCells = 8;
    int maximumRouteSideCells = 160;
    float slopePenalty = 14.0f;
    float waterPenalty = 18.0f;
    float mountainPenalty = 4.0f;
    float highwayTerrainPenaltyScale = 0.85f;
    float interstateTerrainPenaltyScale = 0.60f;
    float corporateTerrainPenaltyScale = 0.35f;
    float economicLinkMaximumDistanceMeters = 115000.0f;
    float economicLinkMinimumValue = 1.25f;
    int maximumBackboneGapMacroRegions = 8;
    int maximumRegionalGapMacroRegions = 16;
    std::int64_t regionalRouteCellMeters = 16384;
    std::int64_t surfaceProbeMeters = 1024;
    float maximumBridgeSpanMeters = 10000.0f;
};

class TransportGenerator
{
public:
    using SettlementSource = std::function<bool(GridCoordinate,
        std::vector<CityAnchor>&)>;
    using TerrainSource = std::function<TerrainSample(WorldPosition)>;

    TransportGenerator(const TerrainGenerator& terrain,
        const CityGenerator& cities, std::uint64_t worldSeed = kWorldSeed,
        std::uint32_t version = kTransportGeneratorVersion,
        TransportParameters parameters = {})
        : terrainSource_([&terrain](WorldPosition position)
            { return terrain.Sample(position); }),
          settlements_([&cities](GridCoordinate coordinate,
            std::vector<CityAnchor>& output)
            { return cities.TryGenerateMacroRegion(coordinate, output); }),
          worldSeed_(worldSeed),
          version_(version), parameters_(parameters) {}

    TransportGenerator(const TerrainGenerator& terrain,
        SettlementSource settlements, std::uint64_t worldSeed = kWorldSeed,
        std::uint32_t version = kTransportGeneratorVersion,
        TransportParameters parameters = {})
        : terrainSource_([&terrain](WorldPosition position)
            { return terrain.Sample(position); }),
          settlements_(std::move(settlements)),
          worldSeed_(worldSeed), version_(version),
          parameters_(parameters) {}

    TransportGenerator(TerrainSource terrainSource,
        SettlementSource settlements, std::uint64_t worldSeed = kWorldSeed,
        std::uint32_t version = kTransportGeneratorVersion,
        TransportParameters parameters = {})
        : terrainSource_(std::move(terrainSource)),
          settlements_(std::move(settlements)),
          worldSeed_(worldSeed), version_(version),
          parameters_(parameters) {}

    // Each macro region owns its local topology decision regardless of camera
    // position. Links incident to its settlements may be shared with another
    // macro region; stable IDs allow consumers to deduplicate them.
    bool TryGenerateMacroRegion(GridCoordinate coordinate,
        TransportNetwork& output) const;
    bool TryBuildNetwork(std::vector<CityAnchor> settlements,
        TransportNetwork& output) const;

private:
    bool TryBuildTopology(std::vector<CityAnchor> settlements,
        TransportNetwork& output) const;
    bool TryMaterializeRoutes(TransportNetwork& network) const;
    bool TryRoute(WorldPosition a, WorldPosition b, RoadClass roadClass,
        std::vector<WorldPosition>& output) const;
    bool TryRouteWindow(WorldPosition a, WorldPosition b, RoadClass roadClass,
        std::int64_t spacing, std::vector<WorldPosition>& output) const;
    void ClassifyRouteSurfaces(TransportLink& link) const;

    TerrainSource terrainSource_;
    SettlementSource settlements_;
    std::uint64_t worldSeed_;
    std::uint32_t version_;
    TransportParameters parameters_;
};
}
