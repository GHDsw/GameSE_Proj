#include "MinorSchools.h"

#include <array>

namespace wuxia
{
namespace
{
std::uint64_t Draw(std::uint64_t& state)
{
    auto value = (state += 0x9e3779b97f4a7c15ULL);
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
    return value ^ (value >> 31);
}

constexpr const wchar_t* elements[]{L"목", L"화", L"토", L"금", L"수"};
constexpr const wchar_t* forms[]{L"참", L"관", L"타"};
constexpr const wchar_t* rarities[]{L"일반", L"고급", L"희귀", L"전설"};
}

MinorSchool GenerateMinorSchool(const ModuleInstance& tile, std::uint64_t seed)
{
    auto state = tile.decorationSeed ^ seed;
    constexpr const wchar_t* names[]{L"청연", L"백류", L"현석", L"적송", L"서운", L"월하", L"명천", L"비학"};
    constexpr const wchar_t* styles[]{L"낙엽", L"염운", L"석벽", L"철영", L"청류"};
    constexpr const wchar_t* endings[]{L"참법", L"관식", L"타법"};
    const auto name = Draw(state) % std::size(names);
    const auto element = Draw(state) % std::size(elements);
    const auto form = Draw(state) % std::size(forms);
    const auto roll = Draw(state) % 100;
    const auto rarity = roll < 55 ? SchoolRarity::Common : roll < 85 ? SchoolRarity::Uncommon
        : roll < 97 ? SchoolRarity::Rare : SchoolRarity::Legendary;
    const std::wstring school = std::wstring(names[name]) + L"문";
    return {school, {std::wstring(names[name]) + styles[element] + endings[form],
        static_cast<SchoolElement>(element), static_cast<Strike>(form), rarity}};
}

MinorSchools PlaceCitySchools(const ModuleMap& map, const CityLayout& cities,
    const std::map<std::size_t, const CitySite*>& owners, std::uint64_t seed)
{
    std::map<CityId, std::pair<int, std::size_t>> selected;
    for (const auto& [cell, plot] : cities.plots)
    {
        if (plot.use != CityUse::Housing && plot.use != CityUse::Shops) continue;
        const auto& city = *owners.at(cell);
        const auto& module = map.Modules()[cell];
        const auto count = static_cast<int>(module.decorationSeed % 18);
        const int score = count + (plot.use == CityUse::Housing ? 0 : 8);
        const auto [candidate, added] = selected.try_emplace(city.id, score, cell);
        if (!added && score < candidate->second.first) candidate->second = {score, cell};
    }
    MinorSchools schools;
    for (const auto& [id, candidate] : selected)
        schools.emplace(candidate.second, GenerateMinorSchool(map.Modules()[candidate.second], seed));
    return schools;
}

void AddVillageSchool(MinorSchools& schools, const ModuleMap& map, const Village& village, std::uint64_t seed)
{
    const auto& center = map.Modules()[village.center];
    auto state = center.decorationSeed ^ seed;
    if (village.plots.size() < 2 || Draw(state) % 3 != 0) return;
    const auto tile = village.plots[1 + Draw(state) % (village.plots.size() - 1)];
    schools.try_emplace(tile, GenerateMinorSchool(map.Modules()[tile], seed));
}

std::wstring DescribeSchoolArt(const SchoolArt& art)
{
    return std::wstring(elements[static_cast<std::size_t>(art.element)]) + L"속성  ·  "
        + forms[static_cast<std::size_t>(art.form)] + L"  ·  " + rarities[static_cast<std::size_t>(art.rarity)];
}

int SchoolArtDamage(SchoolRarity rarity)
{
    constexpr int damage[]{2, 2, 3, 4};
    return damage[static_cast<std::size_t>(rarity)];
}
}
