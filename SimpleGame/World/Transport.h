#pragma once

#include <cstdint>
#include <vector>

#include "CityPlacement.h"

namespace world
{
// Transport selection changed from camera-centered to macro-owned in v2.
constexpr std::uint32_t kTransportGeneratorVersion = 2;

enum class RoadClass : std::uint8_t
{
    LocalRoad,
    Highway,
    Interstate,
    CorporateExpressway
};

struct TransportLink
{
    std::uint64_t id = 0;
    std::uint64_t settlementA = 0;
    std::uint64_t settlementB = 0;
    RoadClass roadClass = RoadClass::LocalRoad;
    bool hasFreightRail = false;
    std::vector<WorldPosition> route;
    std::vector<GridCoordinate> crossedChunks;
};

struct TransportNetwork
{
    std::vector<CityAnchor> settlements;
    std::vector<TransportLink> links;
};

struct TransportParameters
{
    std::int64_t routeCellMeters = 4096;
    int routeMarginCells = 8;
    int maximumRouteSideCells = 160;
    float slopePenalty = 14.0f;
    float waterPenalty = 18.0f;
    float mountainPenalty = 4.0f;
    float economicLinkMaximumDistanceMeters = 115000.0f;
    float economicLinkMinimumValue = 1.25f;
};

class TransportGenerator
{
public:
    TransportGenerator(const TerrainGenerator& terrain,
        const CityGenerator& cities, std::uint64_t worldSeed = kWorldSeed,
        std::uint32_t version = kTransportGeneratorVersion,
        TransportParameters parameters = {})
        : terrain_(terrain), cities_(cities), worldSeed_(worldSeed),
          version_(version), parameters_(parameters) {}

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
    bool TryRoute(WorldPosition a, WorldPosition b,
        std::vector<WorldPosition>& output) const;
    void CollectCrossedChunks(const std::vector<WorldPosition>& route,
        std::vector<GridCoordinate>& output) const;

    const TerrainGenerator& terrain_;
    const CityGenerator& cities_;
    std::uint64_t worldSeed_;
    std::uint32_t version_;
    TransportParameters parameters_;
};
}
