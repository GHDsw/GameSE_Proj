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
constexpr std::size_t kMaximumCityCenters = 6;
constexpr float kIndustrialCenterThreshold = 0.45f;
constexpr float kCommercialWealthThreshold = 0.45f;
constexpr float kCommercialDensityThreshold = 0.55f;
constexpr float kCorporateCenterThreshold = 0.65f;
constexpr float kOldTownCrimeThreshold = 0.5f;
constexpr float kOldTownControlCeiling = 0.55f;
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

std::vector<UrbanCenterType> CityCenterRoles(const CityAnchor& city)
{
    if (city.type > SettlementType::MegaCity || !ValidCityDesignProfile(city.profile)) return {};
    const auto& p = city.profile;
    const std::size_t budget = (std::min)(kMaximumCityCenters, std::size_t{ 1 } + static_cast<std::size_t>(city.type));
    std::vector<UrbanCenterType> result = { UrbanCenterType::Downtown };
    // A metropolitan headquarters must have a corporate district candidate.
    // Reserve it before optional centers compete for suitable land.
    if (city.type >= SettlementType::City) result.push_back(UrbanCenterType::CorporateCenter);
    const bool production = p.primaryIndustry == IndustryType::Extraction
        || p.primaryIndustry == IndustryType::Manufacturing || p.primaryIndustry == IndustryType::Military;
    const bool services = p.primaryIndustry == IndustryType::Services
        || p.primaryIndustry == IndustryType::Medical || p.primaryIndustry == IndustryType::Electronics;
    struct Candidate { UrbanCenterType type; double priority; };
    std::vector<Candidate> candidates;
    if (city.type >= SettlementType::Town || p.primaryIndustry == IndustryType::Logistics)
        candidates.push_back({ UrbanCenterType::TransitHub, 1.0 + p.industrialization + 0.5 * p.density
            + (p.primaryIndustry == IndustryType::Logistics ? 0.5 : 0.0) });
    if (city.type == SettlementType::Town && p.corporateControl >= kCorporateCenterThreshold)
        candidates.push_back({ UrbanCenterType::CorporateCenter, 3.0 * p.corporateControl + p.wealth });
    if (p.industrialization >= kIndustrialCenterThreshold || production)
        candidates.push_back({ UrbanCenterType::IndustrialCenter,
            3.0 * p.industrialization + p.pollution + (production ? 1.5 : 0.0) });
    if (p.wealth >= kCommercialWealthThreshold || p.density >= kCommercialDensityThreshold || services)
        candidates.push_back({ UrbanCenterType::CommercialCenter,
            1.0 + p.wealth + 0.5 * p.density + (services ? 0.5 : 0.0) });
    if (city.type >= SettlementType::Town
        && (p.crime >= kOldTownCrimeThreshold || p.corporateControl < kOldTownControlCeiling))
        candidates.push_back({ UrbanCenterType::OldTown, 1.0 + p.crime + 0.5 * (1.0 - p.corporateControl) });
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b)
    { return a.priority != b.priority ? a.priority > b.priority : a.type < b.type; });
    for (const auto& candidate : candidates)
    {
        if (result.size() >= budget) break;
        result.push_back(candidate.type);
    }
    return result;
}

double CityDistrictGrowthWeight(DistrictType type, const CityProfile& p)
{
    switch (type)
    {
    case DistrictType::Corporate: return 0.65 + 1.35 * p.corporateControl;
    case DistrictType::Industrial: return 0.5 + 1.5 * p.industrialization;
    case DistrictType::Logistics: return 0.7 + 0.8 * p.industrialization;
    case DistrictType::ResidentialHigh: return 0.6 + p.wealth;
    case DistrictType::ResidentialLow: return 1.65 - 0.65 * p.wealth;
    case DistrictType::Slum: return 0.65 + p.crime + 0.35 * p.pollution;
    case DistrictType::Commercial: return 0.85 + 0.65 * p.wealth;
    case DistrictType::Government: return 0.8 + 0.5 * p.corporateControl;
    case DistrictType::Entertainment: return 0.7 + 0.4 * p.crime + 0.2 * p.wealth;
    default: return 1.0 + 0.4 * p.density;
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

CityBlockVariation CityBlockVariationFor(DistrictType type, const CityProfile& profile)
{
    if (type == DistrictType::Corporate || type == DistrictType::Government) return CityBlockVariation::Uniform;
    if (type == DistrictType::Industrial || type == DistrictType::Logistics) return CityBlockVariation::Elongated;
    return profile.roadRegularity >= kRegularGridThreshold ? CityBlockVariation::Uniform : CityBlockVariation::Mixed;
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
