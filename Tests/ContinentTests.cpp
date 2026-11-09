#include "../SimpleGame/World/ContinentHydrology.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>

namespace
{
int failures = 0;
void Check(bool value, const char* message)
{ if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }
world::GridCoordinate FindLand(const world::ContinentField& field)
{
    for (std::int64_t z = -2; z <= 2; ++z) for (std::int64_t x = -2; x <= 2; ++x)
        if (field.Describe({x, z}).present) return {x, z};
    Check(false, "fixture contains a continent"); return {};
}
void TestFields()
{
    for (std::uint64_t seed : {world::kWorldSeed, std::uint64_t{42}, std::uint64_t{987654321}})
    {
        const world::ContinentField field(seed), reverse(seed);
        int occupied = 0, empty = 0, islands = 0, shifted = 0;
        double minimumRadius = 1e9, maximumRadius = 0;
        for (std::int64_t z = -3; z <= 3; ++z) for (std::int64_t x = -3; x <= 3; ++x)
        {
            const auto descriptor = field.Describe({x, z});
            if (descriptor.present) ++occupied; else ++empty;
            islands += descriptor.islands;
            if (std::abs(descriptor.offsetX) > 14000 || std::abs(descriptor.offsetZ) > 14000) ++shifted;
            const double support = (std::max)((std::max)(descriptor.radiusX, descriptor.radiusZ) * 1.2 + 10000, 205000 * descriptor.sizeScale);
            Check(support + std::abs(descriptor.offsetX) < world::kContinentAnalysisRadius
                && support + std::abs(descriptor.offsetZ) < world::kContinentAnalysisRadius, "jitter respects analytic finite support bound");
            minimumRadius = (std::min)(minimumRadius, descriptor.radiusX);
            maximumRadius = (std::max)(maximumRadius, descriptor.radiusX);
            world::WorldPosition center;
            Check(descriptor.TryCenter(center), "continent center representable");
            if (descriptor.present) Check(field.Sample(center).land, "candidate center is land without an origin special case");
            // Check every side of the analysis envelope, including rotated islands.
            const auto bx = x * world::kContinentSlotMeters, bz = z * world::kContinentSlotMeters;
            for (std::int64_t t = -world::kContinentAnalysisRadius; t <= world::kContinentAnalysisRadius; t += 4096)
                for (const auto point : { world::WorldPosition{bx + t, bz - world::kContinentAnalysisRadius},
                    world::WorldPosition{bx + t, bz + world::kContinentAnalysisRadius},
                    world::WorldPosition{bx - world::kContinentAnalysisRadius, bz + t},
                    world::WorldPosition{bx + world::kContinentAnalysisRadius, bz + t} })
                    Check(!field.Sample(point).land && field.Sample(point).height < 0, "analysis envelope has genuine ocean collar");
        }
        Check(occupied > 0 && empty > 0 && islands > 0 && maximumRadius - minimumRadius > 10000,
            "layout has variable continent sizes, islands and empty sea regions");
        Check(shifted > 5, "size-dependent offsets move multiple groups beyond former small jitter");
        for (int i = 0; i < 1200; ++i)
        {
            const world::WorldPosition point{ i * 7919LL - 4000000, i * 3571LL - 2000000 };
            const auto first = field.Sample(point);
            // Different request order and descriptor eviction cannot change samples.
            for (int j = 0; j < 130; ++j) reverse.Describe({j, -j});
            const auto second = reverse.Sample(point);
            Check(first.height == second.height && first.continentId == second.continentId
                && first.coastDistance == second.coastDistance, "request order and descriptor eviction preserve geometry");
            Check(std::isfinite(first.height) && first.height >= -180 && first.height < 1200, "height finite and bounded");
            Check(first.land == (first.height > 0), "land mask and height share a single coastline");
        }
        for (const auto edge : { -world::kContinentSlotMeters / 2, world::kContinentSlotMeters / 2 })
            for (std::int64_t t = -300000; t <= 300000; t += 7919)
            {
                Check(field.Sample({edge - 1, t}).height == field.Sample({edge + 1, t}).height, "X slot seam remains ocean and continuous");
                Check(field.Sample({t, edge - 1}).height == field.Sample({t, edge + 1}).height, "Z slot seam remains ocean and continuous");
            }
        for (const auto point : {world::WorldPosition{9000000000000LL, -9000000000000LL},
            world::WorldPosition{(std::numeric_limits<std::int64_t>::min)(), (std::numeric_limits<std::int64_t>::max)()}})
            Check(std::isfinite(field.Sample(point).height), "extreme global coordinates use bounded local math");
    }
}
void TestDomain()
{
    const world::ContinentField field;
    const auto slot = FindLand(field);
    world::HydrologyDomain domain;
    Check(world::TryBuildContinentDomain(field, slot, 2048, domain), "whole continent input builds before visiting coast");
    Check(domain.width == 241 && domain.height == 241 && domain.cellMeters == 2048, "domain dimensions and global lattice exact");
    const auto result = world::BuildHydrology(domain);
    Check(result.status == world::HydrologyStatus::Ready, "whole continent drainage requires no boundary expansion");
    if (result.status != world::HydrologyStatus::Ready) return;
    std::size_t land = 0;
    for (std::size_t i = 0; i < result.cells.size(); ++i)
    {
        const auto& cell = result.cells[i];
        if (cell.groundHeight <= 0) continue;
        ++land;
        Check(cell.outlet < result.cells.size() && result.cells[cell.outlet].boundary == world::HydrologyBoundary::SeaOutlet,
            "all land has a known potential sea escape path");
        if (cell.downstream != world::kNoHydrologyCell)
            Check(result.cells[cell.downstream].order < cell.order, "continent drainage has no cycles");
    }
    Check(land > 1000 && land < domain.elevations.size() / 2, "fixture includes large landmass and surrounding sea");
    const auto snapshot = domain.elevations;
    Check(!world::TryBuildContinentDomain(field, slot, 1000, domain) && domain.elevations == snapshot,
        "unaligned sampling fails without replacing valid input");
    Check(!world::TryBuildContinentDomain(field, slot, 512, domain, 10), "analysis respects cell budget");
    const std::atomic_bool cancel{true};
    Check(!world::TryBuildContinentDomain(field, slot, 2048, domain, 1048576, &cancel), "continent sampling can be canceled");
    const auto maxSlot = (std::numeric_limits<std::int64_t>::max)();
    Check(!world::TryBuildContinentDomain(field, {maxSlot, maxSlot}, 2048, domain), "unrepresentable analysis bounds rejected");
    std::cout << "Continent domain: " << result.cells.size() << " cells, " << land
        << " land cells, " << result.lakes.size() << " potential lake footprints; all drainage terminals known.\n";
}
void WriteMap(const std::string& path)
{
    // Diagnostic sampling resolution only; never used by the game renderer.
    constexpr int width = 1024, height = 512, stride = width * 3;
    const world::ContinentField field;
    const auto slot = FindLand(field);
    const world::WorldPosition center{slot.x * world::kContinentSlotMeters, slot.z * world::kContinentSlotMeters};
    std::vector<unsigned char> pixels(stride * height);
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x)
    {
        const bool overview = x < 512;
        const double span = overview ? 3.0 * world::kContinentSlotMeters : 2.0 * world::kContinentAnalysisRadius;
        const world::WorldPosition point{
            (overview ? 0 : center.x) + static_cast<std::int64_t>(((x % 512 + 0.5) / 512 - 0.5) * span),
            (overview ? 0 : center.z) + static_cast<std::int64_t>(((y + 0.5) / 512 - 0.5) * span)};
        const auto sample = field.Sample(point);
        const auto i = static_cast<std::size_t>((height - 1 - y) * stride + x * 3);
        if (!sample.land)
        {
            const double shallow = 1 + sample.height / 180;
            pixels[i] = static_cast<unsigned char>(100 + shallow * 55);
            pixels[i+1] = static_cast<unsigned char>(37 + shallow * 80); pixels[i+2] = 13;
        }
        else
        {
            const double h = (std::min)(1.0, sample.height / 800);
            pixels[i] = static_cast<unsigned char>(40 + h * 150);
            pixels[i+1] = static_cast<unsigned char>(125 + h * 75);
            pixels[i+2] = static_cast<unsigned char>(70 + h * 140);
        }
    }
    std::ofstream image(path, std::ios::binary);
    unsigned char header[54]{};
    const auto put = [&](int at, std::uint32_t value)
    { for (int i = 0; i < 4; ++i) header[at + i] = static_cast<unsigned char>(value >> (i * 8)); };
    header[0] = 'B'; header[1] = 'M'; put(2, 54 + static_cast<std::uint32_t>(pixels.size())); put(10, 54);
    put(14, 40); put(18, width); put(22, height); header[26] = 1; header[28] = 24;
    image.write(reinterpret_cast<const char*>(header), sizeof(header));
    image.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
    Check(static_cast<bool>(image), "diagnostic bitmap saved");
    std::cout << "Continent map (left: 3x3 slots, right: one continent): " << path << '\n';
}
}
int main(int argc, char** argv)
{
    TestFields(); TestDomain();
    if (argc == 2) WriteMap(argv[1]);
    if (!failures) std::cout << "Continent tests passed.\n";
    return failures != 0;
}
