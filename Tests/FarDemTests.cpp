#include "../SimpleGame/World/MacroTerrain.h"
#include "../SimpleGame/World/WuyiMap.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
using namespace wuxia;
constexpr std::array<const char*, 3> files{{"WuyiRegion.bin", "HuangshanRegion.bin", "HuaiPlainRegion.bin"}};
void Require(bool result, const char* message)
{ if (!result) throw std::runtime_error(message); }

MacroTerrain Load(const char* name, bool mirror = false)
{
    const world::WuyiMap dem(std::filesystem::path("SimpleGame/Assets") / name);
    return GenerateMacroTerrain({}, [&](double x, double y)
    {
        const auto sx = static_cast<float>(mirror ? world::WuyiMap::extent - x : x);
        return dem.Height(sx, static_cast<float>(world::WuyiMap::extent - y));
    });
}

bool SameCell(const ModuleInstance& a, const ModuleInstance& b)
{
    return a.x == b.x && a.y == b.y && a.heightLevel == b.heightLevel
        && a.terrain == b.terrain && a.rotation == b.rotation && a.templateId == b.templateId
        && a.decorationSeed == b.decorationSeed && a.ports == b.ports;
}

std::size_t CheckGeneratedChunk(ModuleMap& map, ModuleMap& reverse, const ExpansionSource& source,
    std::int64_t x0, std::int64_t y0)
{
    const auto count = map.Modules().size();
    std::array<ModuleInstance, 64> predicted{};
    for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x)
        predicted[y * 8 + x] = *map.PreviewCell(x0 + x, y0 + y);
    Require(map.Modules().size() == count, "far preview must not generate gameplay modules");
    map.PrepareExpansionBlock(x0, y0, 8);
    map.PrepareExpansionBlock(x0 + 8, y0, 8);
    reverse.PrepareExpansionBlock(x0 + 8, y0, 8);
    reverse.PrepareExpansionBlock(x0, y0, 8);
    std::size_t crossed = 0;
    for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x)
    {
        const auto index = *map.IndexAt(x0 + x, y0 + y);
        const auto& cell = map.Modules()[index];
        Require(SameCell(cell, predicted[y * 8 + x])
            && SameCell(cell, reverse.Modules()[*reverse.IndexAt(cell.x, cell.y)]),
            "far chunk must match its preview and be independent of generation order");
        const auto expectedHeight = std::llround(source(cell.x, cell.y).level) * heightStep;
        const auto center = map.Center(index);
        const auto ground = map.Sample(center);
        Require(ground && ground->elevation == expectedHeight,
            "actual collision surface must retain the quantized DEM height at distant coordinates");
        for (const auto d : {North, East})
        {
            const auto next = *map.Neighbor(index, d);
            const auto target = map.Center(next);
            const auto seam = map.Seam(index, d);
            const auto reached = map.Move(center, {target.x - center.x, target.y - center.y});
            const bool arrived = std::hypot(reached.x - target.x, reached.y - target.y) < 0.001;
            Require(arrived == (seam != SeamKind::Closed),
                "far movement must agree with open ramps and closed cliffs without changing their height");
            if (arrived) ++crossed;
            if (seam == SeamKind::Ramp)
            {
                const auto edge = map.Sample(map.Edge(index, d), 0);
                Require(edge && std::abs(edge->elevation - (map.Level(index) + map.Level(next)) * 0.5) < 1e-6,
                    "distant ramps must interpolate the two real module heights");
            }
        }
    }
    const auto prepared = map.Modules().size();
    map.PrepareExpansionBlock(x0, y0, 8);
    Require(map.Modules().size() == prepared, "distant revisits must reuse the same modules");
    return crossed;
}
}

