#include "../SimpleGame/World/CityLayout.h"
#include "../SimpleGame/World/ContinuousWorld.h"
#include "../SimpleGame/World/VillageMap.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace wuxia;
using Cell = ContinuousWorld::Cell;
void Check(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
Cell Neighbor(Cell cell, int d) { return {cell.first + directionX[d], cell.second + directionY[d]}; }
}

int main()
{
    try
    {
        const ContinuousWorld world("SimpleGame/Assets/ContinuousWorld.bin");
        const Cell start = ContinuousWorld::At(citySites[0].latitude, citySites[0].longitude);
        auto map = ModuleMap::Stream(20261116, [&](auto x, auto y) { return world.TerrainAt(x, y); });
        std::set<Cell> reached{start};
        std::vector<Cell> queue{start};
        int walkedEdges = 0, ramps = 0;
        for (std::size_t i = 0; i < queue.size(); ++i)
        {
            const auto cell = queue[i];
            for (int d = North; d <= West; ++d)
            {
                if (!(world.RoadsAt(cell) & Port(d))) continue;
                const auto next = Neighbor(cell, d);
                Check((world.RoadsAt(next) & Port(Opposite(d))) != 0, "one-sided road connection");
                const auto a = world.TerrainAt(cell.first, cell.second), b = world.TerrainAt(next.first, next.second);
                Check(a && b && std::abs(a->level - b->level) <= 1, "impassable road edge");
                const bool chunkEdge = VillageRegionAt(cell.first) != VillageRegionAt(next.first)
                    || VillageRegionAt(cell.second) != VillageRegionAt(next.second);
                if (chunkEdge && i % 7 == 0)
                {
                    map.PrepareExpansionBlock(cell.first, cell.second, 1);
                    const auto from = map.Center(map.IndexAt(cell.first, cell.second).value());
                    const auto to = map.Center(map.IndexAt(next.first, next.second).value());
                    const auto moved = map.Move(from, {to.x - from.x, to.y - from.y});
                    Check(std::hypot(moved.x - to.x, moved.y - to.y) < 0.001, "cannot walk across a streamed road boundary");
                    ++walkedEdges;
                    if (a->level != b->level) ++ramps;
                }
                if (reached.insert(next).second) queue.push_back(next);
            }
            const auto& shores = ContinuousWorld::ferryShore;
            if (cell == shores[0] && reached.insert(shores[1]).second) queue.push_back(shores[1]);
            if (cell == shores[1] && reached.insert(shores[0]).second) queue.push_back(shores[0]);
        }
        for (const auto& city : citySites)
            Check(reached.count(ContinuousWorld::At(city.latitude, city.longitude)) != 0, "unreachable city");
        for (const auto& faction : factionSites)
            Check(reached.count(ContinuousWorld::At(faction.latitude, faction.longitude)) != 0, "unreachable faction");
        Check(reached.count(ContinuousWorld::ferryShore[0]) && reached.count(ContinuousWorld::ferryShore[1]), "unreachable ferry");
        Check(walkedEdges > 100 && ramps > 0, "insufficient sampled boundary crossings");

        VillageMap villages;
        const auto regionX = VillageRegionAt(start.first), regionY = VillageRegionAt(start.second);
        for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
        {
            const auto x = regionX + dx, y = regionY + dy;
            if (!world.HasRoadsInRegion({x, y})) continue;
            map.PrepareExpansionBlock(x * villageRegionSize, y * villageRegionSize, villageRegionSize);
            PrepareExpandedVillage(villages, map, 20261116, x, y,
                [&](auto x, auto y) { return world.RoadsAt({x, y}); });
        }
        Check(!villages.villages.empty(), "no roadside villages generated around Kaifeng");
        for (const auto& village : villages.villages)
        {
            Check(villages.approach.count(village.center) != 0, "village has no entry road");
            Check(map.Sample(map.Center(village.center)).has_value(), "village center is not walkable");
        }
        std::cout << reached.size() << " linked road tiles, " << std::size(citySites) << " cities, "
            << std::size(factionSites) << " factions, " << walkedEdges << " actual boundary crossings ("
            << ramps << " ramps), " << villages.villages.size() << " local roadside villages\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
