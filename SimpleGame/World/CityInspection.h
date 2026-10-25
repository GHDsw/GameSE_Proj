#pragma once

#include "CityLayout.h"

namespace world
{
enum class CityInspectionKind : std::uint8_t { Headquarters, ContractOffice, Clinic, Retail, Park, Plaza };

struct CityInspectionTarget
{
    std::uint64_t id = 0;
    std::uint64_t district = 0;
    CityInspectionKind kind = CityInspectionKind::Headquarters;
    WorldPosition position; // Actual road access, not a point inside the building.
    WorldPosition entrance;
};

// Read-only, deterministic itinerary. Retail is sampled once per district.
std::vector<CityInspectionTarget> CityInspectionTargets(const CityLayout& layout);
// current >= count means no selection yet. An empty itinerary returns 0.
std::size_t NextCityInspectionIndex(std::size_t count, std::size_t current, bool reverse);
}
