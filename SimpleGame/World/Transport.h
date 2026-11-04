#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "CityPlacement.h"
#include "TransportBackbone.h"

namespace world
{
// v15 connects city plans to a globally connected, lazily routed backbone.
constexpr std::uint32_t kTransportGeneratorVersion = 16;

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
    // Endpoint IDs may refer to a settlement or a logical transport junction.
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
    std::vector<TransportJunction> junctions;
    bool globalBackbone = false;
    GridCoordinate backboneCell;
    // Only the macro region owning this city must emit its city-to-hub link.
    std::optional<std::uint64_t> backboneRepresentative;
    // Only meaningful for a generated macro region with owned settlements.
    bool gatewaySearchExhausted = false;
};

// Optional diagnostic data; it does not influence generated world content.
struct TransportGenerationStats
{
    double cityLookupMilliseconds = 0.0;
    double topologyMilliseconds = 0.0;
    double gatewayMilliseconds = 0.0;
    double routeMilliseconds = 0.0;
    double planningMilliseconds = 0.0;
    std::size_t cityRegionQueries = 0;
    std::size_t routeCacheHits = 0;
    std::size_t routeComputations = 0;
    std::size_t planningCacheHits = 0;
};

// The returned anchor belongs to the supplied vector. Higher settlement grade
// and population take priority; stable IDs resolve equal ranks.
const CityAnchor* SelectRegionalRepresentative(const std::vector<CityAnchor>& cities);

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
    int planningRegionMacroRegions = 32;
    int parentPlanningRegionSide = 4;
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
          version_(version), parameters_(parameters),
          cacheMacroRoutes_(true) {}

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

    // Runtime/world API: connected backbone plus owned city-plan links.
    // Stable shared IDs allow consumers to deduplicate across macro regions.
    bool TryGenerateMacroRegion(GridCoordinate coordinate,
        TransportNetwork& output,
        TransportGenerationStats* stats = nullptr) const;
    // Explicit alias for the world API, including corridors in empty regions.
    bool TryGenerateConnectedMacroRegion(GridCoordinate coordinate,
        TransportNetwork& output,
        TransportGenerationStats* stats = nullptr) const;
    // Intermediate regional planning only; not a globally connected world.
    // Kept for isolated topology tests and diagnostics, never the runtime.
    bool TryGenerateRegionalPlan(GridCoordinate coordinate,
        TransportNetwork& output,
        TransportGenerationStats* stats = nullptr) const;
    bool TryBuildNetwork(std::vector<CityAnchor> settlements,
        TransportNetwork& output) const;

private:
    bool TryGenerateRegionalImpl(GridCoordinate coordinate,
        TransportNetwork& output, TransportGenerationStats* stats,
        bool includeParentPlans, std::optional<CityAnchor>* ownedRepresentative) const;
    using PlanKey = std::tuple<int, std::int64_t, std::int64_t>;
    struct CachedPlan
    {
        std::shared_ptr<const TransportNetwork> network;
        std::list<PlanKey>::iterator recent;
    };
    static constexpr std::size_t kMaximumCachedPlans = 32;
    struct CachedRoute
    {
        TransportLink link;
        std::list<std::uint64_t>::iterator recent;
    };
    static constexpr std::size_t kMaximumCachedRoutes = 128;

    bool TryBuildTopology(std::vector<CityAnchor> settlements,
        TransportNetwork& output) const;
    bool TryMaterializeRoutes(TransportNetwork& network,
        bool useCache, TransportGenerationStats* stats = nullptr) const;
    // 0: child topology, 1: parent topology, 2: child representative only.
    bool TryLoadRegionalPlan(GridCoordinate coordinate,
        const SettlementSource& queryCities,
        std::shared_ptr<const TransportNetwork>& output,
        TransportGenerationStats* stats, int level = 0) const;
    bool TryRoute(WorldPosition a, WorldPosition b, RoadClass roadClass,
        std::vector<WorldPosition>& output, int depth = 0) const;
    bool TryRouteWindow(WorldPosition a, WorldPosition b, RoadClass roadClass,
        std::int64_t spacing, std::vector<WorldPosition>& output) const;
    void ClassifyRouteSurfaces(TransportLink& link) const;

    TerrainSource terrainSource_;
    SettlementSource settlements_;
    std::uint64_t worldSeed_;
    std::uint32_t version_;
    TransportParameters parameters_;
    // Only the immutable TerrainGenerator + CityGenerator constructor enables
    // this bounded cache. Custom data sources may change between calls.
    bool cacheMacroRoutes_ = false;
    mutable std::mutex routeCacheMutex_;
    mutable std::list<std::uint64_t> recentRoutes_;
    mutable std::map<std::uint64_t, CachedRoute> cachedRoutes_;
    mutable std::mutex planCacheMutex_;
    mutable std::list<PlanKey> recentPlans_;
    mutable std::map<PlanKey, CachedPlan> cachedPlans_;
};
}
