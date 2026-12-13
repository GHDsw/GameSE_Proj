#include "../SimpleGame/World/CityLayout.h"
#include "../SimpleGame/World/MacroTerrain.h"
#include "../SimpleGame/World/NationalRoads.h"
#include "../SimpleGame/World/VillageMap.h"
#include "../SimpleGame/World/WuyiMap.h"
#include "../SimpleGame/World/WudangSites.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace wuxia;
void Require(bool result, const char* message) { if (!result) throw std::runtime_error(message); }
void CheckExpandedVillages()
{
    MapSettings settings;
    settings.width = settings.depth = 4;
    const auto makeMap = [&](bool cliff)
    {
        auto map = ModuleMap::FromTerrain(settings, std::vector<TerrainPlacement>(16), 0, 17);
        map.EnableExpansion(17, [cliff](std::int64_t x, std::int64_t)
        {
            return cliff && x == -112 ? ExpansionTerrain{20, TerrainKind::Cliff} : ExpansionTerrain{};
        }, 1);
        return map;
    };
    Require(VillageRegionAt(-1) == -1 && VillageRegionAt(-16) == -1 && VillageRegionAt(-17) == -2,
        "village regions divide signed coordinates by floor");
    for (const bool cliff : {false, true})
    {
        auto map = makeMap(cliff);
        VillageMap world;
        PrepareExpandedVillage(world, map, 17, -8, -8);
        PrepareExpandedVillage(world, map, 17, -7, -8);
        Require(world.villages.size() == 2, "both distant regions have accessible plots");
        const auto& west = world.villages[0];
        const auto& east = world.villages[1];
        world.affinity.RecordPlayerKill(west.residents[3].villager.id);
        Require(world.affinity.Evaluate(east.residents[3].villager.id).surroundings == (cliff ? 0 : -45),
            "trade ties require a real walking route even when two villages are nearby");

        auto reversedMap = makeMap(cliff);
        VillageMap reversed;
        PrepareExpandedVillage(reversed, reversedMap, 17, -7, -8);
        PrepareExpandedVillage(reversed, reversedMap, 17, -8, -8);
        Require(reversed.villages.size() == 2, "reversing discovery keeps both village sites");
        for (std::size_t i = 0; i < world.villages.size(); ++i)
        {
            const auto& a = world.villages[i];
            const auto& b = reversed.villages[1 - i];
            const auto p = map.Center(a.center), q = reversedMap.Center(b.center);
            Require(p.x == q.x && p.y == q.y, "region site is independent of discovery order");
            for (const auto& resident : a.residents)
            {
                const auto ground = map.Sample(resident.position);
                Require(ground && world.occupiedPlots[ground->module] && ground->elevation == resident.elevation,
                    "distant residents stand on the generated terrain");
            }
        }
        const auto count = map.Modules().size();
        PrepareExpandedVillage(world, map, 17, -8, -8);
        Require(world.villages.size() == 2 && map.Modules().size() == count
            && world.affinity.Evaluate(west.residents[3].villager.id).personal == AffinitySystem::killedByPlayer,
            "revisiting a region does not reset residents or duplicate village plots");
    }
    auto borderMap = makeMap(false);
    auto borderVillages = GenerateVillages(borderMap, 17, {0});
    PrepareExpandedVillage(borderVillages, borderMap, 17, -1, 0);
    Require(borderVillages.villages.size() == 2, "expansion adds a village beside the starting terrain");
    borderVillages.affinity.RecordPlayerKill(borderVillages.villages.front().residents[3].villager.id);
    Require(borderVillages.affinity.Evaluate(borderVillages.villages.back().residents[3].villager.id).surroundings == -45,
        "trade links work across the initial DEM border");
    std::cout << "Expanded villages: signed regions, discovery-order terrain, border trade, cliff blocks and revisits passed.\n";
}
void CheckVillages(const ModuleMap& map, std::uint64_t seed)
{
    const auto first = GenerateVillages(map, seed);
    const auto second = GenerateVillages(map, seed);
    Require(first.villages.size() == 3 && second.villages.size() == first.villages.size(),
        "the full DEM supports three deterministic village sites");
    std::vector<bool> occupied(map.InitialCount());
    for (std::size_t i = 0; i < first.villages.size(); ++i)
    {
        const auto& village = first.villages[i];
        Require(village.center == second.villages[i].center && village.plots == second.villages[i].plots
            && village.plots.size() >= 2, "village site and connected plots are reproducible");
        for (const auto plot : village.plots)
        {
            Require(!occupied[plot] && map.Level(plot) == map.Level(village.center), "plots are flat and do not overlap");
            occupied[plot] = true;
            const auto from = map.Center(village.center), to = map.Center(plot);
            const auto reached = map.Move(from, {to.x - from.x, to.y - from.y});
            Require(std::hypot(reached.x - to.x, reached.y - to.y) < 0.001, "each plot is reachable from the village center");
        }
        for (const auto& resident : village.residents)
        {
            const auto ground = map.Sample(resident.position);
            Require(ground && ground->elevation == resident.elevation && occupied[ground->module]
                && ground->ramp < 0, "resident stands on free, level village ground");
        }
    }
    Require(first.occupiedPlots == occupied, "building occupancy matches village plot data");
    const auto fixed = GenerateVillages(map, seed + 1, {first.villages.back().center});
    Require(fixed.villages.front().center == first.villages.back().center,
        "authored anchors are placed first and remain fixed across village seeds");
    std::cout << "Villages: 3 stable sites, 24 residents and one verified fixed-site placement.\n";
}
void CheckPreparedTemplate()
{
    MacroTerrain terrain;
    terrain.settings.width = terrain.settings.depth = 11;
    terrain.cells.resize(121);
    for (auto& cell : terrain.cells) cell.targetHeight = 150;
    const auto flat = PrepareDemTemplate(terrain);
    Require(flat.width == 11 && flat.depth == 11
        && std::all_of(flat.levels.begin(), flat.levels.end(), [](double value) { return value == 0; }),
        "prepared constant DEM removes its baseline without creating terrain detail");
    for (auto& cell : terrain.cells) cell.targetHeight = 0;
    terrain.cells[5 * 11 + 5].targetHeight = 243;
    const auto peak = PrepareDemTemplate(terrain);
    Require(peak.levels[5 * 11 + 5] == 1 && peak.levels[0] == 0,
        "9x9 filter spreads an isolated 243m interior peak over 81 samples before 3m level conversion");
    terrain.cells[5 * 11 + 5].targetHeight = 0;
    terrain.cells[0].targetHeight = 243;
    Require(PrepareDemTemplate(terrain).levels[0] == 25,
        "exposed preparation preserves the game's clamped boundary filter");
}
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
void CheckExpansion(ModuleMap map, const MacroTerrain& terrain)
{
    const auto original = map.Modules();
    const auto sampleSeed = 20261116;
    auto reverse = map;
    const auto source = MakeDemExpansionSource(terrain,sampleSeed);
    map.EnableExpansion(sampleSeed,source,DemExpansionBlend(terrain));
    reverse.EnableExpansion(sampleSeed,source,DemExpansionBlend(terrain));
    const std::array<std::pair<std::int64_t, std::int64_t>, 8> blocks{{
        {64,32}, {72,32}, {-8,32}, {-16,32}, {32,64}, {32,72}, {32,-8}, {32,-16}}};
    for (const auto& [x, y] : blocks) map.PrepareExpansionBlock(x,y,8);
    for (auto block = blocks.rbegin(); block != blocks.rend(); ++block)
        reverse.PrepareExpansionBlock(block->first,block->second,8);
    const auto count = map.Modules().size();
    const auto predicted=map.PreviewCell(1024,-1024);
    Require(predicted && map.Modules().size()==count,"atlas samples outside terrain without creating gameplay cells");
    map.PrepareExpansionBlock(1024,-1024,8);
    const auto actual=map.Modules()[*map.IndexAt(1024,-1024)];
    Require(actual.heightLevel==predicted->heightLevel && actual.terrain==predicted->terrain
        && actual.decorationSeed==predicted->decorationSeed,"atlas prediction matches generated terrain");
    const auto afterPreviewGeneration=map.Modules().size();
    for (const auto& [x, y] : blocks)
    {
        map.PrepareExpansionBlock(x,y,8);
        for (int dy = 0; dy < 8; ++dy) for (int dx = 0; dx < 8; ++dx)
        {
            const auto i = map.IndexAt(x + dx,y + dy), j = reverse.IndexAt(x + dx,y + dy);
            Require(i && j, "expansion block is populated");
            const auto& a = map.Modules()[*i];
            const auto& b = reverse.Modules()[*j];
            Require(a.heightLevel == b.heightLevel && a.rotation == b.rotation && a.decorationSeed == b.decorationSeed,
                "outside terrain is independent of generation order");
        }
    }
    Require(map.Modules().size() == afterPreviewGeneration, "revisited chunks do not duplicate modules");
    Require(map.Validate(), "expansion preserves original layout validity");
    for (std::size_t i = 0; i < original.size(); ++i)
        Require(original[i].heightLevel == map.Modules()[i].heightLevel && original[i].ports == map.Modules()[i].ports
            && original[i].decorationSeed == map.Modules()[i].decorationSeed, "original modules remain unchanged");
    for (const auto d : {North, East, South, West})
    {
        const auto x = d == West ? 0 : d == East ? 63 : 32;
        const auto y = d == South ? 0 : d == North ? 63 : 32;
        const auto start = *map.IndexAt(x,y);
        Require(map.Seam(start,d) == SeamKind::Flat, "DEM border continues at the same height");
        const auto from = map.Center(start);
        const auto across = map.Move(from,{directionX[d] * moduleSize * 12, directionY[d] * moduleSize * 12});
        const auto ground = map.Sample(across);
        Require(ground && ground->module >= map.InitialCount()
            && std::hypot(across.x - from.x, across.y - from.y) > moduleSize * 11,
            "swept movement crosses the DEM border and a second chunk seam");
        const auto back = map.Move(across,{from.x - across.x, from.y - across.y});
        Require(std::hypot(back.x - from.x, back.y - from.y) < 0.001,"backtracking to the DEM remains traversable");
    }
    const auto altered = [&]
    {
        auto copy = terrain;
        for (auto& cell : copy.cells) cell.targetHeight = cell.targetHeight * 0.35 + cell.rawHeight * 0.2;
        return MakeDemExpansionSource(copy,sampleSeed);
    }();
    const auto otherSeed = MakeDemExpansionSource(terrain,sampleSeed+1);
    bool demChanges = false, seedChanges = false, varied = false;
    const auto first = source(1024,1024).level;
    for (std::int64_t x = 900; x < 1160; x += 7)
    {
        const auto value = source(x,1024).level;
        Require(std::isfinite(value) && value >= 0 && std::abs(source(x+1,1024).level-value)<1,
            "blended DEM patch has finite heights and traversable slopes");
        demChanges |= std::abs(value-altered(x,1024).level)>0.01;
        seedChanges |= std::abs(value-otherSeed(x,1024).level)>0.01;
        varied |= std::abs(value-first)>1;
    }
    Require(demChanges && seedChanges && varied, "far terrain responds to DEM relief and seeded patch transforms");
    const auto far = static_cast<std::int64_t>(std::ceil(DemExpansionBlend(terrain))) + 2048;
    for (const auto& block : {std::pair{far,far}, std::pair{-far,-far}})
    {
        map.PrepareExpansionBlock(block.first,block.second,8);
        reverse.PrepareExpansionBlock(block.first,block.second,8);
        for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x)
        {
            const auto cx=block.first+x, cy=block.second+y;
            const auto a=*map.IndexAt(cx,cy), b=*reverse.IndexAt(cx,cy);
            Require(map.Modules()[a].heightLevel==reverse.Modules()[b].heightLevel
                && map.Modules()[a].heightLevel==std::llround(source(cx,cy).level),
                "far chunks use DEM patch field and regenerate consistently");
        }
    }
    std::cout << "Expansion: four borders, two chunks per direction, deterministic revisits.\n";
}
void CheckTemplateLibrary(ModuleMap map, const std::vector<MacroTerrain>& library)
{
    constexpr std::uint64_t seed = 20261116;
    const auto source = MakeDemExpansionSource(library,seed);
    const auto span = static_cast<std::int64_t>(DemExpansionBlend(library));
    std::vector<ExpansionSource> omitted;
    for (std::size_t i=0; i<library.size(); ++i)
    {
        auto changed=library;
        for (auto& cell : changed[i].cells) cell.targetHeight=0;
        omitted.push_back(MakeDemExpansionSource(changed,seed));
    }
    std::vector<bool> contributes(library.size());
    double low=1e9,high=-1e9;
    // Include lattice joins, negative coordinates and corners between four patches.
    for (std::int64_t y=-4; y<=4; ++y) for (std::int64_t x=-4; x<=4; ++x)
        for (const int offset : {-1,0,1})
        {
            const auto px=x*span+offset, py=y*span-offset;
            const auto height=source(px,py).level;
            low=(std::min)(low,height); high=(std::max)(high,height);
            Require(std::isfinite(height) && height>=0
                && std::abs(height-source(px+1,py).level)<1
                && std::abs(height-source(px,py+1).level)<1, "mixed DEM seams preserve valid walkable slopes");
            for (std::size_t i=0; i<library.size(); ++i)
                contributes[i] = contributes[i] || std::abs(omitted[i](px,py).level-height)>0.01;
        }
    Require(std::all_of(contributes.begin(),contributes.end(),[](bool value){return value;})
        && high-low>20, "all three real DEM templates contribute distinct low and high terrain");
    std::array<int, 5> landforms{};
    for (std::int64_t y = -4; y <= 4; ++y) for (std::int64_t x = -4; x <= 4; ++x)
        for (int dy = 0; dy < 4; ++dy) for (int dx = 0; dx < 4; ++dx)
            ++landforms[static_cast<std::size_t>(source(x * span + dx * span / 4, y * span + dy * span / 4).terrain)];
    Require(landforms[static_cast<std::size_t>(TerrainKind::Plain)] > 0
        && landforms[static_cast<std::size_t>(TerrainKind::Hill)] > 0
        && landforms[static_cast<std::size_t>(TerrainKind::Mountain)] > 0,
        "wide DEM landforms retain plains, hills and mountains despite gentle local slopes");
    for (const std::int64_t period : {std::int64_t{64}, std::int64_t{256}, span})
    {
        int different = 0;
        for (std::int64_t i = 0; i < 64; ++i)
        {
            const auto x = -span * 3 + i * span / 8, y = span * 2 + i * 17;
            different += std::abs(source(x, y).level - source(x + period, y).level) > 0.001;
        }
        Require(different > 48, "DEM expansion does not exactly repeat at old tile or patch periods");
    }
    auto reverse=map;
    map.EnableExpansion(seed,source,static_cast<double>(span));
    reverse.EnableExpansion(seed,source,static_cast<double>(span));
    const std::array<std::pair<std::int64_t,std::int64_t>,4> blocks{{
        {span*2,span*2},{-span*2,span*2},{span*2,-span*2},{-span*2,-span*2}}};
    for (const auto& [x,y] : blocks) map.PrepareExpansionBlock(x,y,8);
    for (auto i=blocks.rbegin(); i!=blocks.rend(); ++i) reverse.PrepareExpansionBlock(i->first,i->second,8);
    for (const auto& [x,y] : blocks)
        for (int dy=0; dy<8; ++dy) for (int dx=0; dx<8; ++dx)
        {
            const auto a=*map.IndexAt(x+dx,y+dy),b=*reverse.IndexAt(x+dx,y+dy);
            Require(map.Modules()[a].heightLevel==reverse.Modules()[b].heightLevel
                && map.Modules()[a].decorationSeed==reverse.Modules()[b].decorationSeed,
                "mixed DEM chunks reproduce independent of preparation order");
            const auto from=map.Center(a);
            const auto to=map.Move(from,{moduleSize*0.20,0});
            Require(std::abs(to.x-from.x-moduleSize*0.20)<0.001,"mixed DEM combat platforms allow free movement");
        }
    std::cout << "DEM library: all " << library.size() << " sources contribute; sampled relief "
        << low << " to " << high << " levels; patch joins and revisits passed.\n";
}

