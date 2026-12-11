#pragma once

#include "Affinity.h"
#include <array>

namespace wuxia
{
enum class VillageRole { Head, Guard, Healer, Merchant, Artisan, Farmer };
struct Villager
{
    NpcId id;
    VillageRole role;
};
inline constexpr std::size_t villagePopulation = 8;
using VillageRoster = std::array<Villager, villagePopulation>;

VillageRoster PopulateVillage(AffinitySystem& affinity, FactionId faction, NpcId firstNpc, std::uint64_t seed);
void ConnectVillageMerchants(AffinitySystem& affinity, const VillageRoster& first, const VillageRoster& second);
void ConnectVillageMerchants(AffinitySystem& affinity, NpcId first, NpcId second);
const wchar_t* VillageRoleName(VillageRole role);
}
