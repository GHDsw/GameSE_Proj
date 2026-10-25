#pragma once

#include "CityLayout.h"

namespace world
{
struct CityContractCoverage
{
    std::size_t offices = 0, districts = 0, eligibleDistricts = 0;
};
// Conservative spread feasibility: never treat HQ, clinics or existing retail
// as replaceable. This is placement metadata, not implemented quest services.
CityContractCoverage AnalyzeCityContracts(const CityLayout& layout);
bool TryGenerateCityBuildings(CityLayout& layout, std::uint64_t seed);
std::vector<std::string> AuditCityBuildings(const CityLayout& layout);
}
