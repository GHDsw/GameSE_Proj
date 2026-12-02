#include "../SimpleGame/World/MacroTerrain.h"
#include "../SimpleGame/World/WuyiMap.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>

namespace
{
using namespace wuxia;
struct Color { unsigned char red, green, blue; };
constexpr std::array<Color, 5> palette{{{89,133,87}, {122,133,74}, {138,115,82}, {69,110,112}, {140,125,115}}};

MacroTerrain Load(const char* filename)
{
    const world::WuyiMap dem(std::filesystem::path("SimpleGame/Assets") / filename);
    return GenerateMacroTerrain({}, [&](double x, double y)
    { return dem.Height(static_cast<float>(x), static_cast<float>(world::WuyiMap::extent - y)); });
}

template<class Pixel>
void WriteBitmap(const std::filesystem::path& filename, int side, Pixel pixel)
{
    std::ofstream output(filename, std::ios::binary);
    if (!output) throw std::runtime_error("cannot create survey bitmap");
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
    if (!output) throw std::runtime_error("incomplete survey bitmap");
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 8) throw std::invalid_argument("usage: SurveyDemExpansion output seed x y stride side height-range-metres");
        const std::filesystem::path output(argv[1]);
        const auto seed = std::stoull(argv[2]);
        const auto x0 = std::stoll(argv[3]), y0 = std::stoll(argv[4]);
        const auto spacing = std::stoll(argv[5]);
        const int side = std::stoi(argv[6]);
        const double displayHeight = std::stod(argv[7]);
        constexpr std::int64_t limit = std::int64_t{1} << 44;
        if (spacing < 1 || spacing > 4096 || side < 8 || side > 2048
            || x0 <= -limit || y0 <= -limit || x0 >= limit - side * spacing - 1 || y0 >= limit - side * spacing - 1
            || !std::isfinite(displayHeight) || displayHeight <= 0)
            throw std::invalid_argument("survey coordinates or dimensions outside supported range");
        std::filesystem::create_directories(output);
        const std::vector<MacroTerrain> library{Load("WuyiRegion.bin"), Load("HuangshanRegion.bin"), Load("HuaiPlainRegion.bin")};
        const auto source = MakeDemExpansionSource(library, seed);
        const auto narrow = Load("WuyiElevation.bin");
        MapSettings settings;
        settings.width = narrow.settings.width; settings.depth = narrow.settings.depth;
        auto map = GenerateTerrainPreview(narrow, 0, 0, settings, seed).map;
        const auto patchSpan = DemExpansionBlend(library);
        map.EnableExpansion(seed, source, patchSpan);
        const auto count = map.Modules().size();
        const auto started = std::chrono::steady_clock::now();
        const auto size = static_cast<std::size_t>(side) * side;
        std::vector<ModuleInstance> cells;
        std::vector<ExpansionTerrain> original;
        std::vector<bool> closed;
        cells.reserve(size); original.reserve(size); closed.reserve(size);
        std::array<std::size_t, 5> types{};
        std::size_t tall = 0, outsideTall = 0;
        std::int64_t low = (std::numeric_limits<std::int64_t>::max)(), high = 0, largest = 0;
        for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x)
        {
            const auto wx = x0 + x * spacing, wy = y0 + y * spacing;
            const auto cell = *map.PreviewCell(wx, wy);
            cells.push_back(cell); original.push_back(source(wx, wy));
            low = (std::min)(low, cell.heightLevel); high = (std::max)(high, cell.heightLevel);
            ++types[static_cast<std::size_t>(cell.terrain)];
            bool blocked = false;
            for (const auto d : {North, East})
            {
                const auto nx = wx + directionX[d], ny = wy + directionY[d];
                const auto neighbor = *map.PreviewCell(nx, ny);
                const auto difference = std::abs(cell.heightLevel - neighbor.heightLevel);
                largest = (std::max)(largest, difference);
                if (difference <= 1) continue;
                ++tall; blocked = true;
                if (wx < 0 || wy < 0 || wx >= settings.width || wy >= settings.depth
                    || nx < 0 || ny < 0 || nx >= settings.width || ny >= settings.depth) ++outsideTall;
            }
            closed.push_back(blocked);
        }
        if (map.Modules().size() != count) throw std::runtime_error("survey unexpectedly generated playable modules");
        const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started).count();
        const auto heightColor = [&](double level)
        {
            const auto value = static_cast<unsigned char>(std::clamp(level * heightStep / displayHeight, 0.0, 1.0) * 235 + 20);
            return Color{value,value,value};
        };
        WriteBitmap(output / "source-height.bmp", side, [&](std::size_t i) { return heightColor(original[i].level); });
        WriteBitmap(output / "world-height.bmp", side, [&](std::size_t i) { return heightColor(static_cast<double>(cells[i].heightLevel)); });
        WriteBitmap(output / "source-types.bmp", side, [&](std::size_t i) { return palette[static_cast<std::size_t>(original[i].terrain)]; });
        WriteBitmap(output / "world-types.bmp", side, [&](std::size_t i) { return palette[static_cast<std::size_t>(cells[i].terrain)]; });
        WriteBitmap(output / "tall-edges.bmp", side, [&](std::size_t i) { return closed[i] ? Color{220,60,48} : Color{30,36,40}; });
        std::ofstream report(output / "survey.json");
        report << "{\n  \"seed\": " << seed << ",\n  \"origin\": [" << x0 << ',' << y0
            << "],\n  \"strideModules\": " << spacing << ",\n  \"side\": " << side
            << ",\n  \"sampledWidthMeters\": " << side * spacing * moduleSize
            << ",\n  \"heightDisplayRangeMeters\": " << displayHeight
            << ",\n  \"patchSpanModules\": " << patchSpan
            << ",\n  \"sourceFiles\": [\"WuyiRegion.bin\",\"HuangshanRegion.bin\",\"HuaiPlainRegion.bin\"]"
            << ",\n  \"minHeightMeters\": " << low * heightStep << ",\n  \"maxHeightMeters\": " << high * heightStep
            << ",\n  \"tallEdges\": " << tall << ",\n  \"outsideTallEdges\": " << outsideTall
            << ",\n  \"largestStep\": " << largest << ",\n  \"samplingMilliseconds\": " << milliseconds
            << ",\n  \"terrainCountsPlainHillMountainGorgeCliff\": [";
        for (std::size_t i = 0; i < types.size(); ++i) report << (i ? "," : "") << types[i];
        report << "],\n  \"heightReference\": \"relative game metres, not original DEM altitude\","
            << "\n  \"imageOrientation\": \"north at top, east at right\"\n}\n";
        if (!report) throw std::runtime_error("cannot write survey report");
        std::cout << "DEM survey " << side << 'x' << side << " at (" << x0 << ',' << y0 << ") stride " << spacing
            << ": " << low * heightStep << ".." << high * heightStep << "m, tall edges " << tall
            << " (outside " << outsideTall << "), " << milliseconds << "ms.\n"
            << "Wrote height, terrain type, tall-edge bitmaps and survey.json to " << output.string() << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << "DEM survey failed: " << error.what() << '\n';
        return 1;
    }
}