void CheckBoundaryTransition()
{
    MapSettings settings;
    settings.width = settings.depth = 9;
    std::vector<TerrainPlacement> cells;
    for (int y = 0; y < settings.depth; ++y) for (int x = 0; x < settings.width; ++x)
    {
        const auto level = (std::min)(y, settings.depth - 1 - y);
        unsigned ramps = 0;
        if (y > 0) ramps |= Port(South);
        if (y + 1 < settings.depth) ramps |= Port(North);
        cells.push_back({level, ramps, level > 2 ? TerrainKind::Mountain : TerrainKind::Hill});
    }
    auto map = ModuleMap::FromTerrain(settings, cells, 0, 42);
    map.EnableExpansion(42, [](std::int64_t, std::int64_t) { return ExpansionTerrain{}; }, 256);
    for (int y = 0; y < settings.depth; ++y)
        Require(map.PreviewCell(9, y)->heightLevel == cells[y * 9 + 8].level,
            "the first outside row retains every original boundary height");
    std::int64_t low = 100, high = 0;
    for (int y = 0; y < settings.depth; ++y)
    {
        const auto level = map.PreviewCell(9 + 64, y)->heightLevel;
        low = (std::min)(low, level); high = (std::max)(high, level);
    }
    Require(high - low <= 1, "small boundary ridges do not extrude into long parallel walls");
    Require(map.PreviewCell(9 + 64, 4)->terrain == TerrainKind::Plain,
        "local boundary labels do not dominate the whole elevation transition");
    for (const auto& p : {std::pair{-64, -64}, std::pair{72, -64}, std::pair{-64, 72}, std::pair{72, 72}})
    {
        const auto level = map.PreviewCell(p.first, p.second)->heightLevel;
        Require(std::abs(level - map.PreviewCell(p.first + 1, p.second)->heightLevel) <= 1
            && std::abs(level - map.PreviewCell(p.first, p.second + 1)->heightLevel) <= 1,
            "boundary smoothing remains continuous around all four corners");
    }
    Require(map.PreviewCell(9 + 300, 4)->heightLevel == 0,
        "outside the transition, the DEM field fully replaces the starting boundary");
    std::cout << "Boundary transition: exact first row, decaying ridge detail and four smooth corners.\n";
}

