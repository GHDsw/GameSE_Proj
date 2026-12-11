#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace wuxia
{
using NpcId = std::uint64_t;
using FactionId = std::uint64_t;

struct Affinity
{
    int personal;
    double surroundings;
    std::optional<double> faction;
    std::optional<double> disposition; // Dead NPCs have no disposition.
};

class AffinitySystem
{
public:
    static constexpr int killedByPlayer = -999;

    void AddNpc(NpcId npc);
    void AddFaction(FactionId faction, NpcId leader);
    void JoinFaction(NpcId npc, FactionId faction);
    void SetRelationship(NpcId from, NpcId toward, int affinity);
    void AdjustPersonal(NpcId npc, int delta);
    void RecordPlayerKill(NpcId npc);

    double FactionAffinity(FactionId faction) const;
    Affinity Evaluate(NpcId npc) const;

private:
    struct Npc
    {
        int personal = 0;
        std::optional<FactionId> faction;
        std::map<NpcId, int> relationships;
    };
    struct Faction
    {
        NpcId leader;
        std::vector<NpcId> members;
    };

    std::map<NpcId, Npc> npcs_;
    std::map<FactionId, Faction> factions_;
};
}
