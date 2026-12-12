#pragma once

#include "CompoundLayout.h"

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace wuxia
{
struct GeographicSite
{
    const wchar_t* name;
    double latitude, longitude;
    CompoundProfile profile;
    std::optional<CompoundRank> rank;
};

inline constexpr std::array<int, 3> rankedPlotCounts{5, 9, 13};
inline constexpr std::array<const wchar_t*, 3> rankNames{L"지역 거점", L"권역 세력", L"강호 대세력"};

inline GeographicSite RankedSite(const wchar_t* name, double latitude, double longitude,
    CompoundStyle style, CompoundRank rank)
{
    return {name, latitude, longitude, {style, static_cast<std::size_t>(rankedPlotCounts[static_cast<std::size_t>(rank)])}, rank};
}

// UNESCO property components 705-001, 705-020 and 705-033, in approach order.
inline const std::vector<GeographicSite> wudangSites{
    {L"현악문", 32 + 30.0 / 60 + 6.0 / 3600, 111 + 7.0 / 60 + 42.0 / 3600, {CompoundStyle::Wudang, 5}, {}},
    {L"자소궁", 32 + 25.0 / 60 + 36.0 / 3600, 111 + 1.0 / 60 + 22.0 / 3600, {CompoundStyle::Wudang, 6}, {}},
    {L"태화궁", 32 + 24.0 / 60 + 1.0 / 3600, 111 + 14.0 / 3600, {CompoundStyle::Wudang, 4}, {}}
};

// Ordered along the journey through the regional map.
inline const std::vector<GeographicSite> jianghuSites{
    RankedSite(L"무당파", wudangSites[0].latitude, wudangSites[0].longitude, CompoundStyle::Wudang, CompoundRank::Major),
    RankedSite(L"양양 악씨 세가", 32.04, 112.14, CompoundStyle::Manor, CompoundRank::Regional),
    RankedSite(L"소림파", 34 + 30.0 / 60 + 26.06 / 3600, 112 + 56.0 / 60 + 7.85 / 3600, CompoundStyle::Shaolin, CompoundRank::Major),
    RankedSite(L"개봉 개방 분타", 34.80, 114.31, CompoundStyle::Guild, CompoundRank::Branch),
    RankedSite(L"봉양 철씨 세가", 32.88, 117.53, CompoundStyle::Manor, CompoundRank::Branch),
    RankedSite(L"휘주 허씨 세가", 29 + 54.0 / 60 + 16.0 / 3600, 117 + 59.0 / 60 + 15.0 / 3600, CompoundStyle::Huizhou, CompoundRank::Regional),
    RankedSite(L"동정 수운문", 29.37, 113.13, CompoundStyle::River, CompoundRank::Regional)
};

inline std::vector<CompoundProfile> CompoundProfiles(const std::vector<GeographicSite>& sites)
{
    std::vector<CompoundProfile> profiles;
    profiles.reserve(sites.size());
    for (const auto& site : sites) profiles.push_back(site.profile);
    return profiles;
}

inline std::vector<std::size_t> SiteCells(const std::vector<GeographicSite>& sites, int width, int depth,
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

}
