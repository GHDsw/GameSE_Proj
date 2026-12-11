#include "../SimpleGame/World/Affinity.h"
#include "../SimpleGame/World/VillagePopulation.h"

#include <iostream>
#include <limits>
#include <stdexcept>

int main()
{
    try
    {
        using wuxia::AffinitySystem;
        AffinitySystem world;
        constexpr wuxia::NpcId a = 1, b = 2, c = 3, d = 4, leader = 5;
        constexpr wuxia::FactionId sect = 1;
        for (const auto npc : {a, b, c, d, leader}) world.AddNpc(npc);
        const auto require = [](bool passed, const char* message)
        { if (!passed) throw std::runtime_error(message); };

        world.SetRelationship(a, b, -10);
        world.SetRelationship(a, c, 50);
        world.SetRelationship(a, d, 0);
        world.SetRelationship(c, d, 100);
        world.AdjustPersonal(b, 50);
        world.AdjustPersonal(d, -10);
        require(world.Evaluate(a).surroundings == -5 && world.Evaluate(a).disposition == -5,
            "A uses B, C and D's personal scores, not C's surrounding score");
        require(world.Evaluate(b).surroundings == 0, "relationships are directional");

        world.SetRelationship(c, b, 50);
        world.RecordPlayerKill(b);
        world.RecordPlayerKill(b);
        world.AdjustPersonal(b, 100);
        require(world.Evaluate(b).personal == -999 && !world.Evaluate(b).disposition,
            "a kill is retained and the dead NPC takes no action");
        require(world.Evaluate(a).surroundings == 10 && world.Evaluate(c).surroundings == -60,
            "a rival and an ally react oppositely to the same bounded kill score");

        world.AddFaction(sect, leader);
        world.AdjustPersonal(leader, 80);
        require(world.FactionAffinity(sect) == 80, "a leader-only faction uses its leader's score");
        world.JoinFaction(c, sect);
        world.JoinFaction(d, sect);
        world.JoinFaction(c, sect);
        require(world.FactionAffinity(sect) == 75 && world.Evaluate(c).disposition == 75,
            "leader is excluded from the member average and membership is counted once");
        world.AdjustPersonal(c, 79);
        require(world.Evaluate(c).disposition == 100, "a personal score of 79 follows the faction");
        world.AdjustPersonal(c, 1);
        require(world.Evaluate(c).disposition == 80, "a personal score of 80 overrides the faction");
        world.AdjustPersonal(c, -159);
        require(world.Evaluate(c).disposition == 35.5, "a personal score of -79 follows the faction");
        world.AdjustPersonal(c, -1);
        require(world.Evaluate(c).disposition == -80, "a personal score of -80 overrides the faction");
        world.RecordPlayerKill(d);
        require(world.FactionAffinity(sect) == -10, "a killed member remains in the faction average at -100");
        world.SetRelationship(a, c, 0);
        world.AdjustPersonal(a, (std::numeric_limits<int>::max)());
        world.AdjustPersonal(a, (std::numeric_limits<int>::max)());
        require(world.Evaluate(a).personal == 100 && world.Evaluate(a).disposition == 100,
            "personal and combined scores stay bounded");
        AffinitySystem villages;
        const auto west = wuxia::PopulateVillage(villages, 10, 100, 42);
        const auto east = wuxia::PopulateVillage(villages, 20, 200, 42);
        wuxia::ConnectVillageMerchants(villages, west, east);
        villages.RecordPlayerKill(west[3].id);
        require(villages.Evaluate(west[4].id).disposition == -35
            && villages.Evaluate(west[7].id).disposition == 60
            && villages.Evaluate(east[3].id).disposition == -45
            && villages.Evaluate(east[2].id).disposition == 0,
            "role relationships drive allies, rivals, trading partners and unrelated NPCs");
        std::cout << "Affinity tests passed: direct relationships, death, and faction overrides.\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
