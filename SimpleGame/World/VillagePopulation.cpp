#include "VillagePopulation.h"

namespace wuxia
{
VillageRoster PopulateVillage(AffinitySystem& affinity, FactionId faction, NpcId firstNpc, std::uint64_t seed)
{
    constexpr std::array roles{VillageRole::Head, VillageRole::Guard, VillageRole::Healer,
        VillageRole::Merchant, VillageRole::Artisan, VillageRole::Farmer, VillageRole::Farmer, VillageRole::Farmer};
    VillageRoster villagers{};
    for (std::size_t i = 0; i < roles.size(); ++i)
    {
        villagers[i] = {firstNpc + i, roles[i]};
        affinity.AddNpc(villagers[i].id);
    }
    affinity.AddFaction(faction, villagers[0].id);
    affinity.JoinFaction(villagers[1].id, faction);
    const auto bind = [&](int a, int b, int forward, int reverse)
    {
        affinity.SetRelationship(villagers[a].id, villagers[b].id, forward);
        affinity.SetRelationship(villagers[b].id, villagers[a].id, reverse);
    };
    // Household, apprenticeship and livelihoods provide a stable basis for the graph.
    bind(0, 1, 65, 80);
    bind(1, 2, 45, 30);
    bind(2, 5, 90, 85);
    bind(3, 4, 55, 35);
    bind(4, 6, 75, 90);
    bind(5, 6, 50, 45);
    bind(3, 7, -35, -60);
    bind(0, 7, 30, 20);
    bind(2, 6, 20 + static_cast<int>(seed % 21), 40);
    return villagers;
}

void ConnectVillageMerchants(AffinitySystem& affinity, const VillageRoster& first, const VillageRoster& second)
{
    ConnectVillageMerchants(affinity, first[3].id, second[3].id);
}

void ConnectVillageMerchants(AffinitySystem& affinity, NpcId first, NpcId second)
{
    affinity.SetRelationship(first, second, 45);
    affinity.SetRelationship(second, first, 45);
}

const wchar_t* VillageRoleName(VillageRole role)
{
    switch (role)
    {
    case VillageRole::Head: return L"촌장";
    case VillageRole::Guard: return L"호위";
    case VillageRole::Healer: return L"의원";
    case VillageRole::Merchant: return L"상인";
    case VillageRole::Artisan: return L"장인";
    case VillageRole::Farmer: return L"농부";
    }
    return L"주민";
}
}
