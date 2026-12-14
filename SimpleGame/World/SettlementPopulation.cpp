#include "SettlementPopulation.h"

#include <algorithm>
#include <cmath>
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

template<class Goal, class Passable>
std::vector<std::size_t> FindRoute(const ModuleMap& map, std::size_t start, unsigned directionBias,
    Goal goal, Passable passable)
{
    std::map<std::size_t, std::size_t> parent{{start, start}};
    std::vector<std::size_t> queue{start};
    for (std::size_t i = 0; i < queue.size(); ++i)
    {
        const auto cell = queue[i];
        if (cell != start && goal(cell))
        {
            std::vector<std::size_t> route;
            for (auto next = cell; next != start; next = parent.at(next)) route.push_back(next);
            std::reverse(route.begin(), route.end());
            return route;
        }
        for (unsigned turn = 0; turn < directionX.size(); ++turn)
        {
            const auto direction = static_cast<int>((turn + directionBias) % directionX.size());
            const auto next = map.Neighbor(cell, direction);
            if (!next || parent.count(*next) || map.Seam(cell, direction) == SeamKind::Closed
                || !passable(cell, direction, *next)) continue;
            parent.emplace(*next, cell);
            queue.push_back(*next);
        }
    }
    return {};
}

ResidentRoute PlanRoutine(const ModuleMap& map, const CityLayout& cities,
    const std::map<std::size_t, const CitySite*>& cityOwners, const CompoundLayout& compounds,
    const Resident& resident, std::size_t home)
{
    const auto role = resident.npc.role;
    if (role != NpcRole::CityGuard && role != NpcRole::Townsperson && role != NpcRole::Disciple) return {};
    const auto& origin = map.Modules()[home];
    const auto directionBias = static_cast<unsigned>(resident.npc.id % directionX.size());
    const auto withinRange = [&](std::size_t cell)
    {
        const auto& module = map.Modules()[cell];
        return std::abs(VillageRegionAt(module.x) - VillageRegionAt(origin.x)) <= residentRouteBlockReach
            && std::abs(VillageRegionAt(module.y) - VillageRegionAt(origin.y)) <= residentRouteBlockReach;
    };
    std::vector<std::size_t> route;
    if (role == NpcRole::Disciple)
    {
        const auto& originPlot = compounds.plots.at(home);
        const auto canUsePath = [&](std::size_t cell, int direction, std::size_t next)
        {
            const auto plot = compounds.plots.find(next);
            return withinRange(next) && plot != compounds.plots.end() && plot->second.site == originPlot.site
                && (compounds.plots.at(cell).links & Port(direction));
        };
        const auto hall = [&](std::size_t cell)
        {
            const auto use = compounds.plots.at(cell).use;
            return use == CompoundUse::Hall || use == CompoundUse::Annex;
        };
        const auto court = [&](std::size_t cell) { return IsCompoundCourt(compounds.plots.at(cell).use); };
        if (court(home)) route = FindRoute(map, home, directionBias, hall, canUsePath);
        else
        {
            route = FindRoute(map, home, directionBias, court, canUsePath);
            if (!hall(home) && !route.empty())
            {
                const auto onward = FindRoute(map, route.back(), directionBias, hall, canUsePath);
                route.insert(route.end(), onward.begin(), onward.end());
            }
        }
    }
    else
    {
        const auto* city = cityOwners.at(home);
        const auto distance = [&](std::size_t cell)
        {
            const auto& module = map.Modules()[cell];
            return std::abs(module.x - origin.x) + std::abs(module.y - origin.y);
        };
        const auto canUseStreet = [&](std::size_t, int, std::size_t next)
        {
            const auto owner = cityOwners.find(next);
            return withinRange(next) && owner != cityOwners.end() && owner->second == city
                && (role != NpcRole::CityGuard || distance(next) <= 2);
        };
        if (role == NpcRole::CityGuard)
        {
            const auto nearGate = [&](std::size_t cell) { return distance(cell) == 2; };
            route = FindRoute(map, home, directionBias, nearGate, canUseStreet);
        }
        else
        {
            const auto market = [&](std::size_t cell) { return cities.plots.at(cell).use == CityUse::Market; };
            if (!market(home)) route = FindRoute(map, home, directionBias, market, canUseStreet);
            if (route.empty())
            {
                const auto alley = [&](std::size_t cell)
                {
                    const auto use = cities.plots.at(cell).use;
                    return distance(cell) >= 2 && (use == CityUse::Shops || use == CityUse::Housing);
                };
                route = FindRoute(map, home, directionBias, alley, canUseStreet);
            }
        }
    }

    ResidentRoute result;
    result.wait = static_cast<double>(resident.npc.id % 19) * 0.09;
    if (!route.empty())
    {
        result.waypoints = {resident.position, map.Center(home)};
        for (const auto cell : route) result.waypoints.push_back(map.Center(cell));
    }
    else if (role == NpcRole::CityGuard)
    {
        const auto center = map.Center(home);
        const double side = directionBias % 2 ? -6 : 6;
        result.waypoints = {resident.position, center, {center.x + side, center.y}};
    }
    return result;
}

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
                Resident resident{{id, role}, position, ground->elevation, 3, false, settlement};
                resident.route = PlanRoutine(map, cities, cityOwners, compounds, resident, cell);
                block.push_back(std::move(resident));
                if (!members.empty())
                {
                    const auto previous = members.back().id;
                    affinity.SetRelationship(previous, id, 45);
                    affinity.SetRelationship(id, previous, 60);
                }
                members.push_back({id++, role, compound || role == NpcRole::CityGuard
                    || role == NpcRole::Guard || role == NpcRole::Official});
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
        case CityUse::Administration: if (variation % 3 == 0) spawn({NpcRole::Official, NpcRole::Guard}); break;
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

void AdvanceResident(const ModuleMap& map, Resident& resident, double seconds)
{
    auto& route = resident.route;
    resident.walking = false;
    if (resident.health <= 0 || route.waypoints.empty() || seconds <= 0) return;
    if (route.wait > 0)
    {
        route.wait = (std::max)(0.0, route.wait - seconds);
        return;
    }
    const auto target = route.waypoints[route.target];
    const Point delta{target.x - resident.position.x, target.y - resident.position.y};
    const auto distance = std::hypot(delta.x, delta.y);
    if (distance < 0.001)
    {
        if (route.target == 0 || route.target + 1 == route.waypoints.size())
        {
            route.returning = route.target != 0;
            route.wait = 1.0 + static_cast<double>(resident.npc.id % 7) * 0.23;
        }
        if (route.returning) --route.target;
        else ++route.target;
        return;
    }
    const double speed = resident.npc.role == NpcRole::CityGuard ? 2.6 : 3.1;
    const auto step = (std::min)(distance, speed * seconds) / distance;
    const auto position = map.Move(resident.position, {delta.x * step, delta.y * step});
    if (const auto ground = map.Sample(position))
    {
        const Point movement{position.x - resident.position.x, position.y - resident.position.y};
        if (std::hypot(movement.x, movement.y) > 0.001)
        {
            resident.facing = movement;
            resident.walking = true;
        }
        resident.position = position;
        resident.elevation = ground->elevation;
    }
}
}
