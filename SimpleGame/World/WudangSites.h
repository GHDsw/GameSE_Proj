#pragma once

#include "CompoundLayout.h"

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

inline constexpr std::array<CompoundProfile, 3> jianghuCompounds{{
    {CompoundStyle::Wudang, 6}, {CompoundStyle::Shaolin, 7}, {CompoundStyle::Huizhou, 7}
}};

inline constexpr std::array<CompoundProfile, 3> wudangCompounds{{
    {CompoundStyle::Wudang, 5}, {CompoundStyle::Wudang, 6}, {CompoundStyle::Wudang, 4}
}};
}
