#include "CityInspection.h"

#include <algorithm>
#include <map>
#include <tuple>

namespace world
{
std::vector<CityInspectionTarget> CityInspectionTargets(const CityLayout& layout)
{
    std::vector<CityInspectionTarget> result;
    std::map<std::uint64_t, const CityLot*> lots;
    for (const auto& lot : layout.lots) lots.emplace(lot.id, &lot);
    std::map<std::uint64_t, CityInspectionTarget> retail;
    for (const auto& building : layout.buildings)
    {
        const auto lot = lots.find(building.lot);
        if (lot == lots.end() || lot->second->publicSpace != 0
            || lot->second->district != building.district) continue;
        CityInspectionKind kind;
        if (building.headquarters) kind = CityInspectionKind::Headquarters;
        else if (building.use == BuildingUse::ContractOffice) kind = CityInspectionKind::ContractOffice;
        else if (building.use == BuildingUse::Clinic) kind = CityInspectionKind::Clinic;
        else if (building.use == BuildingUse::Retail) kind = CityInspectionKind::Retail;
        else continue;
        CityInspectionTarget target = { building.id, building.district, kind,
            lot->second->roadAccess, building.entrance };
        if (kind != CityInspectionKind::Retail) result.push_back(target);
        else
        {
            const auto found = retail.find(building.district);
            if (found == retail.end() || target.id < found->second.id) retail[building.district] = target;
        }
    }
    for (const auto& entry : retail) result.push_back(entry.second);
    for (const auto& space : layout.publicSpaces)
        result.push_back({ space.id, space.district,
            space.type == PublicSpaceType::Park ? CityInspectionKind::Park : CityInspectionKind::Plaza,
            space.roadAccess, space.entrance });
    std::sort(result.begin(), result.end(), [](const CityInspectionTarget& a, const CityInspectionTarget& b)
    { return std::tie(a.kind, a.district, a.id) < std::tie(b.kind, b.district, b.id); });
    return result;
}

std::size_t NextCityInspectionIndex(std::size_t count, std::size_t current, bool reverse)
{
    if (count == 0) return 0;
    if (current >= count) return reverse ? count - 1 : 0;
    if (reverse) return current == 0 ? count - 1 : current - 1;
    return current == count - 1 ? 0 : current + 1;
}
}