int main(int argc, char** argv)
{
    std::uint64_t seed = 0;
    std::int64_t currentX = 0, currentY = 0;
    try
    {
        const std::vector<MacroTerrain> library{Load(files[0]), Load(files[1]), Load(files[2])};
        const auto span = static_cast<std::int64_t>(DemExpansionBlend(library));
        std::array<std::vector<MacroTerrain>, 3> mirrored;
        for (std::size_t i = 0; i < mirrored.size(); ++i)
        {
            mirrored[i] = library;
            mirrored[i][i] = Load(files[i], true);
            // Preserve amplitude and patch layout: a changed world height then
            // demonstrates input shape influence, rather than a changed span.
            Require(DemExpansionBlend(mirrored[i]) == static_cast<double>(span),
                "DEM reflection must preserve the shared patch span");
        }
        const auto narrow = Load("WuyiElevation.bin");
        MapSettings settings;
        settings.width = settings.depth = 64;
        const auto initial = GenerateTerrainPreview(narrow, 0, 0, settings, 20261116).map;
        std::ofstream report;
        if (argc > 1)
        {
            std::filesystem::create_directories(argv[1]);
            report.open(std::filesystem::path(argv[1]) / "far-dem-report.txt");
            Require(static_cast<bool>(report), "cannot create far DEM report");
            report << "Input DEMs: WuyiRegion.bin, HuangshanRegion.bin, HuaiPlainRegion.bin\n"
                << "Expansion uses transformed DEM templates, not original geographic coordinates.\n"
                << "Distances are signed module coordinates * 32m, not source DEM distances.\n"
                << "Each row tests an 8x8 survey, an actual 8x8 chunk, and north/east movement.\n"
                << "seed | module x,y | axis distance km | continuous height range m | mirrored continuous changes Wuyi/Huangshan/Huai | mirrored whole-level changes Wuyi/Huangshan/Huai | open crossings\n";
        }
        std::size_t points = 0, regions = 0, crossings = 0;
        for (const std::uint64_t runSeed : {std::uint64_t{0}, std::uint64_t{20261116}, std::uint64_t{20261202}})
        {
            seed = runSeed;
            const auto source = MakeDemExpansionSource(library, seed);
            std::array<ExpansionSource, 3> changed;
            for (std::size_t i = 0; i < changed.size(); ++i) changed[i] = MakeDemExpansionSource(mirrored[i], seed);
            for (const std::int64_t distance : {span * 16, span * 128, span * 1024})
            {
                std::array<std::size_t, 3> contributes{};
                std::array<std::size_t, 3> levelContributes{};
                for (const auto& signs : {std::pair{1,1}, std::pair{-1,1}, std::pair{1,-1}, std::pair{-1,-1}})
                {
                    currentX = signs.first * distance; currentY = signs.second * distance;
                    auto map = initial, reverse = initial;
                    map.EnableExpansion(seed, source, static_cast<double>(span));
                    reverse.EnableExpansion(seed, source, static_cast<double>(span));
                    const auto count = map.Modules().size();
                    std::array<std::size_t, 3> localChanges{};
                    std::array<std::size_t, 3> localLevelChanges{};
                    double low = (std::numeric_limits<double>::infinity)(), high = 0;
                    for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x)
                    {
                        const auto wx = currentX + x * span / 8, wy = currentY + y * span / 8;
                        const auto terrain = source(wx, wy);
                        const auto cell = *map.PreviewCell(wx, wy);
                        Require(std::isfinite(terrain.level) && terrain.level >= 0
                            && cell.heightLevel == std::llround(terrain.level) && cell.terrain == terrain.terrain,
                            "far preview must directly use the DEM field without origin-boundary residue");
                        low = (std::min)(low, terrain.level); high = (std::max)(high, terrain.level);
                        for (std::size_t i = 0; i < changed.size(); ++i)
                        {
                            const double altered = changed[i](wx, wy).level;
                            localChanges[i] += std::abs(altered - terrain.level) > 1e-5;
                            localLevelChanges[i] += std::llround(altered) != cell.heightLevel;
                        }
                        ++points;
                    }
                    Require(map.Modules().size() == count, "far survey must not allocate world chunks");
                    for (std::size_t i = 0; i < contributes.size(); ++i)
                    {
                        contributes[i] += localChanges[i];
                        levelContributes[i] += localLevelChanges[i];
                    }
                    const auto open = CheckGeneratedChunk(map, reverse, source, currentX - 4, currentY - 4);
                    crossings += open;
                    ++regions;
                    if (report)
                    {
                        report << seed << " | " << currentX << ',' << currentY << " | " << distance * moduleSize / 1000
                            << " | " << low * heightStep << ".." << high * heightStep << " | ";
                        for (const auto countChanged : localChanges) report << countChanged << ' ';
                        report << "| ";
                        for (const auto levelsChanged : localLevelChanges) report << levelsChanged << ' ';
                        report << "| " << open << '\n';
                    }
                }
                Require(std::all_of(contributes.begin(), contributes.end(), [](std::size_t count) { return count > 0; }),
                    "each actual DEM must influence distant terrain shape at every tested distance and seed");
                Require(std::all_of(levelContributes.begin(), levelContributes.end(), [](std::size_t count) { return count > 0; }),
                    "each DEM must change whole gameplay height levels, not just sub-level floating-point values");
            }
        }
        if (report.is_open())
        {
            report << "PASS: " << regions << " regions, " << points << " DEM shape samples, " << crossings
                << " traversable crossings; preview, collision and generation-order checks passed.\n";
            report.flush();
            Require(static_cast<bool>(report), "incomplete far DEM report");
        }
        std::cout << "Far DEM: " << regions << " regions, " << points << " shape samples, " << crossings
            << " actual open-edge crossings; 3 seeds, 4 quadrants, axis distances " << span * 16 * moduleSize / 1000
            << ".." << span * 1024 * moduleSize / 1000 << "km. All 3 DEM shapes contribute.\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << "Far DEM failure, seed " << seed << ", module " << currentX << ',' << currentY << ": " << error.what() << '\n';
        return 1;
    }
}
