#pragma once

#include "CityLayout.h"

namespace world
{
// Internal stage on an unpublished layout. Buildings are not created here.
bool TryGenerateCityLots(CityLayout& layout, std::uint64_t seed);
std::vector<std::string> AuditCityLots(const CityLayout& layout);
}
