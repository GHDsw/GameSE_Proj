#include "../SimpleGame/World/MacroTerrain.h"
#include "../SimpleGame/World/WuyiMap.h"
#include "DemDiagnosticImage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <string>
#include <vector>

namespace
{
using namespace wuxia;
constexpr int side = 256;
constexpr std::size_t size = side * side;
using Field = std::vector<double>;
struct Shape
{
    double low = 0, high = 0;
    Field normalized;
    std::vector<bool> upper, lower;
};

Shape Analyze(const Field& values)
{
    const auto extrema = std::minmax_element(values.begin(), values.end());
    Shape result;
    result.low = *extrema.first; result.high = *extrema.second;
    for (const double value : values)
        result.normalized.push_back(result.high > result.low ? (value - result.low) / (result.high - result.low) : 0);
    std::vector<std::size_t> order(values.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) { return values[a] < values[b]; });
    result.upper.resize(values.size()); result.lower.resize(values.size());
    const auto count = values.size() * 15 / 100;
    for (std::size_t i = 0; i < count; ++i)
    {
        result.lower[order[i]] = true;
        result.upper[order[order.size() - 1 - i]] = true;
    }
    return result;
}

struct Comparison { double correlation, error, upperOverlap, lowerOverlap; };
Comparison Compare(const Shape& a, const Shape& b)
{
    const auto count = a.normalized.size();
    const double meanA = std::accumulate(a.normalized.begin(), a.normalized.end(), 0.0) / count;
    const double meanB = std::accumulate(b.normalized.begin(), b.normalized.end(), 0.0) / count;
    double covariance = 0, varianceA = 0, varianceB = 0, error = 0, upper = 0, lower = 0, selected = 0;
    for (std::size_t i = 0; i < count; ++i)
    {
        const double da = a.normalized[i] - meanA, db = b.normalized[i] - meanB;
        covariance += da * db; varianceA += da * da; varianceB += db * db;
        const double difference = a.normalized[i] - b.normalized[i];
        error += difference * difference;
        upper += a.upper[i] && b.upper[i]; lower += a.lower[i] && b.lower[i]; selected += a.upper[i];
    }
    const double correlation = varianceA > 0 && varianceB > 0 ? covariance / std::sqrt(varianceA * varianceB)
        : varianceA == 0 && varianceB == 0 ? 1 : 0;
    return {correlation, std::sqrt(error / count), selected ? upper / selected : 0, selected ? lower / selected : 0};
}

double Sample(const Field& values, int width, int depth, double x, double y)
{
    x = std::clamp(x, 0.0, static_cast<double>(width - 1));
    y = std::clamp(y, 0.0, static_cast<double>(depth - 1));
    const int ix = (std::min)(static_cast<int>(x), width - 2), iy = (std::min)(static_cast<int>(y), depth - 2);
    const double tx = x - ix, ty = y - iy;
    const auto at = [&](int dx, int dy) { return values[static_cast<std::size_t>(iy + dy) * width + ix + dx]; };
    return ((1 - tx) * at(0,0) + tx * at(1,0)) * (1 - ty)
        + ((1 - tx) * at(0,1) + tx * at(1,1)) * ty;
}

void CheckMetrics()
{
    Field slope(size), raised(size), inverted(size);
    for (std::size_t i = 0; i < size; ++i) { slope[i] = static_cast<double>(i); raised[i] = slope[i] * 7 + 200; inverted[i] = -slope[i]; }
    const auto a = Analyze(slope), b = Analyze(raised), c = Analyze(inverted);
    const auto equal = Compare(a,b), reversed = Compare(a,c);
    if (std::abs(equal.correlation - 1) > 1e-10 || equal.error > 1e-10
        || equal.upperOverlap != 1 || equal.lowerOverlap != 1
        || std::abs(reversed.correlation + 1) > 1e-10 || reversed.upperOverlap != 0 || reversed.lowerOverlap != 0)
        throw std::runtime_error("shape metric oracle failed");
    const auto flat = Compare(Analyze(Field(size, 100)), Analyze(Field(size, 200)));
    if (flat.correlation != 1 || flat.error != 0) throw std::runtime_error("flat metric oracle failed");
}

