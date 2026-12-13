#include "ContinuousWorld.h"
#include "VillageMap.h"

#include <cmath>
#include <fstream>
#include <stdexcept>

namespace wuxia
{
namespace
{
constexpr int west = 70, south = 15;

template<class T>
void Read(std::istream& input, T& value)
{
    if (!input.read(reinterpret_cast<char*>(&value), sizeof(value)))
        throw std::runtime_error("incomplete continuous world asset");
}

std::int64_t DivideFloor(std::int64_t position, int size)
{
    return position / size - (position % size < 0);
}
}

ContinuousWorld::ContinuousWorld(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot read ContinuousWorld.bin");
    std::array<char, 4> type{};
    std::uint16_t postCount{}, cellCount{};
    std::uint32_t tiles{}, grades{};
    Read(input, type);
    Read(input, postCount);
    Read(input, cellCount);
    Read(input, tiles);
    Read(input, grades);
    constexpr auto headerBytes = 16;
    if (type != std::array{'C', 'W', 'X', '1'} || postCount != posts || cellCount != cellsPerDegree
        || tiles == 0 || grades == 0 || std::filesystem::file_size(path) != headerBytes
            + static_cast<std::uint64_t>(tiles) * (4 + sizeof(DemTile)) + static_cast<std::uint64_t>(grades) * 8)
        throw std::runtime_error("invalid continuous world asset");

    for (std::uint32_t i = 0; i < tiles; ++i)
    {
        std::int16_t x{}, y{};
        Read(input, x);
        Read(input, y);
        Read(input, tiles_.try_emplace({x, y}).first->second);
    }
    for (std::uint32_t i = 0; i < grades; ++i)
    {
        std::int16_t x{}, y{};
        Grade grade{};
        Read(input, x);
        Read(input, y);
        Read(input, grade.level);
        Read(input, grade.roads);
        grades_.emplace(Cell{x, y}, grade);
        if (grade.roads) roadRegions_.emplace(VillageRegionAt(x), VillageRegionAt(y));
    }
}

ContinuousWorld::Cell ContinuousWorld::At(double latitude, double longitude)
{
    return {static_cast<std::int64_t>(std::floor((longitude - west) * cellsPerDegree)),
        static_cast<std::int64_t>(std::floor((latitude - south) * cellsPerDegree))};
}

std::pair<double, double> ContinuousWorld::Geographic(Point point)
{
    return {west + point.x / (moduleSize * cellsPerDegree), south + point.y / (moduleSize * cellsPerDegree)};
}

std::optional<double> ContinuousWorld::ElevationAt(Cell cell) const
{
    const double x = (cell.first + 0.5) * posts / cellsPerDegree - 0.5;
    const double y = (cell.second + 0.5) * posts / cellsPerDegree - 0.5;
    const auto left = static_cast<std::int64_t>(std::floor(x)), bottom = static_cast<std::int64_t>(std::floor(y));
    double weighted = 0, total = 0;
    bool relief = false;
    for (int dy = 0; dy <= 1; ++dy)
        for (int dx = 0; dx <= 1; ++dx)
        {
            const auto ix = left + dx, iy = bottom + dy;
            const auto tx = DivideFloor(ix, posts), ty = DivideFloor(iy, posts);
            const auto tile = tiles_.find({tx, ty});
            if (tile == tiles_.end()) continue;
            const auto value = tile->second[(iy - ty * posts) * posts + ix - tx * posts];
            const double weight = (1 - std::abs(ix - x)) * (1 - std::abs(iy - y));
            weighted += value * weight;
            total += weight;
            relief |= value != 0 && weight > 0;
        }
    if (!relief || total <= 0) return {};
    return weighted / total;
}

std::optional<TerrainPlacement> ContinuousWorld::TerrainAt(std::int64_t x, std::int64_t y) const
{
    const auto grade = grades_.find({x, y});
    const auto elevation = ElevationAt({x, y});
    if (!elevation && grade == grades_.end()) return {};
    const auto level = grade == grades_.end() ? std::llround(*elevation / 30) : grade->second.level;
    const auto relief = elevation.value_or(0);
    const auto terrain = relief > 1700 ? TerrainKind::Mountain : relief > 450 ? TerrainKind::Hill : TerrainKind::Plain;
    return TerrainPlacement{level, 0, terrain};
}

unsigned ContinuousWorld::RoadsAt(Cell cell) const
{
    const auto it = grades_.find(cell);
    return it == grades_.end() ? 0 : it->second.roads;
}
}
