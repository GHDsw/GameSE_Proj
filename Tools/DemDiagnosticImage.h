#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace demtools
{
struct Color { unsigned char red, green, blue; };

template<class Pixel>
void WriteBitmap(const std::filesystem::path& filename, int side, Pixel pixel)
{
    std::ofstream output(filename, std::ios::binary);
    if (!output) throw std::runtime_error("cannot create DEM diagnostic bitmap");
    const auto word = [&](std::uint32_t value, int bytes)
    { for (int i = 0; i < bytes; ++i) output.put(static_cast<char>((value >> (i * 8)) & 255)); };
    const auto stride = (side * 3 + 3) & ~3;
    output.write("BM", 2);
    word(54 + stride * side, 4); word(0, 4); word(54, 4);
    word(40, 4); word(side, 4); word(side, 4); word(1, 2); word(24, 2);
    word(0, 4); word(stride * side, 4); word(0, 4); word(0, 4); word(0, 4); word(0, 4);
    for (int y = 0; y < side; ++y)
    {
        for (int x = 0; x < side; ++x)
        {
            const auto color = pixel(static_cast<std::size_t>(y) * side + x);
            output.put(static_cast<char>(color.blue));
            output.put(static_cast<char>(color.green));
            output.put(static_cast<char>(color.red));
        }
        for (int i = side * 3; i < stride; ++i) output.put(0);
    }
    if (!output) throw std::runtime_error("incomplete DEM diagnostic bitmap");
}
}
