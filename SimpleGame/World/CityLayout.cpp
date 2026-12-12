#include "CityLayout.h"

#include <algorithm>
#include <cstdlib>

namespace wuxia
{
namespace
{
constexpr int cityHalfWidth = 7, cityHalfDepth = 6;
std::size_t CityCell(int width, int depth, int x, int y)
{ return static_cast<std::size_t>(depth / 2 + y) * width + (width / 2 + x); }

const std::array<CompoundPlotPlan, 6> plans{{
    {L"시가지 도로", {}, {}},
    {L"개봉 남문", {{-15,-15,15,15}},
        {{{-15,-11,-3.5,-4},6.8,2.3}, {{3.5,-11,15,-4},6.8,2.3}}},
    {L"중앙 시장", {{-15,-15,15,15}},
        {{{-11,4,-7,8},1.9,0.7}, {{7,4,11,8},1.9,0.7},
         {{-11,-9,-7,-5},1.9,0.7}, {{7,-9,11,-5},1.9,0.7}}},
    {L"관아 구역", {{-14,-13,14,13}},
        {{{-14,4,-4,14},6,2.1}, {{4,4,14,14},5.6,2.0},
         {{-14,-13,-6,-5},3.4,1.3}, {{6,-13,14,-5},3.4,1.3}}},
    {L"주거 골목", {{-11,-11,11,11}},
        {{{-13,5,-4,13},3.6,1.2}, {{5,5,13,13},3.4,1.1},
         {{-12,-13,-5,-5},3,1.1}, {{5,-12,12,-5},3.2,1.2}}},
    {L"상점 거리", {{-13,-13,13,13}},
        {{{-13,4,-4,12},3.7,1.2}, {{4,4,13,12},3.3,1.2},
         {{-12,-12,-5,-4},3.2,1.0}, {{5,-12,12,-4},3.1,1.0}}}
}};
}

std::vector<GeographicSite> KaifengFactions()
{
    auto beggars = FindFactionSite("beggars");
    beggars.name = L"개방 개봉 분타";
    auto hao = FindFactionSite("hao");
    hao.id = "hao_kaifeng";
    hao.name = L"하오문 개봉 연락소";
    hao.latitude = beggars.latitude;
    hao.longitude = beggars.longitude;
    hao.location = L"개봉 상점가 · 게임 설정";
    return {beggars, hao};
}

std::vector<std::size_t> KaifengWaypoints(int width, int depth)
{
    return {CityCell(width, depth, 0, -10), CityCell(width, depth, 0, -cityHalfDepth),
        CityCell(width, depth, 0, 0), CityCell(width, depth, -5, 2), CityCell(width, depth, 5, 3)};
}

const CompoundPlotPlan& GetCityPlotPlan(CityUse use)
{ return plans[static_cast<std::size_t>(use)]; }

CityLayout PlaceKaifeng(ModuleMap& map, const CompoundLayout& compounds)
{
    const auto& settings = map.Settings();
    const auto points = KaifengWaypoints(settings.width, settings.depth);
    CityLayout city{points[1], points[2], {}};
    for (int y = -cityHalfDepth; y <= cityHalfDepth; ++y)
        for (int x = -cityHalfWidth; x <= cityHalfWidth; ++x)
        {
            const auto cell = CityCell(settings.width, settings.depth, x, y);
            if (compounds.plots.count(cell)) continue;
            const bool street = x == 0 || y == 0 || std::abs(x) == 3 || y == -3 || y == 4;
            auto use = CityUse::Housing;
            if (cell == city.gate) use = CityUse::SouthGate;
            else if (cell == city.market) use = CityUse::Market;
            else if (street) use = CityUse::Street;
            else if (x > 0 && y >= 4) use = CityUse::Administration;
            else if (std::abs(y) <= 2 || std::abs(x) <= 2) use = CityUse::Shops;

            auto& plot = city.plots.emplace(cell, CityPlot{use}).first->second;
            for (int d = North; d <= West; ++d)
            {
                const auto nx = x + directionX[d], ny = y + directionY[d];
                if (std::abs(nx) > cityHalfWidth || std::abs(ny) > cityHalfDepth
                    || map.Seam(cell, d) == SeamKind::Closed) continue;
                const bool arterial = nx == x ? (x == 0 || std::abs(x) == 3) : (y == 0 || y == -3 || y == 4);
                if (arterial && !compounds.plots.count(*map.Neighbor(cell, d))) plot.streets |= Port(d);
            }
            std::vector<Rect> footprints;
            const auto turns = use == CityUse::Housing || use == CityUse::Shops
                ? static_cast<unsigned>((x + 2 * y + 32) % 4) : 0u;
            for (const auto& building : GetCityPlotPlan(use).buildings)
                footprints.push_back(ModuleMap::Rotate(building.footprint, turns));
            map.SetCompoundFootprints(cell, std::move(footprints));
        }
    return city;
}

std::vector<std::size_t> ShaolinKaifengRoad(const std::vector<std::size_t>& mainRoute, int width, int depth)
{
    const auto anchors = SiteCells({FindFactionSite("shaolin"), FindFactionSite("beggars")},
        width, depth, 110.5, 118.5, 29.25, 35.25);
    const auto from = std::find(mainRoute.begin(), mainRoute.end(), anchors.front());
    const auto to = std::find(from, mainRoute.end(), anchors.back());
    if (to == mainRoute.end()) return {};
    return {from, to + 1};
}
}
