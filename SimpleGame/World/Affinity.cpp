#include "Affinity.h"

#include <algorithm>
#include <stdexcept>

namespace wuxia
{
namespace
{
constexpr int maxAffinity = 100;
constexpr int personalOverride = 80;

double ClampAffinity(double value)
{
    return std::clamp(value, -100.0, 100.0);
}

int EffectivePersonal(int personal)
{
    return personal == AffinitySystem::killedByPlayer ? -maxAffinity : personal;
}
}

void AffinitySystem::AddNpc(NpcId npc)
{
    if (!npcs_.try_emplace(npc).second) throw std::invalid_argument("duplicate NPC");
}

void AffinitySystem::AddFaction(FactionId faction, NpcId leader)
{
    auto& npc = npcs_.at(leader);
    if (npc.faction || npc.personal == killedByPlayer)
        throw std::invalid_argument("faction leader must be alive and unaffiliated");
    if (!factions_.emplace(faction, Faction{leader, {}}).second)
        throw std::invalid_argument("duplicate faction");
    npc.faction = faction;
}

void AffinitySystem::JoinFaction(NpcId npc, FactionId faction)
{
    auto& member = npcs_.at(npc);
    auto& group = factions_.at(faction);
    if (member.faction == faction) return;
    if (member.faction || member.personal == killedByPlayer)
        throw std::invalid_argument("new faction member must be alive and unaffiliated");
    group.members.push_back(npc);
    member.faction = faction;
}

void AffinitySystem::SetRelationship(NpcId from, NpcId toward, int affinity)
{
    if (from == toward || affinity < -maxAffinity || affinity > maxAffinity)
        throw std::invalid_argument("invalid NPC relationship");
    if (npcs_.find(toward) == npcs_.end()) throw std::out_of_range("unknown relationship target");
    npcs_.at(from).relationships.insert_or_assign(toward, affinity);
}

void AffinitySystem::AdjustPersonal(NpcId npc, int delta)
{
    auto& personal = npcs_.at(npc).personal;
    if (personal == killedByPlayer) return;
    const auto updated = static_cast<std::int64_t>(personal) + delta;
    personal = static_cast<int>(std::clamp<std::int64_t>(updated, -maxAffinity, maxAffinity));
}

void AffinitySystem::RecordPlayerKill(NpcId npc)
{
    npcs_.at(npc).personal = killedByPlayer;
}

double AffinitySystem::FactionAffinity(FactionId faction) const
{
    const auto& group = factions_.at(faction);
    const int leader = EffectivePersonal(npcs_.at(group.leader).personal);
    double total = 0;
    for (const auto member : group.members)
        total += EffectivePersonal(npcs_.at(member).personal);
    const auto average = group.members.empty() ? 0.0 : total / group.members.size();
    return ClampAffinity(leader + average);
}

Affinity AffinitySystem::Evaluate(NpcId npc) const
{
    const auto& subject = npcs_.at(npc);
    double surroundings = 0;
    for (const auto& [neighbor, weight] : subject.relationships)
    {
        const int personal = EffectivePersonal(npcs_.at(neighbor).personal);
        surroundings += weight * personal / 100.0;
    }
    Affinity result{subject.personal, ClampAffinity(surroundings), {}, {}};
    if (subject.faction) result.faction = FactionAffinity(*subject.faction);
    if (subject.personal == killedByPlayer) return result;

    if (!result.faction)
        result.disposition = ClampAffinity(result.personal + result.surroundings);
    else if (result.personal <= -personalOverride || result.personal >= personalOverride)
        result.disposition = result.personal;
    else
        result.disposition = result.faction;
    return result;
}
}
