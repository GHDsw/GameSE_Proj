#include "../SimpleGame/World/MacroTerrain.h"
#include "../SimpleGame/World/WuyiMap.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace wuxia;
void Require(bool result, const char* message) { if (!result) throw std::runtime_error(message); }
void CheckRoutes(const TerrainPreview& preview)
{
    const auto& map = preview.map;
    const auto& settings = map.Settings();
    Require(map.Validate() && map.TerrainDriven()
        && map.Modules().size() == static_cast<std::size_t>(settings.width) * settings.depth, "playable terrain module preview");
    Require(!preview.routes.empty() && preview.routes.front().front() == map.Start(), "primary route starts at the arena");
    for (const auto& route : preview.routes)
        for (std::size_t i = 1; i < route.size(); ++i)
        {
            const auto a = map.Center(route[i - 1]), b = map.Center(route[i]);
            const auto reached = map.Move(a, {b.x - a.x, b.y - a.y});
            Require(std::hypot(reached.x - b.x, reached.y - b.y) < 0.001, "graded waypoint edges are traversable");
        }
    for (std::size_t i = 0; i < map.Modules().size(); ++i)
    {
        const auto& module = map.Modules()[i];
        const auto arena = map.Placed(i, ModuleMap::Template(module.templateId).arena);
        for (const double px : {arena.left, arena.right}) for (const double py : {arena.bottom, arena.top})
        {
            const auto point = map.Sample({px, py});
            Require(point && point->ramp < 0 && point->elevation == map.Level(i), "flat combat arena");
        }
        for (int d = 0; d < 4; ++d)
        {
            const auto next = map.Neighbor(i, d);
            if (!next) continue;
            const auto seam = map.Seam(i, d);
            const auto edge = map.Edge(i, d);
            const double diff = std::abs(map.Level(i) - map.Level(*next));
            Require((diff == 0) == (seam == SeamKind::Flat) && (seam != SeamKind::Ramp || diff == heightStep),
                "height difference and transition agree");
            for (const double side : {-7, 0, 7})
            {
                const Point p{edge.x + directionY[d] * side - directionX[d], edge.y - directionX[d] * side - directionY[d]};
                const auto end = map.Sample(map.Move(p, {directionX[d] * 2.0, directionY[d] * 2.0}));
                Require(end && (end->module == *next) == (seam == SeamKind::Flat || (seam == SeamKind::Ramp && side == 0)),
                    "cliffs, fixed-width ramps and full-width flat seams match movement");
            }
        }
    }
}
}

int main()
{
    std::uint64_t seed = 0;
    int x = 38, y = 34;
    try
    {
        const world::WuyiMap dem("SimpleGame/Assets/WuyiElevation.bin");
        const auto terrain = GenerateMacroTerrain({}, [&](double x0, double y0)
        {
            return dem.Height(static_cast<float>(x0), static_cast<float>(world::WuyiMap::extent - y0));
        });
        Require(terrain.cells.size() == 4096 && terrain.maximum - terrain.minimum > 400, "real 64x64 sample covers relief");
        std::array<int, 5> types{};
        std::size_t largeCliffs = 0, gradingChanges = 0;
        for (const auto& cell : terrain.cells) ++types[static_cast<std::size_t>(cell.kind)];
        Require(std::all_of(types.begin(), types.end(), [](int count) { return count > 0; }), "all macro terrain types present");
        const auto defaultPreview = GenerateTerrainPreview(terrain, x, y, {}, 20261116);
        const auto peak = std::max_element(defaultPreview.map.Modules().begin(), defaultPreview.map.Modules().end(),
            [](const auto& a, const auto& b) { return a.heightLevel < b.heightLevel; })->heightLevel;
        CheckRoutes(defaultPreview);
        MapSettings fullSettings;
        fullSettings.width = terrain.settings.width;
        fullSettings.depth = terrain.settings.depth;
        const auto full = GenerateTerrainPreview(terrain, 0, 0, fullSettings, 20261116);
        CheckRoutes(full);
        Require(full.map.Modules().size() == 4096 && full.routes.front().size() > 64,
            "full map has 4096 playable modules and a cross-region route");
        const auto end = full.map.Center(full.routes.front().back());
        Require(end.x > 32 && end.y > 32 && end.x < 2048 && end.y < 2048, "route ends inside the full map");
        std::cout << "Full DEM map: " << full.map.Modules().size() << " modules, "
            << full.routes.front().size() << " waypoints on the main route.\n";
        for (; seed < 128; ++seed)
        {
            x = static_cast<int>((seed * 17 + 5) % 60);
            y = static_cast<int>((seed * 29 + 11) % 60);
            const auto a = GenerateTerrainPreview(terrain, x, y, {}, seed);
            const auto b = GenerateTerrainPreview(terrain, x, y, {}, seed);
            CheckRoutes(a);
            Require(a.routes == b.routes, "same seed and crop reproduce planned routes");
            for (std::size_t i = 0; i < a.map.Modules().size(); ++i)
            {
                const auto& first = a.map.Modules()[i];
                const auto& second = b.map.Modules()[i];
                Require(first.heightLevel == second.heightLevel && first.ports == second.ports
                    && first.decorationSeed == second.decorationSeed && first.terrain == second.terrain, "reproducible placement");
                const auto raw = terrain.cells[static_cast<std::size_t>(y + first.y) * 64 + x + first.x].terrace;
                for (const int d : {North, East})
                    if (const auto j = a.map.Neighbor(i, d))
                    {
                        const auto& next = a.map.Modules()[*j];
                        const auto other = terrain.cells[static_cast<std::size_t>(y + next.y) * 64 + x + next.x].terrace;
                        gradingChanges += raw - other != first.heightLevel - next.heightLevel;
                        largeCliffs += a.map.Seam(i, d) == SeamKind::Closed
                            && std::abs(first.heightLevel - next.heightLevel) > 1;
                    }
            }
        }
        Require(largeCliffs > 0 && gradingChanges > 0, "preview retains large cliffs and grades route edges");
        CheckRoutes(GenerateTerrainPreview(GenerateMacroTerrain({}, SyntheticElevation), 38, 34, {}, 12));
        const auto flat = GenerateMacroTerrain({}, [](double, double) { return 150.0; });
        Require(std::all_of(flat.cells.begin(), flat.cells.end(), [](const auto& cell)
            { return cell.kind == TerrainKind::Plain && cell.terrace == 0; }), "continuous flat DEM stays flat");
        CheckRoutes(GenerateTerrainPreview(flat, 0, 0, {}, 12));
        std::cout << "128 real DEM previews: " << largeCliffs << " tall cliff edges, " << gradingChanges
            << " changed height differences; default peak " << peak << " levels. Types:";
        for (const int count : types) std::cout << ' ' << count;
        std::cout << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << "Macro terrain failure, seed " << seed << ", region " << x << ',' << y << ": " << error.what() << '\n';
        return 1;
    }
}
