#pragma once

#include "CityLayout.h"
#include "MacroTerrain.h"
#include <filesystem>

namespace wuxia
{
enum class CityRoadKind { Land, Ferry };
struct CityRoad
{
    CityId first, second;
    int landKilometres;
    CityRoadKind kind;
};
inline constexpr CityRoad cityRoads[]{
#define CITY_ROAD(a, b, km, kind) {CityId::a, CityId::b, km, CityRoadKind::kind},
#include "CityRoads.inc"
#undef CITY_ROAD
};

inline const CitySite& GetCity(CityId id) { return citySites[static_cast<std::size_t>(id)]; }
inline CityId OtherCity(const CityRoad& road, CityId city) { return city == road.first ? road.second : road.first; }
std::vector<std::size_t> CityConnections(CityId city);
std::vector<std::size_t> RoadWaypoints(int width, int depth);
MacroTerrain LoadRoadTerrain(const std::filesystem::path& asset, std::size_t road);
}
