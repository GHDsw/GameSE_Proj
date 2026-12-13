#pragma once

#include "ContinuousWorld.h"
#include "VillageMap.h"

namespace wuxia
{
enum class BanditKind { Road, Mountain, River };
struct Bandit
{
    Point position;
    int health = 3;
    double cooldown = 0;
};
struct BanditEncounter
{
    BanditKind kind;
    std::size_t tile;
    bool camp;
    std::vector<Bandit> bandits;
    int Remaining() const;
};

class BanditEncounters
{
public:
    static constexpr ContinuousWorld::Cell ferryDeck{5142, 658};
    explicit BanditEncounters(const std::filesystem::path& path);
    void Reset() { encounters_.clear(); }
    bool RiverAt(ContinuousWorld::Cell cell) const;
    void Prepare(const ContinuousWorld& world, ModuleMap& map, const VillageMap& villages,
        std::uint64_t seed, ContinuousWorld::Cell region);
    const BanditEncounter* At(const ModuleMap& map, std::size_t cell) const;
    BanditEncounter* At(const ModuleMap& map, std::size_t cell);
    const auto& All() const { return encounters_; }

private:
    bool NearRiver(ContinuousWorld::Cell cell) const;
    std::vector<ContinuousWorld::Cell> rivers_;
    std::map<ContinuousWorld::Cell, std::optional<BanditEncounter>> encounters_;
};

const wchar_t* BanditName(BanditKind kind);
const wchar_t* CampName(BanditKind kind);
int AdvanceBandits(const ModuleMap& map, BanditEncounter& encounter, Point player, double seconds);
Bandit* HitBandit(BanditEncounter& encounter, Point player, Point facing, Strike strike, int damage = 1);
}
