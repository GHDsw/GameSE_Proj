#include "CityLayout.h"

#include <algorithm>
#include <cstdlib>

namespace wuxia
{
namespace
{
std::size_t CityCell(int width, int depth, int x, int y)
{ return static_cast<std::size_t>(depth / 2 + y) * width + (width / 2 + x); }

const std::array<CompoundPlotPlan, 6> plans{{
    {L"시가지 도로", {}, {}},
    {L"도시 남문", {{-15,-15,15,15}},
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

std::vector<GeographicSite> CityFactions(const CitySite& city)
{
    if (!HasJianghuEntrance(city)) return {};
    auto beggars = FindFactionSite("beggars");
    if (city.id == CityId::xiangyang)
    {
        beggars.id = "beggars_xiangyang";
        beggars.parentFaction = "beggars";
        beggars.name = L"개방 양양 분타";
        beggars.latitude = city.latitude;
        beggars.longitude = city.longitude;
        beggars.location = L"양양 한수 상점가 · 게임 설정";
        return {beggars};
    }
    if (city.id == CityId::hefei)
    {
        auto manor = FindFactionSite("nangong");
        manor.id = "nangong_hefei";
        manor.parentFaction = "nangong";
        manor.name = L"남궁세가 합비 별원";
        manor.latitude = city.latitude;
        manor.longitude = city.longitude;
        manor.location = L"합비 구도심 · 게임 설정";
        manor.profile.plotCount = rankedPlotCounts[0];
        manor.rank = CompoundRank::Branch;
        return {manor};
    }
    beggars.name = L"개방 개봉 분타";
    auto hao = FindFactionSite("hao");
    hao.id = "hao_kaifeng";
    hao.parentFaction = "hao";
    hao.name = L"하오문 개봉 연락소";
    hao.latitude = beggars.latitude;
    hao.longitude = beggars.longitude;
    hao.location = L"개봉 상점가 · 게임 설정";
    return {beggars, hao};
}

std::vector<std::size_t> CityWaypoints(const CitySite& city, int width, int depth)
{
    const auto at = [&](int x, int y) { return CityCell(width, depth, x, y); };
    auto points = std::vector<std::size_t>{at(0, -city.halfDepth - 4), at(0, -city.halfDepth), at(0, 0)};
    if (city.id == CityId::kaifeng) { points.push_back(at(-5, 2)); points.push_back(at(5, 3)); }
    else if (city.id == CityId::xiangyang) points.push_back(at(5, 2));
    else if (city.id == CityId::hefei) points.push_back(at(-4, 2));
    return points;
}

std::size_t JianghuCityCell(const CitySite& city, int width, int depth)
{
    return SiteCells({GeographicSite{city.name, city.latitude, city.longitude, {}, {}}},
        width, depth, 110.5, 118.5, 29.25, 35.25).front();
}

std::vector<std::size_t> JianghuRoadWaypoints(int width, int depth)
{
    auto anchors = JianghuSiteCells(width, depth);
    // The city centers at Xiangyang and Hefei are separate from their nearby clan estates.
    anchors.insert(anchors.begin() + 5, JianghuCityCell(citySites[2], width, depth));
    anchors.insert(anchors.begin() + 2, JianghuCityCell(citySites[1], width, depth));
    return anchors;
}

const CompoundPlotPlan& GetCityPlotPlan(CityUse use)
{ return plans[static_cast<std::size_t>(use)]; }

CityLayout PlaceCity(const CitySite& site, ModuleMap& map, const CompoundLayout& compounds)
{
    const auto& settings = map.Settings();
    return PlaceCity(site, map, compounds, settings.width / 2, settings.depth / 2);
}

CityLayout PlaceCity(const CitySite& site, ModuleMap& map, const CompoundLayout& compounds,
    std::int64_t centerX, std::int64_t centerY)
{
    CityLayout city{map.IndexAt(centerX, centerY - site.halfDepth).value(), map.IndexAt(centerX, centerY).value(), {}};
    if (compounds.plots.count(city.market))
    {
        int nearest = site.halfWidth + site.halfDepth + 1;
        for (int y = -site.halfDepth; y <= site.halfDepth; ++y)
            for (int x = -site.halfWidth; x <= site.halfWidth; ++x)
            {
                const int distance = std::abs(x) + std::abs(y);
                const auto tile = map.IndexAt(centerX + x, centerY + y);
                if (distance >= nearest || !tile || *tile == city.gate || compounds.plots.count(*tile)) continue;
                nearest = distance;
                city.market = *tile;
            }
    }
    const auto avenueX = [&](int x)
    {
        return x == 0 || std::abs(x) == (site.id == CityId::xiangyang ? 4 : 3);
    };
    const auto avenueY = [&](int y)
    {
        if (site.id == CityId::xiangyang) return y == 0 || y == 2;
        return y == 0 || y == -3 || y == (site.id == CityId::hefei ? 3 : 4);
    };
    for (int y = -site.halfDepth; y <= site.halfDepth; ++y)
        for (int x = -site.halfWidth; x <= site.halfWidth; ++x)
        {
            const auto index = map.IndexAt(centerX + x, centerY + y);
            if (!index || compounds.plots.count(*index)) continue;
            const auto cell = *index;
            const bool street = avenueX(x) || avenueY(y);
            auto use = CityUse::Housing;
            if (cell == city.gate) use = CityUse::SouthGate;
            else if (cell == city.market) use = CityUse::Market;
            else if (street) use = CityUse::Street;
            else if ((site.id == CityId::xiangyang && x < 0 && y < 0) || (site.id != CityId::xiangyang && x > 0 && y >= 4))
                use = CityUse::Administration;
            else if ((site.id == CityId::xiangyang && y > 0) || std::abs(y) <= 2 || std::abs(x) <= 2)
                use = CityUse::Shops;

            const auto terrain = map.Modules()[cell].terrain;
            const bool edge = std::abs(x) >= site.halfWidth - 1 || std::abs(y) >= site.halfDepth - 1;
            if (edge && (use == CityUse::Housing || use == CityUse::Shops)
                && (terrain == TerrainKind::Cliff || terrain == TerrainKind::Gorge)) continue;
            city.plots.emplace(cell, CityPlot{use});
            std::vector<Rect> footprints;
            const auto turns = use == CityUse::Housing || use == CityUse::Shops
                ? static_cast<unsigned>((x + 2 * y + 32) % 4) : 0u;
            for (const auto& building : GetCityPlotPlan(use).buildings)
                footprints.push_back(ModuleMap::Rotate(building.footprint, turns));
            map.SetCompoundFootprints(cell, std::move(footprints));
        }
    for (auto& [cell, plot] : city.plots)
    {
        const auto& module = map.Modules()[cell];
        const auto x = static_cast<int>(module.x - centerX);
        const auto y = static_cast<int>(module.y - centerY);
        for (int d = North; d <= West; ++d)
        {
            const auto next = map.Neighbor(cell, d);
            const bool arterial = directionX[d] == 0 ? avenueX(x) : avenueY(y);
            if (arterial && next && city.plots.count(*next) && map.Seam(cell, d) != SeamKind::Closed)
                plot.streets |= Port(d);
        }
    }
    return city;
}

}
