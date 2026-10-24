#include "CityBuildings.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace world
{
namespace
{
double Area(const CityRectangle& r)
{ return TransportCoordinateDelta(r.minimum.x, r.maximum.x) * TransportCoordinateDelta(r.minimum.z, r.maximum.z); }

bool Rich(DistrictType type)
{ return type == DistrictType::Corporate || type == DistrictType::ResidentialHigh; }
bool Poor(DistrictType type)
{ return type == DistrictType::ResidentialLow || type == DistrictType::Slum; }
bool Enterable(BuildingUse use)
{ return use == BuildingUse::Retail || use == BuildingUse::Clinic
    || use == BuildingUse::ContractOffice || use == BuildingUse::Club; }

BuildingUse DefaultUse(DistrictType type, std::uint64_t roll)
{
    switch (type)
    {
    case DistrictType::Corporate: return BuildingUse::OfficeTower;
    case DistrictType::Industrial: return roll % 2 ? BuildingUse::Factory : BuildingUse::Warehouse;
    case DistrictType::Logistics: return BuildingUse::Warehouse;
    case DistrictType::Government: return BuildingUse::Government;
    case DistrictType::ResidentialHigh: return roll % 4 ? BuildingUse::Apartment : BuildingUse::Retail;
    case DistrictType::ResidentialLow:
    case DistrictType::Slum: return roll % 4 ? BuildingUse::Tenement : BuildingUse::Workshop;
    case DistrictType::Entertainment: return roll % 3 ? BuildingUse::Club : BuildingUse::Retail;
    case DistrictType::Commercial: return BuildingUse::Retail;
    default: return roll % 3 ? BuildingUse::OfficeTower : BuildingUse::Apartment;
    }
}

bool Entrance(const CityLot& lot, const CityRectangle& footprint, WorldPosition& result)
{
    const auto x = lot.entrance.x, z = lot.entrance.z;
    if (x < footprint.minimum.x || x > footprint.maximum.x)
    {
        if (z < footprint.minimum.z || z > footprint.maximum.z) return false;
        result = { x < footprint.minimum.x ? footprint.minimum.x : footprint.maximum.x, z };
    }
    else if (z < footprint.minimum.z || z > footprint.maximum.z)
        result = { x, z < footprint.minimum.z ? footprint.minimum.z : footprint.maximum.z };
    else return false;
    return true;
}

void Populate(CityBuilding& b, const UrbanDistrict& district, const CityProfile& profile)
{
    const auto roll = Mix64(b.id);
    int maximum = 3;
    if (b.use == BuildingUse::Apartment || b.use == BuildingUse::Tenement) maximum = 12;
    if (b.use == BuildingUse::OfficeTower) maximum = 32;
    if (b.use == BuildingUse::Government) maximum = 8;
    if (b.use == BuildingUse::Factory || b.use == BuildingUse::Warehouse) maximum = 2;
    const double intensity = 0.25 + 0.40 * district.density + 0.35 * profile.verticality;
    b.floors = b.headquarters ? 40 : 1 + static_cast<int>(roll % maximum * intensity);
    b.floors = (std::min)(maximum, b.floors);
    if (b.headquarters) b.floors = 40; // All other building types are <= 32.
    const double floorArea = Area(b.footprint) * b.floors;
    b.residents = (b.use == BuildingUse::Apartment || b.use == BuildingUse::Tenement)
        ? (std::max)(1, static_cast<int>((std::min)(100000.0, floorArea / (district.wealth > 0.7f ? 45.0 : 22.0)))) : 0;
    b.workers = b.residents > 0 ? (std::max)(1, b.residents / 30)
        : (std::max)(1, static_cast<int>((std::min)(100000.0, floorArea / 35.0)));
    b.opensMinute = 8 * 60; b.closesMinute = 20 * 60;
    if (b.residents > 0 || b.use == BuildingUse::Clinic || b.use == BuildingUse::Warehouse)
    { b.opensMinute = 0; b.closesMinute = 1440; }
    if (b.use == BuildingUse::Club) { b.opensMinute = 18 * 60; b.closesMinute = 4 * 60; }
    b.enterable = Enterable(b.use);
    b.facadeVariant = static_cast<std::uint8_t>(roll % 3);
}
}

bool TryGenerateCityBuildings(CityLayout& layout, std::uint64_t seed)
{
    if (!std::isfinite(layout.anchor.profile.verticality)
        || layout.anchor.profile.verticality < 0.0f || layout.anchor.profile.verticality > 1.0f) return false;
    std::map<std::uint64_t, const UrbanDistrict*> districts;
    for (const auto& district : layout.districts)
        if (district.id == 0 || district.type > DistrictType::Government
            || !std::isfinite(district.density) || !std::isfinite(district.wealth)
            || district.density < 0.0f || district.density > 1.0f || district.wealth < 0.0f || district.wealth > 1.0f
            || !districts.emplace(district.id, &district).second) return false;
    layout.buildings.clear();
    std::set<std::uint64_t> lotIds;
    for (const auto& lot : layout.lots)
    {
        if (lot.publicSpace != 0) continue;
        if (lot.id == 0 || !lotIds.insert(lot.id).second || !districts.count(lot.district) || Area(lot.bounds) <= 0.0
            || TransportCoordinateDelta(lot.bounds.minimum.x, lot.bounds.maximum.x) < 12.0
            || TransportCoordinateDelta(lot.bounds.minimum.z, lot.bounds.maximum.z) < 12.0) return false;
        CityBuilding building;
        building.id = StableId(Mix64(seed ^ lot.id), SeedCategory::CityLayout, {}, 100, kCityLayoutGeneratorVersion);
        building.lot = lot.id; building.district = lot.district;
        building.use = DefaultUse(districts.at(lot.district)->type, Mix64(building.id));
        const int setback = districts.at(lot.district)->wealth >= 0.75f ? 3 : 2;
        if (!TryMove(lot.bounds.minimum, setback, setback, building.footprint.minimum)
            || !TryMove(lot.bounds.maximum, -setback, -setback, building.footprint.maximum)
            || !Entrance(lot, building.footprint, building.entrance)) return false;
        building.interiorSeed = StableId(Mix64(seed ^ building.id), SeedCategory::Interior,
            {}, 0, kCityLayoutGeneratorVersion);
        layout.buildings.push_back(building);
    }
    std::sort(layout.buildings.begin(), layout.buildings.end(),
        [](const CityBuilding& a, const CityBuilding& b) { return a.id < b.id; });
    std::set<std::uint64_t> reserved;
    // Corporate HQ stays on rich land. If none exists, leave it absent rather
    // than moving a corporate landmark into a poor district.
    if (layout.anchor.type >= SettlementType::City)
    {
        CityBuilding* best = nullptr;
        for (auto& b : layout.buildings)
            if (Rich(districts.at(b.district)->type)
                && (!best || (districts.at(b.district)->type == DistrictType::Corporate
                        && districts.at(best->district)->type != DistrictType::Corporate)
                    || (districts.at(b.district)->type == districts.at(best->district)->type
                        && Area(b.footprint) > Area(best->footprint)))) best = &b;
        if (best) { best->headquarters = true; best->use = BuildingUse::OfficeTower; reserved.insert(best->id); }
    }
    const auto reserve = [&](BuildingUse use, int count, int group)
    {
        for (auto& b : layout.buildings)
        {
            const auto type = districts.at(b.district)->type;
            if (count == 0) break;
            if (reserved.count(b.id) || (group == 1 && !Rich(type)) || (group == 2 && !Poor(type))) continue;
            b.use = use; reserved.insert(b.id); --count;
        }
    };
    // Functional buildings in both income bands; services/interiors come later.
    for (int group = 1; group <= 2; ++group)
    { reserve(BuildingUse::Clinic, 1, group); reserve(BuildingUse::Retail, 1, group); }
    const auto contains = [&](BuildingUse use)
    { return std::any_of(layout.buildings.begin(), layout.buildings.end(),
        [use](const CityBuilding& b) { return b.use == use; }); };
    if (!contains(BuildingUse::Clinic)) reserve(BuildingUse::Clinic, 1, 0);
    if (!contains(BuildingUse::Retail)) reserve(BuildingUse::Retail, 1, 0);
    reserve(BuildingUse::ContractOffice, 3, 0);
    for (auto& building : layout.buildings)
        Populate(building, *districts.at(building.district), layout.anchor.profile);
    return true;
}

std::vector<std::string> AuditCityBuildings(const CityLayout& layout)
{
    std::vector<std::string> issues;
    std::map<std::uint64_t, const CityLot*> lots;
    std::map<std::uint64_t, DistrictType> districts;
    for (const auto& lot : layout.lots) if (lot.publicSpace == 0) lots.emplace(lot.id, &lot);
    for (const auto& district : layout.districts) districts.emplace(district.id, district.type);
    std::set<std::uint64_t> ids, occupied;
    int headquarters = 0, tallest = 0, hqFloors = 0;
    for (const auto& b : layout.buildings)
    {
        const auto lot = lots.find(b.lot);
        if (b.id == 0 || !ids.insert(b.id).second || !occupied.insert(b.lot).second || lot == lots.end()
            || !districts.count(b.district) || b.district != lot->second->district)
        { issues.push_back("Invalid building identity, lot or district."); continue; }
        const auto& bounds = lot->second->bounds;
        const auto& f = b.footprint;
        if (f.minimum.x <= bounds.minimum.x || f.minimum.z <= bounds.minimum.z
            || f.maximum.x >= bounds.maximum.x || f.maximum.z >= bounds.maximum.z
            || f.minimum.x >= f.maximum.x || f.minimum.z >= f.maximum.z)
            issues.push_back("Building leaves its parcel or lacks setbacks.");
        WorldPosition entrance;
        if (!Entrance(*lot->second, f, entrance) || entrance.x != b.entrance.x || entrance.z != b.entrance.z)
            issues.push_back("Building door is not connected to its parcel entrance.");
        if (b.use > BuildingUse::Club || b.floors < 1 || b.floors > 40
            || b.residents < 0 || b.workers < 1 || b.opensMinute < 0 || b.opensMinute >= 1440
            || b.closesMinute < 0 || b.closesMinute > 1440 || b.opensMinute == b.closesMinute
            || b.facadeVariant > 2 || b.interiorSeed == 0 || b.enterable != Enterable(b.use))
            issues.push_back("Invalid building use, capacity, hours or appearance.");
        if (b.headquarters)
        {
            ++headquarters; hqFloors = b.floors;
            if (!Rich(districts.at(b.district)) || b.use != BuildingUse::OfficeTower)
                issues.push_back("Corporate headquarters must be an office on rich land.");
        }
        else tallest = (std::max)(tallest, b.floors);
    }
    if (occupied.size() != lots.size()) issues.push_back("Missing building on an allocated parcel.");
    if (headquarters > 1 || (headquarters == 1 && hqFloors <= tallest))
        issues.push_back("Headquarters is duplicated or not the tallest building.");
    int richLots = 0, poorLots = 0, contracts = 0;
    bool richClinic = false, poorClinic = false, richRetail = false, poorRetail = false;
    for (const auto& lot : layout.lots)
        if (lot.publicSpace == 0 && districts.count(lot.district))
        { richLots += Rich(districts.at(lot.district)); poorLots += Poor(districts.at(lot.district)); }
    for (const auto& b : layout.buildings)
        if (districts.count(b.district))
        {
            contracts += b.use == BuildingUse::ContractOffice;
            richClinic |= Rich(districts.at(b.district)) && b.use == BuildingUse::Clinic;
            poorClinic |= Poor(districts.at(b.district)) && b.use == BuildingUse::Clinic;
            richRetail |= Rich(districts.at(b.district)) && b.use == BuildingUse::Retail;
            poorRetail |= Poor(districts.at(b.district)) && b.use == BuildingUse::Retail;
        }
    const bool needsHq = layout.anchor.type >= SettlementType::City && richLots > 0;
    if (needsHq && headquarters != 1) issues.push_back("Missing headquarters on available rich land.");
    if (richLots >= (needsHq ? 3 : 2) && poorLots >= 2
        && lots.size() >= static_cast<std::size_t>(needsHq ? 8 : 7)
        && (contracts < 3 || !richClinic || !poorClinic || !richRetail || !poorRetail))
        issues.push_back("Missing feasible rich/poor services or three contract offices.");
    return issues;
}
}
