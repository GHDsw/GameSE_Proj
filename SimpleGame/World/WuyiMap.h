#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>
#include "WorldCoordinates.h"

namespace world
{
class WuyiMap
{
public:
    static constexpr int side = 257, spacing = 16, extent = (side - 1) * spacing;
    inline static constexpr WorldPosition village{1024, 1888}, pass{1392, 1512}, gate{1696, 872};
    inline static constexpr std::array trail{village, WorldPosition{1088, 1856}, WorldPosition{1168, 1816},
        WorldPosition{1224, 1712}, WorldPosition{1328, 1648}, pass, WorldPosition{1456, 1464},
        WorldPosition{1520, 1384}, WorldPosition{1544, 1232}, WorldPosition{1536, 1088},
        WorldPosition{1576, 976}, WorldPosition{1640, 936}, gate};
    // The water ribbon is authored along the DEM's valley floor for this prototype.
    inline static constexpr std::array river{WorldPosition{0, 1792}, WorldPosition{352, 1840},
        WorldPosition{640, 1912}, WorldPosition{880, 1976}, WorldPosition{1024, 2096},
        WorldPosition{1232, 2160}, WorldPosition{1408, 2288}, WorldPosition{1696, 2424},
        WorldPosition{1960, 2432}, WorldPosition{2144, 2376}, WorldPosition{2304, 2192},
        WorldPosition{2288, 2064}, WorldPosition{2296, 1928}, WorldPosition{2496, 1864},
        WorldPosition{2752, 1752}, WorldPosition{2944, 1664}, WorldPosition{3200, 1640},
        WorldPosition{3472, 1536}, WorldPosition{3728, 1416}, WorldPosition{4096, 1456}};

    explicit WuyiMap(const std::filesystem::path& path) : heights_(side * side)
    {
        std::ifstream input(path, std::ios::binary);
        std::array<unsigned char, 8> header{};
        constexpr std::array<unsigned char, 8> expected{'W', 'U', 'Y', '1', side % 256, side / 256, spacing, 0};
        if (!input.read(reinterpret_cast<char*>(header.data()), header.size()) || header != expected)
            throw std::runtime_error("Invalid or missing Wuyi elevation asset");
        for (auto& height : heights_)
        {
            unsigned char bytes[2];
            if (!input.read(reinterpret_cast<char*>(bytes), sizeof(bytes)))
                throw std::runtime_error("Incomplete Wuyi elevation asset");
            const int value = bytes[0] + bytes[1] * 256;
            height = value < 32768 ? value : value - 65536;
            if (height < -500 || height > 9000) throw std::runtime_error("Wuyi elevation outside supported range");
            highest_ = (std::max)(highest_, static_cast<float>(height));
        }
        if (input.peek() != std::char_traits<char>::eof()) throw std::runtime_error("Unexpected Wuyi elevation data");
    }

    static bool Contains(WorldPosition point)
    { return point.x >= 0 && point.x <= extent && point.z >= 0 && point.z <= extent; }

    float Height(float x, float z) const
    {
        x = std::clamp(x, 0.0f, static_cast<float>(extent));
        z = std::clamp(z, 0.0f, static_cast<float>(extent));
        const auto column = (std::min)(static_cast<int>(x) / spacing, side - 2);
        const auto row = (std::min)(static_cast<int>(z) / spacing, side - 2);
        const float tx = x / spacing - column, tz = z / spacing - row;
        const float a = Elevation(column, row), b = Elevation(column + 1, row);
        const float c = Elevation(column, row + 1), d = Elevation(column + 1, row + 1);
        return tx >= tz ? a + (b - a) * tx + (d - b) * tz : a + (d - c) * tx + (c - a) * tz;
    }

    float Height(WorldPosition point) const { return Height(static_cast<float>(point.x), static_cast<float>(point.z)); }

    bool GroundOccluded(float x, float z, float groundHeight) const
    {
        // Toward the quarter-view camera, x and z decrease together. At the same
        // screen position the sight line rises by the distance moved along either axis.
        constexpr float clearance = 2;
        const float rayStart = groundHeight + clearance;
        const float limit = (std::min)({x, z, highest_ - rayStart});
        if (limit <= 0) return false;
        const auto covered = [&](float distance)
        { return Height(x - distance, z - distance) > rayStart + distance; };
        // The ray is parallel to the diagonal inside each cell. Its height
        // difference from terrain is linear between the X/Z cell boundaries.
        for (const float axis : {x, z})
        {
            float distance = std::fmod(axis, static_cast<float>(spacing));
            if (distance == 0) distance = spacing;
            for (; distance < limit; distance += spacing)
                if (covered(distance)) return true;
        }
        return covered(limit);
    }

    template<std::size_t N>
    static float DistanceSquared(float x, float z, const std::array<WorldPosition, N>& line)
    {
        float nearest = static_cast<float>(extent * extent);
        for (std::size_t i = 1; i < N; ++i)
        {
            const float dx = static_cast<float>(line[i].x - line[i - 1].x), dz = static_cast<float>(line[i].z - line[i - 1].z);
            const float ax = x - static_cast<float>(line[i - 1].x), az = z - static_cast<float>(line[i - 1].z);
            const float t = std::clamp((ax * dx + az * dz) / (dx * dx + dz * dz), 0.0f, 1.0f);
            nearest = (std::min)(nearest, (ax - dx * t) * (ax - dx * t) + (az - dz * t) * (az - dz * t));
        }
        return nearest;
    }

private:
    float Elevation(int x, int z) const { return static_cast<float>(heights_[z * side + x]); }
    std::vector<int> heights_;
    float highest_ = -500;
};
}
