#pragma once

#include "ModuleMap.h"

#include <array>
#include <cstddef>
#include <vector>

namespace wuxia
{
struct GeographicSite
{
    const wchar_t* name;
    double latitude, longitude;
};

// UNESCO property components 705-001, 705-020 and 705-033, in approach order.
inline constexpr std::array<GeographicSite, 3> wudangSites{{
    {L"현악문", 32 + 30.0 / 60 + 6.0 / 3600, 111 + 7.0 / 60 + 42.0 / 3600},
    {L"자소궁", 32 + 25.0 / 60 + 36.0 / 3600, 111 + 1.0 / 60 + 22.0 / 3600},
    {L"태화궁", 32 + 24.0 / 60 + 1.0 / 3600, 111 + 14.0 / 3600}
}};

inline constexpr std::array<GeographicSite, 3> jianghuSites{{
    {L"무당파", wudangSites[0].latitude, wudangSites[0].longitude},
    {L"소림파", 34 + 30.0 / 60 + 26.06 / 3600, 112 + 56.0 / 60 + 7.85 / 3600},
    {L"휘주 허씨 세가", 29 + 54.0 / 60 + 16.0 / 3600, 117 + 59.0 / 60 + 15.0 / 3600}
}};

inline std::vector<std::size_t> SiteCells(const std::array<GeographicSite, 3>& sites, int width, int depth,
    double west, double east, double south, double north)
{
    std::vector<std::size_t> cells;
    for (const auto& site : sites)
    {
        const auto x = static_cast<std::size_t>((site.longitude - west) / (east - west) * width);
        const auto y = static_cast<std::size_t>((site.latitude - south) / (north - south) * depth);
        cells.push_back(y * width + x);
    }
    return cells;
}

inline std::vector<std::size_t> WudangSiteCells(int width, int depth)
{
    return SiteCells(wudangSites, width, depth, 110.96798198105185, 111.16401801894816,
        32.371894211795926, 32.53810578820407);
}

inline std::vector<std::size_t> JianghuSiteCells(int width, int depth)
{
    return SiteCells(jianghuSites, width, depth, 110.5, 118.5, 29.25, 35.25);
}

enum class CompoundStyle { Wudang, Shaolin, Huizhou };
struct CompoundBuilding
{
    Rect footprint;
    double wallHeight;
    double roofHeight;
};
struct CompoundPlan
{
    CompoundStyle style;
    const wchar_t* description;
    std::vector<Rect> paving;
    // Local metres from the site cell center. South faces the incoming road.
    std::vector<CompoundBuilding> buildings;
};

inline const std::array<CompoundPlan, 3> jianghuCompounds{{
    {CompoundStyle::Wudang, L"산문 · 꺾인 참배마당 · 본전",
        {{-13,-4,5,3}, {-9,-1,4,12}, {-3,-12,3,-3}},
        {{{-7,-12,-3.5,-8},3,1.2}, {{3.5,-12,6,-8},2.5,1},
         {{-13,6,-4,13},5.0,2.3}, {{6,4,11,10},3.6,1.4}, {{-13,-10,-9,-5},2.7,1.2}}},
    {CompoundStyle::Shaolin, L"산문 · 대연무장 · 중심 전각",
        {{-13,-11,13,11}},
        {{{-7,-13,-3.5,-10},3.4,1.4}, {{3.5,-13,7,-10},3.4,1.4},
         {{-13,8,-3.5,14},5.0,2.0}, {{3.5,8,13,14},4.6,1.9},
         {{-13,-7,-10,-3.5},3.0,1.1}, {{10,-7,13,-3.5},3.0,1.1}}},
    {CompoundStyle::Huizhou, L"세가 정문 · 골목 · 사당과 주거 안뜰",
        {{-3,-13,3,13}, {-13,-2,13,2}, {3,-7,11,1}, {-12,1,-3,6}},
        {{{-7,-13,-3.5,-9},3.6,1.5}, {{3.5,-13,7,-9},3.6,1.5},
         {{-12,6,-3.5,13},5.6,1.8}, {{3.5,8,10,13},3.9,1.25},
         {{11,3.5,14,13},3.6,1.1}, {{-13,-12,-8,-3.5},3.7,1.2},
         {{10,-9,14,-3.5},3.2,1.1}}}
}};

inline const std::array<CompoundPlan, 3> wudangCompounds{{
    {CompoundStyle::Wudang, L"산기슭 진입마당과 산문",
        {{-10,-12,10,4}},
        {{{-8,-9,-3.5,-5},4,1.6}, {{3.5,-9,8,-5},4,1.6},
         {{-12,5,-5,10},2.8,1.3}, {{6,4,11,9},2.8,1.3}}},
    {CompoundStyle::Wudang, L"참배마당과 비대칭 전각군",
        {{-12,-6,6,3}, {-5,-2,5,13}},
        {{{-13,4,-3.5,13},5.2,2.0}, {{5,6,12,12},3.8,1.5},
         {{-12,-13,-6,-8},2.8,1.2}, {{5,-10,10,-5},3.1,1.4}}},
    {CompoundStyle::Wudang, L"정상부 좁은 마당과 주전",
        {{-5,-9,5,12}, {-10,-3,10,3}},
        {{{4,4,12,13},5.5,2.3}, {{-10,5,-4,11},3.3,1.4},
         {{-8,-10,-3.5,-6},2.7,1.2}}}
}};

inline int CompoundEntrance(const ModuleMap& map, const std::vector<std::size_t>& route, std::size_t cell)
{
    for (std::size_t i = 0; i < route.size(); ++i)
    {
        if (route[i] != cell) continue;
        if (i == 0 && route.size() == 1) break;
        const auto adjacent = route[i > 0 ? i - 1 : 1];
        for (int d = North; d <= West; ++d)
            if (map.Neighbor(cell, d) == adjacent) return d;
        break;
    }
    return South;
}

inline void PlaceCompound(ModuleMap& map, std::size_t cell, const CompoundPlan& plan, int entrance)
{
    const auto turns = (entrance - South + 4) % 4;
    std::vector<Rect> footprints;
    footprints.reserve(plan.buildings.size());
    for (const auto& building : plan.buildings)
        footprints.push_back(ModuleMap::Rotate(building.footprint, turns));
    map.SetCompoundFootprints(cell, std::move(footprints));
}
}
