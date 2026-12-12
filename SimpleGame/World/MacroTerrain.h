#pragma once

#include "ModuleMap.h"
#include <functional>

namespace wuxia
{
struct MacroSettings
{
    int width = 64, depth = 64;
    double horizontalScale = 2, verticalScale = 0.28, compression = 0.35, smoothing = 0.55;
    std::optional<double> datum;
};
struct MacroCell
{
    double rawHeight = 0, targetHeight = 0, slope = 0;
    std::int64_t terrace = 0;
    TerrainKind kind = TerrainKind::Plain;
};
struct MacroTerrain
{
    MacroSettings settings;
    double minimum = 0, maximum = 0, datum = 0;
    std::vector<MacroCell> cells;
};
using ElevationSource = std::function<double(double, double)>;
MacroTerrain GenerateMacroTerrain(MacroSettings settings, const ElevationSource& elevation);
double SyntheticElevation(double x, double y);
ExpansionSource MakeDemExpansionSource(const MacroTerrain& terrain, std::uint64_t seed);
double DemExpansionBlend(const MacroTerrain& terrain);
ExpansionSource MakeDemExpansionSource(const std::vector<MacroTerrain>& terrains, std::uint64_t seed);
double DemExpansionBlend(const std::vector<MacroTerrain>& terrains);

// The actual filtered template used by expansion, exposed for stage diagnostics.
struct DemTemplate
{
    int width = 0, depth = 0;
    std::vector<double> levels;
};
DemTemplate PrepareDemTemplate(const MacroTerrain& terrain);

struct TerrainPreview
{
    ModuleMap map;
    int x = 0, y = 0;
    std::vector<std::vector<std::size_t>> routes;
};
TerrainPreview GenerateTerrainPreview(const MacroTerrain& terrain, int x, int y, MapSettings settings,
    std::uint64_t seed, const std::vector<std::size_t>& waypoints = {});
}