void CompareAsset(const char* name, const std::filesystem::path& output)
{
    const world::WuyiMap dem(std::filesystem::path("SimpleGame/Assets") / (std::string(name) + ".bin"));
    const auto macro = GenerateMacroTerrain({}, [&](double x, double y)
    { return dem.Height(static_cast<float>(x), static_cast<float>(world::WuyiMap::extent - y)); });
    const auto prepared = PrepareDemTemplate(macro);
    Field raw, target;
    for (const auto& cell : macro.cells) { raw.push_back(cell.rawHeight); target.push_back(cell.targetHeight); }
    std::array<Field, 5> stages;
    for (auto& stage : stages) stage.reserve(size);
    const double spacing = moduleSize * macro.settings.horizontalScale;
    for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x)
    {
        const double wx = (x + 0.5) * world::WuyiMap::extent / side, wy = (y + 0.5) * world::WuyiMap::extent / side;
        const double mx = wx / spacing - 0.5, my = wy / spacing - 0.5;
        stages[0].push_back(dem.Height(static_cast<float>(wx), static_cast<float>(world::WuyiMap::extent - wy)));
        stages[1].push_back(Sample(raw, macro.settings.width, macro.settings.depth, mx, my));
        stages[2].push_back(Sample(target, macro.settings.width, macro.settings.depth, mx, my));
        const double level = Sample(prepared.levels, prepared.width, prepared.depth, mx, my);
        stages[3].push_back(level * heightStep);
        stages[4].push_back(std::llround(level) * heightStep);
    }
    const auto directory = output / name;
    std::filesystem::create_directories(directory);
    const std::array<const char*, 5> names{{"01-source", "02-macro-raw", "03-target", "04-filtered", "05-isolated-quantized"}};
    std::array<Shape, 5> shapes;
    for (std::size_t i = 0; i < shapes.size(); ++i) shapes[i] = Analyze(stages[i]);
    const auto gray = [](double value)
    {
        const auto tone = static_cast<unsigned char>(std::clamp(value, 0.0, 1.0) * 255);
        return demtools::Color{tone,tone,tone};
    };
    for (std::size_t i = 0; i < shapes.size(); ++i)
        demtools::WriteBitmap(directory / (std::string(names[i]) + ".bmp"), side,
            [&](std::size_t p) { return gray(shapes[i].normalized[p]); });
    demtools::WriteBitmap(directory / "06-shape-change.bmp", side, [&](std::size_t p)
    { return gray(std::abs(shapes[3].normalized[p] - shapes[0].normalized[p])); });
    // Target and filtered height use the same target scale for amplitude comparison.
    for (const std::size_t i : {std::size_t{2},std::size_t{3}})
        demtools::WriteBitmap(directory / (std::string(names[i]) + "-shared-scale.bmp"), side, [&](std::size_t p)
        { return gray((stages[i][p] - shapes[2].low) / (shapes[2].high - shapes[2].low)); });
    std::ofstream report(directory / "comparison.txt");
    report << std::fixed << std::setprecision(6)
        << "DEM: " << name << ".bin\n"
        << "Same regional domain and pixel centres: 256x256. North at top, east at right.\n"
        << "Source here means the imported 257x257 asset, not the original full GLO-30 GeoTIFF.\n"
        << "01/02 use source metres. 03/04/05 use compressed game metres.\n"
        << "Shape images normalize each stage separately; use the numeric range and shared-scale images to assess height loss.\n"
        << "05 isolates 3m rounding after template interpolation. It is not the mixed/rotated expansion world.\n"
        << "High/low zone overlap compares equal-sized top/bottom 15% height masks; it does not identify geological ridges or river valleys.\n"
        << "Ties are broken by raster index; overlap becomes less informative for flat or quantized plateaus.\n"
        << "stage | min | max | range | source correlation | source normalized RMSE | source high-zone overlap | source low-zone overlap | previous-stage correlation\n";
    for (std::size_t i = 0; i < shapes.size(); ++i)
    {
        const auto comparison = Compare(shapes[0], shapes[i]);
        const auto previous = Compare(shapes[i ? i - 1 : 0], shapes[i]);
        report << names[i] << " | " << shapes[i].low << " | " << shapes[i].high << " | " << shapes[i].high - shapes[i].low
            << " | " << comparison.correlation << " | " << comparison.error << " | " << comparison.upperOverlap
            << " | " << comparison.lowerOverlap << " | " << previous.correlation << '\n';
    }
    const double retention = (shapes[3].high - shapes[3].low) / (shapes[2].high - shapes[2].low);
    report << "Filtered/target range ratio: " << retention << '\n';
    report.flush();
    if (!report) throw std::runtime_error("cannot write shape comparison report");
    std::cout << name << ": source/target correlation " << Compare(shapes[0],shapes[2]).correlation
        << ", source/filtered " << Compare(shapes[0],shapes[3]).correlation << ", filtered/target range " << retention << '\n';
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 2) throw std::invalid_argument("usage: CompareDemShape output-directory");
        CheckMetrics();
        for (const auto name : {"WuyiRegion", "HuangshanRegion", "HuaiPlainRegion"}) CompareAsset(name, argv[1]);
    }
    catch (const std::exception& error)
    { std::cerr << "DEM shape comparison failed: " << error.what() << '\n'; return 1; }
}