void CheckStreamedRoutes(const ModuleMap& initial, const std::vector<MacroTerrain>& library)
{
    const auto span = static_cast<std::int64_t>(DemExpansionBlend(library));
    std::size_t steps = 0;
    for (const std::uint64_t seed : {std::uint64_t{0}, std::uint64_t{20261116}})
    {
        const auto source = MakeDemExpansionSource(library, seed);
        for (const auto& origin : {std::pair{span * 2 - 24, span * 2 - 24},
            std::pair{-span * 2 - 24, span * 2 - 24}, std::pair{-span * 2 - 24, -span * 2 - 24}})
        {
            auto map = initial;
            map.EnableExpansion(seed, source, static_cast<double>(span));
            auto x = origin.first, y = origin.second;
            const auto prepare = [&]
            {
                const auto chunkX = x / 8 - (x % 8 < 0 ? 1 : 0);
                const auto chunkY = y / 8 - (y % 8 < 0 ? 1 : 0);
                map.PrepareExpansionBlock(chunkX * 8, chunkY * 8, 8);
            };
            prepare();
            const auto start = map.Center(*map.IndexAt(x, y));
            auto position = start;
            for (const auto d : {East, North, West, South}) for (int step = 0; step < 48; ++step)
            {
                x += directionX[d]; y += directionY[d];
                prepare();
                const auto target = map.Center(*map.IndexAt(x, y));
                position = map.Move(position, {target.x - position.x, target.y - position.y});
                Require(std::hypot(position.x - target.x, position.y - target.y) < 0.001,
                    "streamed walking crosses signed chunk and DEM patch seams without being blocked");
                ++steps;
            }
            Require(std::hypot(position.x - start.x, position.y - start.y) < 0.001,
                "streamed walking returns to the same world position");
        }
    }
    std::cout << "Streamed routes: " << steps << " module crossings (" << steps * moduleSize / 1000
        << "km), 2 seeds and 3 signed patch-corner routes.\n";
}
}

