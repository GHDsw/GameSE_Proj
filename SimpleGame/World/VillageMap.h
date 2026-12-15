#pragma once

#include "ModuleMap.h"
#include "VillagePopulation.h"
#include <set>

namespace wuxia
{
enum class VillageKind { Unspecified, Farming, RoadMarket, PassStop };
const wchar_t* VillageKindName(VillageKind kind);
struct ResidentRoute
{
    std::vector<Point> waypoints;
    std::size_t target = 1;
    bool returning = false;
    double wait = 0;
};
struct Resident
{
    NpcIdentity npc;
    Point position;
    double elevation;
    int health = 3;
    bool helped = false;
    const wchar_t* settlement = nullptr;
    ResidentRoute route;
    Point facing{0, -1};
    bool walking = false;
    bool attackedByPlayer = false;
    std::uint64_t lastPlayerAttack = 0;
};
struct Village
{
    std::size_t center;
    std::vector<std::size_t> plots;
    std::array<Resident, villagePopulation> residents;
    VillageKind kind = VillageKind::Unspecified;
};
struct VillageMap
{
    std::vector<Village> villages;
    AffinitySystem affinity;
    std::vector<bool> occupiedPlots;
    std::set<std::pair<std::int64_t, std::int64_t>> surveyedRegions;
    std::map<std::size_t, unsigned> approach;
};

inline constexpr int villageRegionSize = 16;
std::int64_t VillageRegionAt(std::int64_t module);
void PrepareExpandedVillage(VillageMap& villages, ModuleMap& map, std::uint64_t seed,
    std::int64_t regionX, std::int64_t regionY,
    const std::function<unsigned(std::int64_t, std::int64_t)>& road = {});
VillageMap GenerateVillages(const ModuleMap& map, std::uint64_t seed,
    const std::vector<std::size_t>& fixedSites = {}, const std::vector<std::size_t>& reservedPlots = {},
    const std::vector<std::size_t>& settlementRoad = {}, const std::vector<std::size_t>& roadStops = {});
std::vector<unsigned> BuildSettlementRoads(const ModuleMap& map,
    const std::vector<std::size_t>& mainRoute, const VillageMap& villages);
}
