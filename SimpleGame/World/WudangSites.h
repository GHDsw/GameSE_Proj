#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace wuxia
{
struct WudangSite
{
    const wchar_t* name;
    double latitude, longitude;
};

// UNESCO property components 705-001, 705-020 and 705-033, in approach order.
inline constexpr std::array<WudangSite, 3> wudangSites{{
    {L"현악문", 32 + 30.0 / 60 + 6.0 / 3600, 111 + 7.0 / 60 + 42.0 / 3600},
    {L"자소궁", 32 + 25.0 / 60 + 36.0 / 3600, 111 + 1.0 / 60 + 22.0 / 3600},
    {L"태화궁", 32 + 24.0 / 60 + 1.0 / 3600, 111 + 14.0 / 3600}
}};

inline std::vector<std::size_t> WudangSiteCells(int width, int depth)
{
    // WudangElevation.json bake bounds, with map Y increasing northward.
    constexpr double west = 110.96798198105185, east = 111.16401801894816;
    constexpr double south = 32.371894211795926, north = 32.53810578820407;
    std::vector<std::size_t> cells;
    for (const auto& site : wudangSites)
    {
        const auto x = static_cast<std::size_t>((site.longitude - west) / (east - west) * width);
        const auto y = static_cast<std::size_t>((site.latitude - south) / (north - south) * depth);
        cells.push_back(y * width + x);
    }
    return cells;
}
}
