#include "VillagePopulation.h"

namespace wuxia
{
VillageRoster PopulateVillage(AffinitySystem& affinity, FactionId faction, NpcId firstNpc, std::uint64_t seed)
{
    constexpr std::array roles{NpcRole::Head, NpcRole::Guard, NpcRole::Healer,
        NpcRole::Merchant, NpcRole::Artisan, NpcRole::Farmer, NpcRole::Farmer, NpcRole::Farmer};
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

const wchar_t* NpcRoleName(NpcRole role)
{
    switch (role)
    {
    case NpcRole::Head: return L"촌장";
    case NpcRole::Guard: return L"호위";
    case NpcRole::Healer: return L"의원";
    case NpcRole::Merchant: return L"상인";
    case NpcRole::Artisan: return L"장인";
    case NpcRole::Farmer: return L"농부";
    case NpcRole::Townsperson: return L"주민";
    case NpcRole::CityGuard: return L"수문군";
    case NpcRole::Official: return L"관원";
    case NpcRole::Gatekeeper: return L"문지기";
    case NpcRole::Disciple: return L"제자";
    case NpcRole::Elder: return L"장로";
    case NpcRole::Leader: return L"대표";
    }
    return L"주민";
}
}
