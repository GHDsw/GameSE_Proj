#pragma once

#include "CityLayout.h"

namespace world
{
// Shared, deterministic rules; no rendering or runtime simulation state.
bool ValidCityDesignProfile(const CityProfile& profile);
bool WantsCityNeighborhood(DistrictType type, const CityAnchor& city);
float CityDistrictDensity(DistrictType type, const CityProfile& profile);
// Requested roles in placement order; terrain can reduce the realized set.
std::vector<UrbanCenterType> CityCenterRoles(const CityAnchor& city);
// Positive expansion speed, not a target area quota. Requires a valid profile.
double CityDistrictGrowthWeight(DistrictType type, const CityProfile& profile);
int CityBlockSpan(DistrictType type, const CityAnchor& city);
enum class CityBlockVariation : std::uint8_t { Uniform, Elongated, Mixed };
CityBlockVariation CityBlockVariationFor(DistrictType type, const CityProfile& profile);
int CityBuildingFloorLimit(BuildingUse use, SettlementType grade);
BuildingUse CityDefaultBuildingUse(DistrictType type, const CityProfile& profile, std::uint64_t roll);

enum class CitySampleKind : std::uint8_t { Representative, Corporate, Industrial, SmallTown };
CitySampleKind NextCitySample(CitySampleKind current);
// Select existing anchors only. No profile/grade mutation, no synthetic city IDs.
// The returned pointer is valid only while the supplied vector remains alive and unchanged.
const CityAnchor* SelectCitySample(const std::vector<CityAnchor>& cities, CitySampleKind kind);
}