wuxia::CompoundLayout CheckCompounds(wuxia::TerrainPreview& preview, const std::vector<std::size_t>& anchors,
    const std::vector<wuxia::CompoundProfile>& profiles)
{
    using namespace wuxia;
    auto& map = preview.map;
    const auto& route = preview.routes.front();
    const auto layout = PlaceCompounds(map, route, anchors, profiles);
    std::vector<bool> visited(map.InitialCount());
    for (std::size_t i = 0; i < anchors.size(); ++i)
    {
        const auto [gate, direction] = layout.sites[i];
        const auto entrance = map.Edge(gate, direction, 5.5);
        const auto roadNeighbor = map.Neighbor(gate, direction);
        Require(gate != anchors[i] && roadNeighbor && *roadNeighbor != anchors[i] &&
            std::find(route.begin(), route.end(), *roadNeighbor) != route.end() && map.Sample(entrance),
            "fast travel arrives on the road side of a separate gate plot");
        std::vector<std::size_t> queue{gate};
        visited[gate] = true;
        bool hasHall = false, joinedCourts = false;
        for (std::size_t n = 0; n < queue.size(); ++n)
        {
            const auto cell = queue[n];
            const auto& plot = layout.plots.at(cell);
            const auto& plan = GetCompoundPlotPlan(profiles[i].style, plot.use);
            const auto* footprints = map.CompoundFootprints(cell);
            Require(plot.site == i && footprints && footprints->size() == plan.buildings.size(),
                "each plot belongs to one compound and every building has collision");
            for (const auto& rect : *footprints)
                Require(!map.Sample({(rect.left + rect.right) * 0.5, (rect.bottom + rect.top) * 0.5}),
                    "ordinary buildings cannot be entered");
            hasHall |= plot.use == CompoundUse::Hall;
            for (int d = North; d <= West; ++d)
            {
                if (!(plot.links & Port(d))) continue;
                const auto next = map.Neighbor(cell, d);
                Require(next && map.Seam(cell, d) != SeamKind::Closed &&
                    (layout.plots.at(*next).links & Port(Opposite(d))), "internal paths are reciprocal and walkable");
                const auto a = map.Center(cell), b = map.Center(*next);
                const auto reached = map.Move(a, {b.x - a.x, b.y - a.y});
                Require(std::hypot(reached.x - b.x, reached.y - b.y) < 0.001, "can walk along each internal link");
                joinedCourts |= map.Seam(cell, d) == SeamKind::Flat && IsCompoundCourt(plot.use)
                    && IsCompoundCourt(layout.plots.at(*next).use);
                if (!visited[*next]) { visited[*next] = true; queue.push_back(*next); }
            }
        }
        std::cout << "Compound at (" << map.Modules()[anchors[i]].x << ',' << map.Modules()[anchors[i]].y
            << "): " << queue.size() << '/' << profiles[i].plotCount << " walkable plots.\n";
        Require(queue.size() == profiles[i].plotCount && visited[anchors[i]] && hasHall,
            "gate reaches the full terrain compound including its fixed court and main hall");
        if (profiles[i].style == CompoundStyle::Shaolin)
        {
            bool hasRoomForLevelCourt = false;
            for (int d = North; d <= West; ++d)
                if (map.Seam(anchors[i], d) == SeamKind::Flat && map.Neighbor(anchors[i], d) != gate)
                    hasRoomForLevelCourt = true;
            Require(!hasRoomForLevelCourt || joinedCourts, "Shaolin joins its training courts across an available level edge");
            std::cout << "Shaolin courts: " << (joinedCourts ? "shared level" : "separate terraces") << ".\n";
        }
    }
    Require(map.Validate(), "compound collision preserves map connectivity");
    return layout;
}

