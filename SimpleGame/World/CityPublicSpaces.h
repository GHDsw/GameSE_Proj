#pragma once

#include "CityLayout.h"

namespace world
{
// Reentrant reservation stage: resets prior parcel reservations, then replans.
bool TryGenerateCityPublicSpaces(CityLayout& layout, std::uint64_t seed);
std::vector<std::string> AuditCityPublicSpaces(const CityLayout& layout);
}
