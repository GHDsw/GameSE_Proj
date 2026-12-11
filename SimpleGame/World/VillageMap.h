#pragma once

#include "ModuleMap.h"
#include "VillagePopulation.h"

namespace wuxia
{
struct VillageResident
{
    Villager villager;
    Point position;
    double elevation;
    int health = 3;
    bool helped = false;
};
struct Village
{
    std::size_t center;
    std::vector<std::size_t> plots;
    std::array<VillageResident, villagePopulation> residents;
};
struct VillageMap
{
    std::vector<Village> villages;
    AffinitySystem affinity;
    std::vector<bool> occupiedPlots;
};

VillageMap GenerateVillages(const ModuleMap& map, std::uint64_t seed,
    const std::vector<std::size_t>& fixedSites = {});
}