int main()
{
    std::uint64_t seed = 0;
    int x = 38, y = 34;
    try
    {
        CheckPreparedTemplate();
        CheckBoundaryTransition();
        CheckExpandedVillages();
        const world::WuyiMap wudang("SimpleGame/Assets/WudangElevation.bin");
        const auto wudangTerrain = GenerateMacroTerrain({}, [&](double wx, double wy)
        { return wudang.Height(static_cast<float>(wx), static_cast<float>(world::WuyiMap::extent - wy)); });
        Require(wudangTerrain.maximum - wudangTerrain.minimum > 1000,
            "the baked Wudang region retains mountain relief on the game sampling grid");
        MapSettings wudangSettings;
        wudangSettings.width = wudangTerrain.settings.width;
        wudangSettings.depth = wudangTerrain.settings.depth;
        const auto sites = WudangSiteCells(wudangSettings.width, wudangSettings.depth);
        auto wudangPreview = GenerateTerrainPreview(wudangTerrain, 0, 0, wudangSettings, 20261116, sites);
        CheckRoutes(wudangPreview);
        const auto wudangLayout = CheckCompounds(wudangPreview, sites, CompoundProfiles(wudangSites));
        std::vector<std::size_t> wudangPlots;
        for (const auto& entry : wudangLayout.plots) wudangPlots.push_back(entry.first);
        const auto villages = GenerateVillages(wudangPreview.map, 20261116, {}, wudangPlots);
        Require(villages.villages.size() == 3, "Wudang supports villages around the reserved landmarks");
        const auto& route = wudangPreview.routes.front();
        Require(sites == std::vector<std::size_t>{49 * 64 + 52, 21 * 64 + 17, 10 * 64 + 11}
            && route.front() == sites.front() && route.back() == sites.back()
            && std::find(route.begin(), route.end(), sites[1]) != route.end(),
            "Wudang's real coordinates map to the correct east/north cells in approach order");
        Require(std::none_of(wudangPlots.begin(), wudangPlots.end(), [&](auto cell) { return villages.occupiedPlots[cell]; }),
            "procedurally generated villages respect fixed landmark land reservations");
        const auto alternate = GenerateTerrainPreview(wudangTerrain, 0, 0, wudangSettings, 42, sites);
        Require(alternate.routes.front() == route && alternate.map.Start() == wudangPreview.map.Start(),
            "fixed landmark positions and approach route are seed independent");
        Require(!wudangPreview.map.PreviewCell(64, 32), "the Wudang map ends at the baked crop");
        const world::WuyiMap jianghu("SimpleGame/Assets/JianghuElevation.bin");
        const auto jianghuTerrain = GenerateMacroTerrain({}, [&](double wx, double wy)
        { return jianghu.Height(static_cast<float>(wx), static_cast<float>(world::WuyiMap::extent - wy)); });
        const auto strongholds = JianghuSiteCells(64, 64);
        Require(strongholds == std::vector<std::size_t>{34 * 64 + 5, 29 * 64 + 12, 56 * 64 + 19,
            59 * 64 + 30, 27 * 64 + 53, 3 * 64 + 43, 1 * 64 + 21},
            "regional landmarks retain their fixed east and north ordering");
        const auto regionalProfiles = CompoundProfiles(jianghuSites);
        std::vector<std::size_t> plotBudgets;
        for (const auto& profile : regionalProfiles) plotBudgets.push_back(profile.plotCount);
        Require(plotBudgets == std::vector<std::size_t>{13, 13, 13, 5, 13, 9, 9},
            "major, regional and local sites have consistently ranked plot budgets");
        const auto regionalWaypoints = JianghuRoadWaypoints(64, 64);
        auto province = GenerateTerrainPreview(jianghuTerrain, 0, 0, wudangSettings, 20261116, regionalWaypoints);
        CheckRoutes(province);
        const auto provinceLayout = CheckCompounds(province, strongholds, regionalProfiles);
        std::vector<std::size_t> provincePlots;
        for (const auto& entry : provinceLayout.plots) provincePlots.push_back(entry.first);
        for (const auto& site : citySites)
            if (HasJianghuEntrance(site)) provincePlots.push_back(JianghuCityCell(site, 64, 64));
        const auto& villageRoad = province.routes.front();
        const auto settlements = GenerateVillages(province.map, 20261116, {}, provincePlots, villageRoad, regionalWaypoints);
        const auto repeat = GenerateVillages(province.map, 20261116, {}, provincePlots, villageRoad, regionalWaypoints);
        Require(std::none_of(provincePlots.begin(), provincePlots.end(), [&](auto cell) { return settlements.occupiedPlots[cell]; }),
            "villages avoid all compound plots");
        Require(settlements.villages.size() >= 4 && settlements.villages.size() == repeat.villages.size(),
            "the regional corridor supports deterministic villages beyond the pilot leg");
        std::set<std::size_t> roadside(villageRoad.begin(), villageRoad.end());
        for (int distance = 0; distance < 2; ++distance)
        {
            auto nextRoadside = roadside;
            for (const auto cell : roadside)
                for (int d = North; d <= West; ++d)
                    if (province.map.Seam(cell, d) != SeamKind::Closed) nextRoadside.insert(*province.map.Neighbor(cell, d));
            roadside = std::move(nextRoadside);
        }
        for (std::size_t i = 0; i < settlements.villages.size(); ++i)
        {
            const auto& village = settlements.villages[i];
            Require(roadside.count(village.center) && village.center == repeat.villages[i].center &&
                village.kind == repeat.villages[i].kind && village.kind != VillageKind::Unspecified,
                "every village has a reproducible location and terrain role within a short walk of the road");
        }
        std::cout << "Regional road: " << villageRoad.size() << " tiles, " << settlements.villages.size() << " villages.\n";
        const auto roads = BuildSettlementRoads(province.map, province.routes.front(), settlements);
        std::vector<bool> linked(roads.size());
        std::vector<std::size_t> queue{strongholds.front()};
        linked[queue.front()] = true;
        for (std::size_t i = 0; i < queue.size(); ++i)
            for (int d = North; d <= West; ++d)
                if (roads[queue[i]] & Port(d))
                {
                    const auto next = province.map.Neighbor(queue[i], d);
                    Require(next && (roads[*next] & Port(Opposite(d))) && province.map.Seam(queue[i], d) != SeamKind::Closed,
                        "road tiles use reciprocal traversable connections");
                    const auto startPoint = province.map.Center(queue[i]), endPoint = province.map.Center(*next);
                    const auto moved = province.map.Move(startPoint, {endPoint.x - startPoint.x, endPoint.y - startPoint.y});
                    Require(std::hypot(moved.x - endPoint.x, moved.y - endPoint.y) < 0.001,
                        "the walkable ground matches a road tile connection");
                    if (!linked[*next]) { linked[*next] = true; queue.push_back(*next); }
                }
        for (const auto cell : strongholds) Require(linked[cell], "all fixed factions share the road network");
        for (const auto& village : settlements.villages) Require(linked[village.center], "all villages connect to the road network");
        static_assert(std::size(citySites) == 115);
        for (const auto& site : citySites)
        {
            if (HasJianghuEntrance(site))
                Require(linked[JianghuCityCell(site, 64, 64)], "each regional city center connects to the regional road");
            const world::WuyiMap cityDem(std::filesystem::path("SimpleGame/Assets/FactionTerrain") / (std::string(site.asset) + ".bin"));
            const auto cityTerrain = GenerateMacroTerrain({}, [&](double wx, double wy)
            { return cityDem.Height(static_cast<float>(wx), static_cast<float>(world::WuyiMap::extent - wy)); });
            const auto cityPoints = CityWaypoints(site, 64, 64);
            auto cityPreview = GenerateTerrainPreview(cityTerrain, 0, 0, wudangSettings, 20261116, cityPoints);
            const auto factions = CityFactions(site);
            const std::vector<std::size_t> anchors(cityPoints.end() - factions.size(), cityPoints.end());
            const auto cityCompounds = CheckCompounds(cityPreview, anchors, CompoundProfiles(factions));
            const auto city = PlaceCity(site, cityPreview.map, cityCompounds);
            const auto plannedArea = static_cast<std::size_t>((2 * site.halfWidth + 1) * (2 * site.halfDepth + 1));
            Require(city.plots.size() >= plannedArea / 2 && cityCompounds.sites.size() == factions.size(),
                "city layouts have wards and their authored number of faction compounds");
            Require(city.plots.at(city.gate).use == CityUse::SouthGate && city.plots.at(city.market).use == CityUse::Market
                && cityPreview.map.Sample(cityPreview.map.Edge(city.gate, South, 5.5)), "gate spawn and market are inside the city");
            for (const auto& [cell, plot] : city.plots)
            {
                Require(!cityCompounds.plots.count(cell), "urban plots do not overwrite faction compounds");
                for (int d = North; d <= West; ++d)
                    if (plot.streets & Port(d))
                        Require(cityPreview.map.Seam(cell, d) != SeamKind::Closed &&
                            (city.plots.at(*cityPreview.map.Neighbor(cell, d)).streets & Port(Opposite(d))),
                            "city avenues use bidirectional walkable seams");
            }
            Require(cityPreview.map.Validate(), "city buildings preserve passable roads, gate and faction connections");
            std::cout << site.asset << ": " << city.plots.size() << " urban plots.\n";
        }
        std::set<CityId> reachableCities{CityId::kaifeng};
        std::vector<CityId> cityQueue{CityId::kaifeng};
        for (std::size_t i = 0; i < cityQueue.size(); ++i)
            for (const auto road : CityConnections(cityQueue[i]))
            {
                const auto next = OtherCity(cityRoads[road], cityQueue[i]);
                if (reachableCities.insert(next).second) cityQueue.push_back(next);
            }
        Require(reachableCities.size() == std::size(citySites), "all cities are reachable from Kaifeng");
        std::size_t ferries = 0, roadVillages = 0, inhabitedCorridors = 0;
        for (std::size_t i = 0; i < std::size(cityRoads); ++i)
        {
            const auto& road = cityRoads[i];
            ferries += road.kind == CityRoadKind::Ferry;
            const auto terrain = LoadRoadTerrain("SimpleGame/Assets/NationalRoadElevation.bin", i);
            const auto ends = RoadWaypoints(64, 64);
            const auto preview = GenerateTerrainPreview(terrain, 0, 0, wudangSettings, 20261116, ends);
            const auto& corridor = preview.routes.front();
            Require(corridor.front() == ends.front() && corridor.back() == ends.back() &&
                preview.map.Sample(preview.map.Center(ends.front())) && preview.map.Sample(preview.map.Center(ends.back())),
                "each road DEM generates a walkable corridor with matching endpoints");
            const auto settlementsOnRoad =
                GenerateVillages(preview.map, RoadVillageSeed(road, 20261116), {}, {}, corridor, ends);
            roadVillages += settlementsOnRoad.villages.size();
            inhabitedCorridors += !settlementsOnRoad.villages.empty();
            const auto corridorRoads = BuildSettlementRoads(preview.map, corridor, settlementsOnRoad);
            std::vector<bool> connected(corridorRoads.size());
            std::vector<std::size_t> walk{ends.front()};
            connected[ends.front()] = true;
            for (std::size_t step = 0; step < walk.size(); ++step)
                for (int d = North; d <= West; ++d)
                    if (corridorRoads[walk[step]] & Port(d))
                    {
                        const auto to = preview.map.Neighbor(walk[step], d);
                        Require(to && preview.map.Seam(walk[step], d) != SeamKind::Closed
                            && (corridorRoads[*to] & Port(Opposite(d))), "road and branch masks respect the terrain");
                        if (!connected[*to]) { connected[*to] = true; walk.push_back(*to); }
                    }
            Require(connected[ends.back()], "the visible road reaches the opposite city");
            for (const auto& village : settlementsOnRoad.villages)
                Require(connected[village.center] && village.kind != VillageKind::Unspecified &&
                    village.center != ends.front() && village.center != ends.back(), "villages are linked from the road");
        }
        Require(ferries == 1, "one mainland-to-Hainan ferry connection");
        Require(inhabitedCorridors > reachableCities.size() / 2, "road village generation applies broadly across China");
        std::cout << "National roads: " << reachableCities.size() << " cities, " << std::size(cityRoads)
            << " links, " << roadVillages << " villages across " << inhabitedCorridors << " corridors.\n";
        std::set<std::string_view> factionIds;
        for (const auto& site : factionSites)
        {
            Require(factionIds.insert(site.id).second, "faction IDs are unique");
            const world::WuyiMap localDem(std::filesystem::path("SimpleGame/Assets/FactionTerrain") / (std::string(site.id) + ".bin"));
            const auto localTerrain = GenerateMacroTerrain({}, [&](double wx, double wy)
            { return localDem.Height(static_cast<float>(wx), static_cast<float>(world::WuyiMap::extent - wy)); });
            const auto localRoute = LocalFactionWaypoints(wudangSettings.width, wudangSettings.depth);
            auto local = GenerateTerrainPreview(localTerrain, 0, 0, wudangSettings, 20261116, localRoute);
            const auto placement = CheckCompounds(local, {localRoute.back()}, {site.profile});
            const auto [gate, entrance] = placement.sites.front();
            Require(local.map.Sample(local.map.Edge(gate, entrance, 5.5)).has_value(), "each faction spawn is walkable");
        }
        Require(factionIds.size() == 47, "every requested faction has a baked local terrain and a walkable site");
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
        CheckVillages(full.map, 20261116);
        CheckVillages(GenerateTerrainPreview(terrain, 0, 0, fullSettings, 42).map, 42);
        CheckExpansion(full.map, terrain);
        const world::WuyiMap regional("SimpleGame/Assets/WuyiRegion.bin");
        const auto regionalTerrain = GenerateMacroTerrain({}, [&](double x0,double y0)
        {
            return regional.Height(static_cast<float>(x0),static_cast<float>(world::WuyiMap::extent-y0));
        });
        Require(regionalTerrain.maximum-regionalTerrain.minimum>1500, "regional DEM includes broad mountain relief");
        CheckExpansion(full.map,regionalTerrain);
        std::vector<MacroTerrain> library{regionalTerrain};
        for (const auto filename : {"HuangshanRegion.bin","HuaiPlainRegion.bin"})
        {
            const world::WuyiMap input(std::filesystem::path("SimpleGame/Assets")/filename);
            library.push_back(GenerateMacroTerrain({},[&](double x0,double y0)
            {return input.Height(static_cast<float>(x0),static_cast<float>(world::WuyiMap::extent-y0));}));
        }
        Require(library[1].maximum-library[1].minimum>1000 && library[2].maximum-library[2].minimum<400,
            "library contains a mountain DEM and a lower-relief plain DEM");
        CheckTemplateLibrary(full.map,library);
        CheckStreamedRoutes(full.map, library);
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
