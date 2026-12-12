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

inline constexpr const wchar_t* kaifengName = L"개봉 도시";
std::vector<GeographicSite> KaifengFactions();
std::vector<std::size_t> KaifengWaypoints(int width, int depth);
const CompoundPlotPlan& GetCityPlotPlan(CityUse use);
CityLayout PlaceKaifeng(ModuleMap& map, const CompoundLayout& compounds);
std::vector<std::size_t> ShaolinKaifengRoad(const std::vector<std::size_t>& mainRoute, int width, int depth);
}
