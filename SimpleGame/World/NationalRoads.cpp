#include "NationalRoads.h"

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace wuxia
{
std::vector<std::size_t> CityConnections(CityId city)
{
    std::vector<std::size_t> connections;
    for (std::size_t i = 0; i < std::size(cityRoads); ++i)
        if (cityRoads[i].first == city || cityRoads[i].second == city) connections.push_back(i);
    return connections;
}

std::vector<std::size_t> RoadWaypoints(int width, int depth)
{
    return {static_cast<std::size_t>(4 * width + width / 2),
        static_cast<std::size_t>((depth - 4) * width + width / 2)};
}

MacroTerrain LoadRoadTerrain(const std::filesystem::path& asset, std::size_t road)
{
    constexpr std::size_t side = 65, byteCount = side * side * 2, headerSize = 8;
    constexpr auto expectedRoads = std::size(cityRoads);
    if (road >= expectedRoads) throw std::out_of_range("unknown road corridor");
    if (std::filesystem::file_size(asset) != headerSize + expectedRoads * byteCount)
        throw std::runtime_error("incorrect road DEM size");
    std::ifstream input(asset, std::ios::binary);
    std::array<unsigned char, headerSize> header{};
    const std::array<unsigned char, headerSize> expected{
        'R','D','E','1',side,0,expectedRoads % 256,expectedRoads / 256};
    if (!input.read(reinterpret_cast<char*>(header.data()), header.size()) || header != expected)
        throw std::runtime_error("incorrect road DEM format");
    std::array<unsigned char, byteCount> values{};
    input.seekg(static_cast<std::streamoff>(headerSize + road * byteCount));
    if (!input.read(reinterpret_cast<char*>(values.data()), values.size()))
        throw std::runtime_error("incomplete road DEM");
    const auto read = [&](int x, int y)
    {
        const auto index = (static_cast<std::size_t>(y) * side + x) * 2;
        const int value = values[index] + 256 * values[index + 1];
        return value < 32768 ? value : value - 65536;
    };
    MacroSettings settings;
    // One DEM sample per cell edge, matching the northward strip from endpoint one to endpoint two.
    const auto metresPerSample = moduleSize * settings.horizontalScale;
    return GenerateMacroTerrain(settings, [&](double x, double y)
    {
        const double u = std::clamp(x / metresPerSample, 0.0, static_cast<double>(side - 1));
        const double v = std::clamp(y / metresPerSample, 0.0, static_cast<double>(side - 1));
        const int a = (std::min)(static_cast<int>(u), static_cast<int>(side - 2));
        const int b = (std::min)(static_cast<int>(v), static_cast<int>(side - 2));
        const double fx = u - a, fy = v - b;
        return (1 - fy) * ((1 - fx) * read(a,b) + fx * read(a + 1,b)) +
            fy * ((1 - fx) * read(a,b + 1) + fx * read(a + 1,b + 1));
    });
}
}
