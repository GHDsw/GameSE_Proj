#pragma once

#include "CityLayout.h"
#include "VillageMap.h"

namespace wuxia
{
using ResidentBlocks = std::map<std::pair<std::int64_t, std::int64_t>, std::vector<Resident>>;

ResidentBlocks PopulateSettlements(const ModuleMap& map, const CityLayout& cities,
    const std::map<std::size_t, const CitySite*>& cityOwners, const CompoundLayout& compounds,
    const std::vector<GeographicSite>& sites, AffinitySystem& affinity);
}
