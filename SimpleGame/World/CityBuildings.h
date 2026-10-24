#pragma once

#include "CityLayout.h"

namespace world
{
bool TryGenerateCityBuildings(CityLayout& layout, std::uint64_t seed);
std::vector<std::string> AuditCityBuildings(const CityLayout& layout);
}
