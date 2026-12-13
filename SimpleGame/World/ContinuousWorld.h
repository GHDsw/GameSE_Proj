#pragma once

#include "ModuleMap.h"
#include <filesystem>
#include <set>

namespace wuxia
{
class ContinuousWorld
{
public:
    using Cell = std::pair<std::int64_t, std::int64_t>;
    static constexpr int cellsPerDegree = 128;
    static constexpr std::array<Cell, 2> ferryShore{{{5141, 674}, {5144, 641}}};

    explicit ContinuousWorld(const std::filesystem::path& path);
    static Cell At(double latitude, double longitude);
    static std::pair<double, double> Geographic(Point point);
    std::optional<TerrainPlacement> TerrainAt(std::int64_t x, std::int64_t y) const;
    unsigned RoadsAt(Cell cell) const;
    bool HasRoadsInRegion(Cell region) const { return roadRegions_.count(region) != 0; }

private:
    static constexpr int posts = 64;
    using DemTile = std::array<std::int16_t, posts * posts>;
    struct Grade { std::int16_t level; std::uint16_t roads; };
    std::optional<double> ElevationAt(Cell cell) const;

    std::map<Cell, DemTile> tiles_;
    std::map<Cell, Grade> grades_;
    std::set<Cell> roadRegions_;
};
}
