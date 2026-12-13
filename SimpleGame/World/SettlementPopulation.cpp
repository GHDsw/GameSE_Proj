#include "SettlementPopulation.h"

#include <algorithm>
#include <initializer_list>

namespace wuxia
{
namespace
{
struct Member
{
    NpcId id;
    NpcRole role;
    bool affiliated;
};

void Enroll(AffinitySystem& affinity, const std::vector<Member>& members, NpcRole leaderRole)
{
    auto leader = std::find_if(members.begin(), members.end(), [leaderRole](const auto& member)
        { return member.role == leaderRole; });
    if (leader == members.end()) leader = std::find_if(members.begin(), members.end(), [](const auto& member)
        { return member.affiliated; });
    if (leader == members.end()) return;
    // Each settlement group uses its leader's stable NPC ID in a separate faction namespace.
    affinity.AddFaction(leader->id, leader->id);
    for (const auto& member : members)
        if (member.affiliated) affinity.JoinFaction(member.id, leader->id);
}
}

ResidentBlocks PopulateSettlements(const ModuleMap& map, const CityLayout& cities,
    const std::map<std::size_t, const CitySite*>& cityOwners, const CompoundLayout& compounds,
    const std::vector<GeographicSite>& sites, AffinitySystem& affinity)
{
    ResidentBlocks blocks;
    std::map<CityId, std::vector<Member>> towns;
    std::vector<std::vector<Member>> compoundMembers(sites.size());
    auto id = NpcId{1} << 63; // Procedural villages allocate from the low end.
    constexpr Point spots[]{{2,-3}, {-2,5}, {6,2}, {-6,-2}, {2,8}, {-2,-8}, {8,-2}, {-8,2}};
    const auto place = [&](std::size_t cell, const wchar_t* settlement, std::vector<Member>& members,
        std::initializer_list<NpcRole> roles, bool compound)
    {
        const auto center = map.Center(cell);
        const auto& module = map.Modules()[cell];
        std::size_t slot = 0;
        for (const auto role : roles)
            while (slot < std::size(spots))
            {
                const auto offset = spots[slot++];
                const Point position{center.x + offset.x, center.y + offset.y};
                const auto ground = map.Sample(position, 0.75);
                if (!ground || ground->module != cell || ground->ramp >= 0) continue;
                affinity.AddNpc(id);
                auto& block = blocks[{VillageRegionAt(module.x), VillageRegionAt(module.y)}];
                block.push_back({{id, role}, position, ground->elevation, 3, false, settlement});
                if (!members.empty())
                {
                    const auto previous = members.back().id;
                    affinity.SetRelationship(previous, id, 45);
                    affinity.SetRelationship(id, previous, 60);
                }
                members.push_back({id++, role, compound || role == NpcRole::CityGuard || role == NpcRole::Official});
                break;
            }
    };
    for (const auto& [cell, plot] : cities.plots)
    {
        const auto& city = *cityOwners.at(cell);
        auto& town = towns[city.id];
        const auto spawn = [&](std::initializer_list<NpcRole> roles) { place(cell, city.name, town, roles, false); };
        const auto variation = map.Modules()[cell].decorationSeed;
        switch (plot.use)
        {
        case CityUse::SouthGate: spawn({NpcRole::CityGuard, NpcRole::CityGuard}); break;
        case CityUse::Market: spawn({NpcRole::Merchant, NpcRole::Townsperson, NpcRole::Healer}); break;
        case CityUse::Administration: if (variation % 3 == 0) spawn({NpcRole::Official, NpcRole::CityGuard}); break;
        case CityUse::Shops: if (variation % 4 == 0) spawn({NpcRole::Merchant, NpcRole::Artisan}); break;
        case CityUse::Housing: if (variation % 8 == 0) spawn({NpcRole::Townsperson}); break;
        case CityUse::Street: if (variation % 6 == 0) spawn({NpcRole::Townsperson}); break;
        }
    }
    for (const auto& [city, members] : towns) Enroll(affinity, members, NpcRole::Official);

    std::vector<std::size_t> leaders;
    leaders.reserve(compounds.sites.size());
    for (const auto& site : compounds.sites) leaders.push_back(site.gate);
    for (const auto& [cell, plot] : compounds.plots)
        if (plot.use == CompoundUse::Hall) leaders[plot.site] = cell;
    for (const auto& [cell, plot] : compounds.plots)
    {
        const auto& site = sites[plot.site];
        const auto spawn = [&](std::initializer_list<NpcRole> roles)
        { place(cell, site.name, compoundMembers[plot.site], roles, true); };
        if (leaders[plot.site] == cell)
        {
            spawn({site.parentFaction ? NpcRole::Elder : NpcRole::Leader,
                plot.use == CompoundUse::Gate ? NpcRole::Gatekeeper : NpcRole::Disciple});
            continue;
        }
        switch (plot.use)
        {
        case CompoundUse::Gate: spawn({NpcRole::Gatekeeper, NpcRole::Gatekeeper}); break;
        case CompoundUse::Court: case CompoundUse::SideCourt: spawn({NpcRole::Disciple, NpcRole::Disciple}); break;
        case CompoundUse::Lodging: spawn({NpcRole::Disciple}); break;
        case CompoundUse::Annex: spawn({NpcRole::Elder}); break;
        case CompoundUse::Hall: break;
        }
    }
    std::map<std::string_view, std::vector<Member>> factions;
    for (std::size_t i = 0; i < sites.size(); ++i)
    {
        const auto& site = sites[i];
        auto& members = factions[site.parentFaction ? site.parentFaction : site.id];
        members.insert(members.end(), compoundMembers[i].begin(), compoundMembers[i].end());
    }
    for (const auto& [site, members] : factions) Enroll(affinity, members, NpcRole::Leader);
    return blocks;
}
}
