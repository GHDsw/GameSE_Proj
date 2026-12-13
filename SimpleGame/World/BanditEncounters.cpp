#include "BanditEncounters.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace wuxia
{
namespace
{
using Cell = ContinuousWorld::Cell;
Cell BlockAt(Cell cell) { return {VillageRegionAt(cell.first), VillageRegionAt(cell.second)}; }

BanditEncounter MakeEncounter(const ModuleMap& map, std::size_t tile, BanditKind kind, bool camp, int count)
{
    const auto center = map.Center(tile);
    constexpr Point positions[]{{4, 0}, {-5, 0}, {0, 7}};
    BanditEncounter result{kind, tile, camp, {}};
    for (int i = 0; i < count; ++i)
        result.bandits.push_back({{center.x + positions[i].x, center.y + positions[i].y}, 3, 0.35 * i});
    return result;
}
}

BanditEncounters::BanditEncounters(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    std::array<char, 4> header{};
    std::uint32_t count = 0;
    if (!input.read(header.data(), header.size()) || header != std::array{'R', 'I', 'V', '1'}
        || !input.read(reinterpret_cast<char*>(&count), sizeof(count)) || count == 0
        || std::filesystem::file_size(path) != 8 + static_cast<std::uint64_t>(count) * 4)
        throw std::runtime_error("invalid WaterwayCells.bin");
    rivers_.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i)
    {
        std::array<std::int16_t, 2> cell{};
        if (!input.read(reinterpret_cast<char*>(cell.data()), sizeof(cell)))
            throw std::runtime_error("incomplete WaterwayCells.bin");
        rivers_.emplace_back(cell[0], cell[1]);
    }
    if (!std::is_sorted(rivers_.begin(), rivers_.end())) throw std::runtime_error("unsorted WaterwayCells.bin");
}

bool BanditEncounters::RiverAt(Cell cell) const
{
    return std::binary_search(rivers_.begin(), rivers_.end(), cell);
}

bool BanditEncounters::NearRiver(Cell cell) const
{
    for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
        if (RiverAt({cell.first + dx, cell.second + dy})) return true;
    return false;
}

void BanditEncounters::Prepare(const ContinuousWorld& world, ModuleMap& map, const VillageMap& villages,
    std::uint64_t seed, Cell region)
{
    const auto [entry, newBlock] = encounters_.try_emplace(region);
    if (!newBlock) return;
    if (region == BlockAt(ferryDeck))
    {
        const auto tile = map.IndexAt(ferryDeck.first, ferryDeck.second).value();
        map.SetCompoundFootprints(tile, {});
        entry->second = MakeEncounter(map, tile, BanditKind::River, false, 2);
        return;
    }
    if (!world.HasRoadsInRegion(region)) return;
    const auto available = [&](std::size_t tile)
    {
        return !map.CompoundFootprints(tile) && !villages.approach.count(tile)
            && (tile >= villages.occupiedPlots.size() || !villages.occupiedPlots[tile]);
    };
    struct Candidate { std::size_t road; std::optional<std::size_t> camp; BanditKind kind; std::uint64_t score; };
    std::optional<Candidate> selected;
    const auto left = region.first * villageRegionSize, bottom = region.second * villageRegionSize;
    for (auto y = bottom; y < bottom + villageRegionSize; ++y)
        for (auto x = left; x < left + villageRegionSize; ++x)
        {
            if (!world.RoadsAt({x, y})) continue;
            const auto tile = map.IndexAt(x, y);
            if (!tile || !available(*tile)) continue;
            const auto& road = map.Modules()[*tile];
            const auto score = road.decorationSeed ^ seed;
            if (score % 47 != 0) continue;
            bool mountain = road.terrain == TerrainKind::Mountain;
            for (int d = North; d <= West; ++d)
                if (const auto next = map.Neighbor(*tile, d))
                    mountain |= road.terrain == TerrainKind::Hill && std::abs(map.Modules()[*next].heightLevel - road.heightLevel) >= 2;
            const auto kind = NearRiver({x, y}) ? BanditKind::River : mountain ? BanditKind::Mountain : BanditKind::Road;
            std::optional<std::size_t> camp;
            if (kind != BanditKind::Road && ((score >> 8) & 1u) == 0)
                for (int turn = North; turn <= West; ++turn)
                {
                    const auto d = (turn + static_cast<int>((score >> 10) % 4)) % 4;
                    const auto next = map.Neighbor(*tile, d);
                    if (!next || !available(*next) || map.Seam(*tile, d) != SeamKind::Flat) continue;
                    const Cell candidate{x + directionX[d], y + directionY[d]};
                    if (BlockAt(candidate) != region || world.RoadsAt(candidate) || RiverAt(candidate)) continue;
                    camp = next;
                    break;
                }
            if (!selected || (camp.has_value() != selected->camp.has_value() ? camp.has_value() : score < selected->score))
                selected = Candidate{*tile, camp, kind, score};
        }
    if (!selected) return;
    const auto& choice = *selected;
    if (choice.camp) map.SetCompoundFootprints(*choice.camp, {{-13,-12,-5,-5}, {5,5,12,12}});
    const auto count = choice.camp ? 3 : choice.kind == BanditKind::Road ? 1 : 2;
    entry->second = MakeEncounter(map, choice.camp.value_or(choice.road), choice.kind, choice.camp.has_value(), count);
}

