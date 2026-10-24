#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "Transport.h"

namespace world
{
constexpr std::uint32_t kCityLayoutGeneratorVersion = 3;

enum class UrbanCenterType : std::uint8_t
{
    Downtown, TransitHub, CorporateCenter, IndustrialCenter, CommercialCenter, OldTown
};

struct UrbanCell
{
    std::uint64_t id = 0;
    std::uint64_t district = 0;
    GridCoordinate coordinate; // City-local cell, not a world Chunk address.
    WorldPosition position;
    float growthScore = 0.0f;
    float flatness = 0.0f;
    float transportAccess = 0.0f;
    float hazard = 0.0f;
};

struct UrbanCenter
{
    std::uint64_t id = 0;
    UrbanCenterType type = UrbanCenterType::Downtown;
    WorldPosition position;
    GridCoordinate cell;
};

enum class DistrictType : std::uint8_t
{
    Downtown, Commercial, ResidentialHigh, ResidentialLow, Industrial,
    Corporate, Slum, Entertainment, Logistics, Government
};

struct UrbanDistrict
{
    std::uint64_t id = 0;
    DistrictType type = DistrictType::Downtown;
    GridCoordinate seedCell;
    std::uint64_t center = 0; // Optional parent center; neighborhoods have none.
    std::uint32_t cellCount = 0;
    float density = 0.0f;
    float wealth = 0.0f;
    float crime = 0.0f;
    float pollution = 0.0f;
    float pedestrianDemand = 0.0f;
    float vehicleDemand = 0.0f;
};

struct UrbanRoadNode
{
    std::uint64_t id = 0;
    WorldPosition position;
};

enum class UrbanRoadClass : std::uint8_t { Arterial, Collector, Local, Alley };

struct UrbanRoadEdge
{
    std::uint64_t id = 0;
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    UrbanRoadClass roadClass = UrbanRoadClass::Arterial;
    int lanes = 2;
    float speedLimitKph = 50.0f;
};

struct CityGateway
{
    std::uint64_t id = 0;
    std::uint64_t transportLink = 0;
    std::uint64_t roadNode = 0;
    WorldPosition position;
};

struct CityBlock
{
    std::uint64_t id = 0;
    std::uint64_t district = 0;
    // Counter-clockwise road-center polygon; last-to-first closure is implicit.
    // Each frontageRoads[i] connects boundaryNodes[i] to boundaryNodes[i+1].
    std::vector<std::uint64_t> boundaryNodes;
    std::vector<std::uint64_t> frontageRoads;
    double areaSquareMeters = 0.0;
    WorldPosition labelPosition;
};

struct CityLayout
{
    CityAnchor anchor;
    std::int64_t cellMeters = 256;
    std::vector<UrbanCell> cells;
    // Closed rings: implicit edge from last vertex to first. Holes have
    // opposite winding; no circular/convex approximation replaces the mask.
    std::vector<std::vector<WorldPosition>> boundary;
    std::vector<UrbanCenter> centers;
    std::vector<UrbanDistrict> districts;
    std::vector<UrbanRoadNode> roadNodes;
    std::vector<UrbanRoadEdge> roads;
    std::vector<CityGateway> gateways;
    std::vector<CityBlock> blocks;
    bool growthLimited = false;
};

struct CityLayoutParameters
{
    std::int64_t cellMeters = 256;
    int maximumRadiusCells = 32;
    int baseTargetCells = 80;
    int cellsPerGrade = 64;
    int minimumCenterSeparationCells = 2;
    float maximumSlope = 0.25f;
};

std::vector<std::string> AuditCityLayout(const CityLayout& layout);

class CityLayoutGenerator
{
public:
    using TerrainSource = std::function<TerrainSample(WorldPosition)>;
    explicit CityLayoutGenerator(const TerrainGenerator& terrain,
        std::uint64_t seed = kWorldSeed, CityLayoutParameters parameters = {})
        : CityLayoutGenerator([&terrain](WorldPosition p) { return terrain.Sample(p); },
            seed, parameters) {}
    explicit CityLayoutGenerator(TerrainSource terrain, std::uint64_t seed = kWorldSeed,
        CityLayoutParameters parameters = {})
        : terrain_(std::move(terrain)), seed_(seed), parameters_(parameters) {}

    // Pure data generation. Failure leaves the previous layout untouched.
    bool TryGenerate(const CityAnchor& city, const TransportNetwork& transport,
        CityLayout& output) const;

private:
    TerrainSource terrain_;
    std::uint64_t seed_;
    CityLayoutParameters parameters_;
};
}
