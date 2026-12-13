#include "../SimpleGame/World/BanditEncounters.h"
#include "../SimpleGame/World/CityLayout.h"
#include "../SimpleGame/World/ContinuousWorld.h"
#include "../SimpleGame/World/MinorSchools.h"
#include "../SimpleGame/World/SettlementPopulation.h"
#include "../SimpleGame/World/VillageMap.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace wuxia;
using Cell = ContinuousWorld::Cell;
void Check(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
Cell Neighbor(Cell cell, int d) { return {cell.first + directionX[d], cell.second + directionY[d]}; }

void CheckBanditEncounters(const ContinuousWorld& world, const std::vector<Cell>& roads)
{
    constexpr auto seed = 20261116;
    BanditEncounters encounters("SimpleGame/Assets/WaterwayCells.bin");
    auto map = ModuleMap::Stream(seed, [&](auto x, auto y) -> std::optional<TerrainPlacement>
    {
        if (Cell{x, y} == BanditEncounters::ferryDeck) return TerrainPlacement{};
        return world.TerrainAt(x, y);
    });
    const auto regionAt = [](Cell cell) { return Cell{VillageRegionAt(cell.first), VillageRegionAt(cell.second)}; };
    const auto prepare = [&](Cell region)
    {
        map.PrepareExpansionBlock(region.first * villageRegionSize, region.second * villageRegionSize, villageRegionSize);
        encounters.Prepare(world, map, {}, seed, region);
    };
    std::set<Cell> tested;
    int roadBands = 0, mountainCamps = 0, riverCamps = 0;
    const auto deckRegion = regionAt(BanditEncounters::ferryDeck);
    for (const auto road : roads)
    {
        const auto region = regionAt(road);
        if (region == deckRegion || !tested.insert(region).second) continue;
        prepare(region);
        const auto& encounter = encounters.All().at(region);
        if (!encounter) continue;
        const auto& tile = map.Modules()[encounter->tile];
        for (const auto& bandit : encounter->bandits)
        {
            const auto ground = map.Sample(bandit.position);
            Check(ground && ground->module == encounter->tile, "bandit placed inside an obstacle or off its tile");
        }
        if (encounter->camp)
        {
            Check(!world.RoadsAt({tile.x, tile.y}) && map.CompoundFootprints(encounter->tile), "camp overlaps a road or has no buildings");
            bool connected = false;
            for (int d = North; d <= West; ++d)
                connected |= map.Seam(encounter->tile, d) == SeamKind::Flat && world.RoadsAt(Neighbor({tile.x, tile.y}, d));
            Check(connected, "camp is not walkable from the road");
            if (encounter->kind == BanditKind::River) ++riverCamps;
            else if (encounter->kind == BanditKind::Mountain) ++mountainCamps;
        }
        else if (encounter->kind == BanditKind::Road) ++roadBands;
        if (roadBands >= 3 && mountainCamps >= 3 && riverCamps >= 3) break;
    }
    Check(roadBands >= 3 && mountainCamps >= 3 && riverCamps >= 3, "bandit encounter distribution missing");

    prepare(deckRegion);
    const auto& deck = BanditEncounters::ferryDeck;
    const auto tile = map.IndexAt(deck.first, deck.second).value();
    auto* ambush = encounters.At(map, tile);
    Check(ambush && ambush->kind == BanditKind::River && ambush->Remaining() == 2, "missing river boarding encounter");
    const auto player = map.Center(tile);
    int damage = 0;
    for (int frame = 0; frame < 50; ++frame) damage += AdvanceBandits(map, *ambush, player, 0.05);
    Check(damage > 0, "river bandits did not reach the player");
    for (int hit = 0; hit < 6; ++hit) Check(HitBandit(*ambush, player, {1, 0}, Strike::Hit), "river bandit cannot be struck");
    prepare(deckRegion);
    Check(encounters.At(map, tile)->Remaining() == 0, "cleared encounter respawned on a revisit");
    std::cout << "Bandit regions: " << roadBands << " roadside encounters, " << mountainCamps << " mountain camps, "
        << riverCamps << " river camps; boarding combat and revisit passed\n";
}

void CheckRoundTrip(const ModuleMap& map, Resident resident)
{
    bool reachedDestination = false;
    for (int frame = 0; frame < 4800; ++frame)
    {
        const auto previous = resident.position;
        AdvanceResident(map, resident, 0.2);
        const auto ground = map.Sample(resident.position);
        Check(ground && ground->elevation == resident.elevation, "walking NPC left the ground or entered a footprint");
        Check(std::hypot(previous.x - resident.position.x, previous.y - resident.position.y) <= 0.621,
            "NPC skipped part of its walking route");
        reachedDestination |= resident.route.returning;
        if (reachedDestination && !resident.route.returning) return;
    }
    Check(false, "NPC failed to reach its destination and walk back");
}

void CheckSettlementPopulation(const ContinuousWorld& world, ModuleMap& map, VillageMap& villages)
{
    std::vector<GeographicSite> sites(std::begin(factionSites), std::end(factionSites));
    auto branch = CityFactions(citySites[1]).front();
    sites.push_back(branch);
    std::vector<std::size_t> anchors;
    for (const auto& site : sites)
    {
        const auto [x, y] = ContinuousWorld::At(site.latitude, site.longitude);
        map.PrepareExpansionBlock(x - 6, y - 6, 13);
        anchors.push_back(map.IndexAt(x, y).value());
    }
    const auto compounds = PlaceCompounds(map, {}, anchors, CompoundProfiles(sites), [&](std::size_t index)
    {
        const auto& cell = map.Modules()[index];
        return world.RoadsAt({cell.x, cell.y});
    });

    CityLayout cities;
    std::map<std::size_t, const CitySite*> owners;
    for (const auto& city : citySites)
    {
        const auto [x, y] = ContinuousWorld::At(city.latitude, city.longitude);
        const auto radius = (std::max)(city.halfWidth, city.halfDepth);
        map.PrepareExpansionBlock(x - radius, y - radius, 2 * radius + 1);
        const auto layout = PlaceCity(city, map, compounds, x, y);
        for (const auto& [cell, plot] : layout.plots)
        {
            cities.plots.insert_or_assign(cell, plot);
            owners[cell] = &city;
        }
    }

    auto schools = PlaceCitySchools(map, cities, owners, 20261116);
    Check(schools.size() == std::size(citySites), "a city lacks a minor school");
    std::set<SchoolElement> elements;
    std::set<Strike> forms;
    std::set<SchoolRarity> rarities;
    for (const auto& [tile, school] : schools)
    {
        const auto reproduced = GenerateMinorSchool(map.Modules()[tile], 20261116);
        Check(school.art.name == reproduced.art.name && school.art.rarity == reproduced.art.rarity,
            "minor school art changed for the same seed and location");
        Check(!compounds.plots.count(tile) && map.Sample(map.Center(tile)), "city school is inaccessible");
        elements.insert(school.art.element);
        forms.insert(school.art.form);
        rarities.insert(school.art.rarity);
    }
    Check(elements.size() == 5 && forms.size() == 3 && rarities.size() >= 3, "school art attributes lack variety");
    for (const auto& village : villages.villages) AddVillageSchool(schools, map, village, 20261116);
    Check(schools.size() > std::size(citySites), "no nearby village schools generated");

    const auto blocks = PopulateSettlements(map, cities, owners, compounds, sites, villages.affinity);
    const Resident* leader = nullptr;
    const Resident* branchMember = nullptr;
    const Resident* guard = nullptr;
    const Resident* townsfolk = nullptr;
    const Resident* disciple = nullptr;
    const Resident* acrossBlock = nullptr;
    std::set<std::wstring_view> locations;
    std::set<NpcId> ids;
    for (const auto& [block, residents] : blocks) for (const auto& resident : residents)
    {
        Check(ids.insert(resident.npc.id).second, "duplicate resident ID");
        const auto ground = map.Sample(resident.position, 0.75);
        Check(ground && ground->ramp == -1 && ground->elevation == resident.elevation, "blocked resident position");
        const auto& cell = map.Modules()[ground->module];
        Check(block == Cell{VillageRegionAt(cell.x), VillageRegionAt(cell.y)}, "resident in wrong chunk");
        const std::wstring_view location = resident.settlement;
        locations.insert(location);
        if (location == L"개방" && resident.npc.role == NpcRole::Leader) leader = &resident;
        if (location == branch.name) branchMember = &resident;
        const auto& route = resident.route.waypoints;
        if (resident.npc.role == NpcRole::CityGuard)
        {
            Check(cities.plots.at(ground->module).use == CityUse::SouthGate && !route.empty(), "gate guard lacks a patrol");
            if (location == citySites[0].name && route.size() > 3) guard = &resident;
        }
        bool visitsMarket = false, visitsAlley = false, visitsCourt = false, visitsHall = false;
        for (const auto point : route)
        {
            const auto stop = map.Sample(point);
            Check(stop.has_value(), "blocked NPC waypoint");
            const auto& tile = map.Modules()[stop->module];
            const Cell stopBlock{VillageRegionAt(tile.x), VillageRegionAt(tile.y)};
            Check(std::abs(stopBlock.first - block.first) <= residentRouteBlockReach
                && std::abs(stopBlock.second - block.second) <= residentRouteBlockReach, "NPC left its simulation range");
            if (stopBlock != block && resident.npc.role == NpcRole::Townsperson) acrossBlock = &resident;
            if (const auto plot = cities.plots.find(stop->module); plot != cities.plots.end())
            {
                visitsMarket |= plot->second.use == CityUse::Market;
                visitsAlley |= plot->second.use == CityUse::Housing || plot->second.use == CityUse::Shops;
            }
            if (const auto plot = compounds.plots.find(stop->module); plot != compounds.plots.end())
            {
                visitsCourt |= IsCompoundCourt(plot->second.use);
                visitsHall |= plot->second.use == CompoundUse::Hall || plot->second.use == CompoundUse::Annex;
            }
        }
        if (location == citySites[0].name && resident.npc.role == NpcRole::Townsperson && visitsMarket && visitsAlley)
            townsfolk = &resident;
        if (location == L"소림파" && resident.npc.role == NpcRole::Disciple && visitsCourt && visitsHall) disciple = &resident;
    }
    for (const auto& city : citySites) Check(locations.count(city.name) != 0, "city is missing residents");
    for (const auto& site : sites) Check(locations.count(site.name) != 0, "compound is missing residents");
    Check(leader && branchMember, "missing leader or branch member");
    Check(guard && townsfolk && disciple && acrossBlock, "missing role routine or inter-block route");
    for (const auto* npc : {guard, townsfolk, disciple, acrossBlock}) CheckRoundTrip(map, *npc);
    std::cout << "Gate patrol, alley and market travel, courtyard and hall travel, and inter-block travel passed\n";
    villages.affinity.AdjustPersonal(leader->npc.id, 45);
    Check(villages.affinity.Evaluate(branchMember->npc.id).faction == 45, "branch affinity is not shared");
    Check(villages.affinity.Evaluate(villages.villages.front().residents.front().npc.id).personal == 0,
        "fixed residents changed village affinity");
    std::cout << ids.size() << " residents in " << locations.size() << " cities and compounds\n";
}
}

