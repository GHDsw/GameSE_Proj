#include "CityDesignRules.h"

#include <algorithm>
#include <cmath>

namespace world
{
namespace
{
constexpr float kWealthySmallSettlement = 0.6f;
constexpr float kSlumCrimeThreshold = 0.55f;
constexpr float kSlumPollutionThreshold = 0.6f;
constexpr float kSlumWealthCeiling = 0.45f;
constexpr float kLowDensityThreshold = 0.3f;
constexpr float kRegularGridThreshold = 0.75f;
constexpr float kCorporateGridThreshold = 0.65f;
constexpr int kMaximumBlockSpan = 3;
}

bool ValidCityDesignProfile(const CityProfile& profile)
{
    for (const float value : { profile.density, profile.wealth, profile.corporateControl,
        profile.crime, profile.pollution, profile.industrialization, profile.verticality, profile.roadRegularity })
        if (!std::isfinite(value) || value < 0.0f || value > 1.0f) return false;
    return profile.primaryIndustry <= IndustryType::Services;
}

bool WantsCityNeighborhood(DistrictType type, const CityAnchor& city)
{
    switch (type)
    {
    case DistrictType::ResidentialLow: return true;
    case DistrictType::ResidentialHigh: return city.type >= SettlementType::Town
        || city.profile.wealth >= kWealthySmallSettlement;
    case DistrictType::Government: return city.type >= SettlementType::Town;
    case DistrictType::Slum: return city.type >= SettlementType::Town
        && (city.profile.crime >= kSlumCrimeThreshold
            || (city.profile.pollution >= kSlumPollutionThreshold && city.profile.wealth < kSlumWealthCeiling));
    default: return false;
    }
}

float CityDistrictDensity(DistrictType type, const CityProfile& profile)
{
    const float density = std::clamp(profile.density, 0.0f, 1.0f);
    switch (type)
    {
    case DistrictType::Corporate: return 0.55f + 0.45f * density;
    case DistrictType::ResidentialHigh: return 0.20f + 0.45f * density;
    case DistrictType::ResidentialLow: return 0.35f + 0.55f * density;
    case DistrictType::Slum: return 0.55f + 0.40f * density;
    case DistrictType::Industrial:
    case DistrictType::Logistics: return 0.15f + 0.35f * density;
    default: return 0.30f + 0.65f * density;
    }
}

int CityBlockSpan(DistrictType type, const CityAnchor& city)
{
    if (type == DistrictType::Industrial || type == DistrictType::Logistics) return kMaximumBlockSpan;
    if (type == DistrictType::Slum) return 1;
    int span = type == DistrictType::Corporate || type == DistrictType::ResidentialHigh
        || type == DistrictType::Government ? 2 : 1;
    // Coarser low-density/small-settlement parcels, not a miniature metropolis.
    if (city.type <= SettlementType::Town || city.profile.density < kLowDensityThreshold) ++span;
    // Highly regular corporate/government blocks have more generous spacing.
    if (city.profile.roadRegularity >= kRegularGridThreshold && city.profile.corporateControl >= kCorporateGridThreshold
        && (type == DistrictType::Corporate || type == DistrictType::Government)) ++span;
    return (std::min)(kMaximumBlockSpan, span);
}

int CityBuildingFloorLimit(BuildingUse use, SettlementType grade)
{
    int maximum = 3;
    if (use == BuildingUse::Apartment || use == BuildingUse::Tenement) maximum = 12;
    if (use == BuildingUse::OfficeTower) maximum = 32;
    if (use == BuildingUse::Government) maximum = 8;
    if (use == BuildingUse::Factory || use == BuildingUse::Warehouse) maximum = 2;
    const int gradeLimit = grade <= SettlementType::Village ? 2 : (grade == SettlementType::Town ? 6 : 32);
    return (std::min)(maximum, gradeLimit);
}

BuildingUse CityDefaultBuildingUse(DistrictType type, const CityProfile& profile, std::uint64_t roll)
{
    const int percentile = static_cast<int>(roll % 100);
    switch (type)
    {
    case DistrictType::Corporate: return BuildingUse::OfficeTower;
    case DistrictType::Industrial: return percentile < 35.0f + 50.0f * profile.industrialization
        ? BuildingUse::Factory : BuildingUse::Warehouse;
    case DistrictType::Logistics: return BuildingUse::Warehouse;
    case DistrictType::Government: return BuildingUse::Government;
    case DistrictType::ResidentialHigh: return percentile < 75 ? BuildingUse::Apartment : BuildingUse::Retail;
    case DistrictType::ResidentialLow:
    case DistrictType::Slum: return percentile < 75 ? BuildingUse::Tenement : BuildingUse::Workshop;
    case DistrictType::Entertainment: return percentile < 65 ? BuildingUse::Club : BuildingUse::Retail;
    case DistrictType::Commercial: return percentile < 10.0f + 35.0f * profile.corporateControl
        ? BuildingUse::OfficeTower : BuildingUse::Retail;
    default: return percentile < 25.0f + 60.0f * profile.corporateControl
        ? BuildingUse::OfficeTower : BuildingUse::Apartment;
    }
}

CitySampleKind NextCitySample(CitySampleKind current)
{
    if (current == CitySampleKind::Corporate) return CitySampleKind::Industrial;
    if (current == CitySampleKind::Industrial) return CitySampleKind::SmallTown;
    return CitySampleKind::Corporate;
}

const CityAnchor* SelectCitySample(const std::vector<CityAnchor>& cities, CitySampleKind kind)
{
    if (kind > CitySampleKind::SmallTown) return nullptr;
    if (kind == CitySampleKind::Representative) return SelectRegionalRepresentative(cities);
    const CityAnchor* best = nullptr;
    double bestScore = 0.0;
    for (const auto& city : cities)
    {
        const auto& p = city.profile;
        if (city.id == 0 || city.type > SettlementType::MegaCity || !ValidCityDesignProfile(p)) continue;
        if (kind == CitySampleKind::SmallTown)
        {
            if (city.type < SettlementType::Village || city.type > SettlementType::Town) continue;
        }
        else if (city.type < SettlementType::City) continue;
        const double score = kind == CitySampleKind::Corporate
            ? 3.0 * p.corporateControl + 2.0 * p.wealth + p.density + p.verticality
            : (kind == CitySampleKind::Industrial
                ? 3.0 * p.industrialization + 2.0 * p.pollution + p.crime + (1.0 - p.wealth)
                : 2.0 * (1.0 - p.density) + (1.0 - p.verticality));
        if (!best || score > bestScore || (score == bestScore && city.id < best->id))
        { best = &city; bestScore = score; }
    }
    return best;
}
}
