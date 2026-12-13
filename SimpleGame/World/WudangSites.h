#pragma once

#include "CompoundLayout.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace wuxia
{
enum class LocationBasis { HistoricalSite, Genre, Setting };
struct GeographicSite
{
    const wchar_t* name;
    double latitude, longitude;
    CompoundProfile profile;
    std::optional<CompoundRank> rank;
    const char* id = "";
    const wchar_t* location = L"";
    LocationBasis basis = LocationBasis::HistoricalSite;
    const char* parentFaction = nullptr;
};

inline constexpr std::array<std::size_t, 3> rankedPlotCounts{5, 9, 13};
inline constexpr std::array<const wchar_t*, 3> rankNames{L"지역 거점", L"권역 세력", L"강호 대세력"};
inline constexpr std::array<const wchar_t*, 3> basisNames{L"실재 유적 기준", L"무협 관례 기준", L"게임 설정"};

inline constexpr GeographicSite factionSites[]{
#define FACTION(id, name, lat, lon, style, rank, basis, location) \
    {name, lat, lon, {CompoundStyle::style, rankedPlotCounts[static_cast<std::size_t>(CompoundRank::rank)]}, \
        CompoundRank::rank, #id, location, LocationBasis::basis},
#include "FactionSites.inc"
#undef FACTION
};

inline const GeographicSite& FindFactionSite(std::string_view id)
{
    const auto found = std::find_if(std::begin(factionSites), std::end(factionSites),
        [&](const auto& site) { return id == site.id; });
    if (found == std::end(factionSites)) throw std::invalid_argument("unknown faction site");
    return *found;
}

// UNESCO property components 705-001, 705-020 and 705-033, in approach order.
inline const std::vector<GeographicSite> wudangSites{
    {L"현악문", 32 + 30.0 / 60 + 6.0 / 3600, 111 + 7.0 / 60 + 42.0 / 3600, {CompoundStyle::Wudang, 5}, {}},
    {L"자소궁", 32 + 25.0 / 60 + 36.0 / 3600, 111 + 1.0 / 60 + 22.0 / 3600, {CompoundStyle::Wudang, 6}, {}},
    {L"태화궁", 32 + 24.0 / 60 + 1.0 / 3600, 111 + 14.0 / 3600, {CompoundStyle::Wudang, 4}, {}}
};

// Representative sites on the continuous Central Plains route, in travel order.
inline const std::vector<GeographicSite> jianghuSites{
    FindFactionSite("wudang"), FindFactionSite("zhuge"), FindFactionSite("shaolin"), FindFactionSite("beggars"),
    FindFactionSite("nangong"), FindFactionSite("white_lotus"), FindFactionSite("yangtze")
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
        if (site.longitude < west || site.longitude >= east || site.latitude < south || site.latitude >= north)
            throw std::invalid_argument("faction coordinates outside this map");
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

inline std::vector<std::size_t> LocalFactionWaypoints(int width, int depth)
{
    const auto center = static_cast<std::size_t>(depth / 2) * width + width / 2;
    return {center - static_cast<std::size_t>((std::min)(6, depth / 2)) * width, center};
}
}
