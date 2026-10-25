#pragma once

#include <cstdint>

namespace world
{
// Presentation only: changing this mode never regenerates city data.
enum class CityViewMode : std::uint8_t { Buildings, Parcels, DistrictsAndRoads };

constexpr CityViewMode NextCityViewMode(CityViewMode mode)
{
    switch (mode)
    {
    case CityViewMode::Buildings: return CityViewMode::Parcels;
    case CityViewMode::Parcels: return CityViewMode::DistrictsAndRoads;
    default: return CityViewMode::Buildings;
    }
}

struct CityViewLayers
{
    bool parcels;
    bool publicSpaces;
    bool buildings;
};

constexpr CityViewLayers LayersForCityView(CityViewMode mode)
{
    switch (mode)
    {
    case CityViewMode::Parcels: return { true, true, false };
    case CityViewMode::DistrictsAndRoads: return { false, false, false };
    default: return { false, true, true };
    }
}
}
