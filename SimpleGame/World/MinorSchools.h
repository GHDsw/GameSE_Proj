#pragma once

#include "CityLayout.h"
#include "VillageMap.h"

#include <string>

namespace wuxia
{
enum class SchoolElement { Wood, Fire, Earth, Metal, Water };
enum class SchoolRarity { Common, Uncommon, Rare, Legendary };
struct SchoolArt
{
    std::wstring name;
    SchoolElement element;
    Strike form;
    SchoolRarity rarity;
};
struct MinorSchool
{
    std::wstring name;
    SchoolArt art;
};
using MinorSchools = std::map<std::size_t, MinorSchool>;

MinorSchool GenerateMinorSchool(const ModuleInstance& tile, std::uint64_t seed);
MinorSchools PlaceCitySchools(const ModuleMap& map, const CityLayout& cities,
    const std::map<std::size_t, const CitySite*>& owners, std::uint64_t seed);
void AddVillageSchool(MinorSchools& schools, const ModuleMap& map, const Village& village, std::uint64_t seed);
std::wstring DescribeSchoolArt(const SchoolArt& art);
int SchoolArtDamage(SchoolRarity rarity);
}
