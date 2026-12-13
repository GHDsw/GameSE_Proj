#pragma once

#include "WudangSites.h"

namespace wuxia
{
enum class CityUse { Street, SouthGate, Market, Administration, Housing, Shops };
struct CityPlot
{
    CityUse use;
    unsigned streets = 0;
};
struct CityLayout
{
    std::size_t gate = 0, market = 0;
    std::map<std::size_t, CityPlot> plots;
};

enum class CityId {
#define CITY(id, name, lat, lon, width, depth) id,
#include "CitySites.inc"
#undef CITY
};
struct CitySite
{
    CityId id;
    const char* asset;
    const wchar_t* name;
    double latitude, longitude;
    int halfWidth, halfDepth;
};
inline constexpr CitySite citySites[]{
#define CITY(id, name, lat, lon, width, depth) {CityId::id, #id, name, lat, lon, width, depth},
#include "CitySites.inc"
#undef CITY
};
std::vector<GeographicSite> CityFactions(const CitySite& city);
inline bool HasJianghuEntrance(const CitySite& city)
{ return city.id == CityId::kaifeng || city.id == CityId::xiangyang || city.id == CityId::hefei; }
std::vector<std::size_t> CityWaypoints(const CitySite& city, int width, int depth);
std::size_t JianghuCityCell(const CitySite& city, int width, int depth);
std::vector<std::size_t> JianghuRoadWaypoints(int width, int depth);
const CompoundPlotPlan& GetCityPlotPlan(CityUse use);
CityLayout PlaceCity(const CitySite& site, ModuleMap& map, const CompoundLayout& compounds);
CityLayout PlaceCity(const CitySite& site, ModuleMap& map, const CompoundLayout& compounds,
    std::int64_t centerX, std::int64_t centerY);
}