const BanditEncounter* BanditEncounters::At(const ModuleMap& map, std::size_t cell) const
{
    const auto& tile = map.Modules()[cell];
    const auto entry = encounters_.find(BlockAt({tile.x, tile.y}));
    return entry != encounters_.end() && entry->second && entry->second->tile == cell ? &*entry->second : nullptr;
}

BanditEncounter* BanditEncounters::At(const ModuleMap& map, std::size_t cell)
{
    return const_cast<BanditEncounter*>(std::as_const(*this).At(map, cell));
}

int BanditEncounter::Remaining() const
{
    return static_cast<int>(std::count_if(bandits.begin(), bandits.end(), [](const auto& bandit) { return bandit.health > 0; }));
}

const wchar_t* BanditName(BanditKind kind)
{
    switch (kind)
    {
    case BanditKind::Road: return L"노상 도적";
    case BanditKind::Mountain: return L"산적";
    case BanditKind::River: return L"수적";
    }
    return L"도적";
}

const wchar_t* CampName(BanditKind kind) { return kind == BanditKind::River ? L"수로채" : L"산채"; }

int AdvanceBandits(const ModuleMap& map, BanditEncounter& encounter, Point player, double seconds)
{
    const auto playerGround = map.Sample(player);
    if (!playerGround || playerGround->module != encounter.tile) return 0;
    int damage = 0;
    for (auto& bandit : encounter.bandits)
    {
        if (bandit.health <= 0) continue;
        bandit.cooldown = (std::max)(0.0, bandit.cooldown - seconds);
        const Point delta{player.x - bandit.position.x, player.y - bandit.position.y};
        const auto distance = std::hypot(delta.x, delta.y);
        if (distance > 1.7)
        {
            const auto scale = (std::min)(seconds * 3.4, distance - 1.5) / distance;
            bandit.position = map.Move(bandit.position, {delta.x * scale, delta.y * scale});
        }
        else if (bandit.cooldown == 0)
        {
            const auto ground = map.Sample(bandit.position);
            if (!ground || std::abs(ground->elevation - playerGround->elevation) > 0.75) continue;
            damage += 12;
            bandit.cooldown = 1.25;
        }
    }
    return damage;
}

Bandit* HitBandit(BanditEncounter& encounter, Point player, Point facing, Strike strike, int damage)
{
    Bandit* target = nullptr;
    double distance = 8;
    for (auto& bandit : encounter.bandits)
    {
        if (bandit.health <= 0 || !StrikeContains(strike, player, facing, bandit.position)) continue;
        const auto range = std::hypot(bandit.position.x - player.x, bandit.position.y - player.y);
        if (range >= distance) continue;
        distance = range;
        target = &bandit;
    }
    if (target) target->health = (std::max)(0, target->health - damage);
    return target;
}
}
