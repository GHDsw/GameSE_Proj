#pragma once

#include "Affinity.h"
#include <array>

namespace wuxia
{
enum class NpcRole { Head, Guard, Healer, Merchant, Artisan, Farmer, Townsperson, CityGuard,
    Official, Gatekeeper, Disciple, Elder, Leader };
struct NpcIdentity
{
    NpcId id;
    NpcRole role;
};
inline constexpr std::size_t villagePopulation = 8;
using VillageRoster = std::array<NpcIdentity, villagePopulation>;

VillageRoster PopulateVillage(AffinitySystem& affinity, FactionId faction, NpcId firstNpc, std::uint64_t seed);
void ConnectVillageMerchants(AffinitySystem& affinity, const VillageRoster& first, const VillageRoster& second);
void ConnectVillageMerchants(AffinitySystem& affinity, NpcId first, NpcId second);
const wchar_t* NpcRoleName(NpcRole role);
}
