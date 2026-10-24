#pragma once

#include "CityLayout.h"

namespace world
{
// Internal pure-data stage. The caller owns the not-yet-published layout.
bool TryGenerateCityStreets(CityLayout& layout, std::uint64_t seed);
std::vector<std::string> AuditCityBlocks(const CityLayout& layout);
}
