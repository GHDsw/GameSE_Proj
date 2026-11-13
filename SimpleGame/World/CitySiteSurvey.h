#pragma once

#include <atomic>
#include <array>
#include <functional>
#include <optional>
#include <vector>
#include "Environment.h"

namespace world
{
constexpr int kCityPlotMeters = 32;
constexpr int kCitySurveyWidth = 64;
constexpr float kCityRoadWidth = 8;
constexpr int kCityLotCellMeters = 8;

using TerrainSampler = std::function<bool(WorldPosition, EnvironmentSample&)>;

struct CityBuildingLot
{
    WorldPosition minimum, maximum; // Half-open bounds in world coordinates.
    int frontageMeters = 0;
};

enum class CityConnectionKind { Road, Ramp, Bridge, Blocked, Unavailable };
struct CityRouteSegment
{
    WorldPosition from, to;
    CityConnectionKind kind;
    // Only the bridge deck has fixed elevations. Its approaches follow the ground plus lift.
    float startLift = 0, endLift = 0;
    bool bridgeApproach = false;
};
struct CityConnection
{
    std::size_t fromSite = 0, toSite = 0;
    WorldPosition from, to;
    CityConnectionKind kind = CityConnectionKind::Unavailable;
    WorldPosition bridgeFrom, bridgeTo;
    float bridgeSpan = 0, deckStartHeight = 0, deckEndHeight = 0;
    std::vector<WorldPosition> waypoints;
    std::vector<CityRouteSegment> segments;
    std::optional<float> groundRouteCost, bridgeRouteCost;
};

struct CitySite
{
    WorldPosition center;
    std::vector<WorldPosition> plots;
    std::vector<WorldPosition> entrances;
    std::vector<CityConnection> internalRoads;
    std::vector<CityBuildingLot> lots;
    std::size_t roadReservedArea = 0, lotArea = 0;
};

struct CityRoadStrip
{
    std::array<WorldPosition, 4> corners;
    std::array<float, 2> heights;
    CityConnectionKind kind;
};
std::vector<CityRoadStrip> BuildCityRoadStrips(const CityConnection& connection);

enum class CitySurveyStatus { Ready, TerrainUnavailable, Canceled };
struct CitySiteSurvey
{
    CitySurveyStatus status = CitySurveyStatus::TerrainUnavailable;
    std::vector<CitySite> sites;
    std::vector<CityConnection> connections;
};

CityConnection AssessCityConnection(WorldPosition from, WorldPosition to, const TerrainSampler& sampleAt);
CitySiteSurvey SurveyCitySites(WorldPosition center, const TerrainSampler& sampleAt, const std::atomic_bool& cancel);
}