int main()
{
    try
    {
        const ContinuousWorld world("SimpleGame/Assets/ContinuousWorld.bin");
        const Cell start = ContinuousWorld::At(citySites[0].latitude, citySites[0].longitude);
        auto map = ModuleMap::Stream(20261116, [&](auto x, auto y) { return world.TerrainAt(x, y); });
        std::set<Cell> reached{start};
        std::vector<Cell> queue{start};
        int walkedEdges = 0, ramps = 0;
        for (std::size_t i = 0; i < queue.size(); ++i)
        {
            const auto cell = queue[i];
            for (int d = North; d <= West; ++d)
            {
                if (!(world.RoadsAt(cell) & Port(d))) continue;
                const auto next = Neighbor(cell, d);
                Check((world.RoadsAt(next) & Port(Opposite(d))) != 0, "one-sided road connection");
                const auto a = world.TerrainAt(cell.first, cell.second), b = world.TerrainAt(next.first, next.second);
                Check(a && b && std::abs(a->level - b->level) <= 1, "impassable road edge");
                const bool chunkEdge = VillageRegionAt(cell.first) != VillageRegionAt(next.first)
                    || VillageRegionAt(cell.second) != VillageRegionAt(next.second);
                if (chunkEdge && i % 7 == 0)
                {
                    map.PrepareExpansionBlock(cell.first, cell.second, 1);
                    const auto from = map.Center(map.IndexAt(cell.first, cell.second).value());
                    const auto to = map.Center(map.IndexAt(next.first, next.second).value());
                    const auto moved = map.Move(from, {to.x - from.x, to.y - from.y});
                    Check(std::hypot(moved.x - to.x, moved.y - to.y) < 0.001, "cannot walk across a streamed road boundary");
                    ++walkedEdges;
                    if (a->level != b->level) ++ramps;
                }
                if (reached.insert(next).second) queue.push_back(next);
            }
            const auto& shores = ContinuousWorld::ferryShore;
            if (cell == shores[0] && reached.insert(shores[1]).second) queue.push_back(shores[1]);
            if (cell == shores[1] && reached.insert(shores[0]).second) queue.push_back(shores[0]);
        }
        for (const auto& city : citySites)
            Check(reached.count(ContinuousWorld::At(city.latitude, city.longitude)) != 0, "unreachable city");
        for (const auto& faction : factionSites)
            Check(reached.count(ContinuousWorld::At(faction.latitude, faction.longitude)) != 0, "unreachable faction");
        Check(reached.count(ContinuousWorld::ferryShore[0]) && reached.count(ContinuousWorld::ferryShore[1]), "unreachable ferry");
        Check(walkedEdges > 100 && ramps > 0, "insufficient sampled boundary crossings");

        VillageMap villages;
        const auto regionX = VillageRegionAt(start.first), regionY = VillageRegionAt(start.second);
        for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
        {
            const auto x = regionX + dx, y = regionY + dy;
            if (!world.HasRoadsInRegion({x, y})) continue;
            map.PrepareExpansionBlock(x * villageRegionSize, y * villageRegionSize, villageRegionSize);
            PrepareExpandedVillage(villages, map, 20261116, x, y,
                [&](auto x, auto y) { return world.RoadsAt({x, y}); });
        }
        Check(!villages.villages.empty(), "no roadside villages generated around Kaifeng");
        CheckBanditEncounters(world, queue);
        for (const auto& village : villages.villages)
        {
            Check(villages.approach.count(village.center) != 0, "village has no entry road");
            Check(map.Sample(map.Center(village.center)).has_value(), "village center is not walkable");
        }
        CheckSettlementPopulation(world, map, villages);
        std::cout << reached.size() << " linked road tiles, " << std::size(citySites) << " cities, "
            << std::size(factionSites) << " factions, " << walkedEdges << " actual boundary crossings ("
            << ramps << " ramps), " << villages.villages.size() << " local roadside villages\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
