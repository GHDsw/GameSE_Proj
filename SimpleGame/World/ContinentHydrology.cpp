#include "ContinentHydrology.h"
#include <utility>

namespace world
{
bool TryBuildContinentDomain(const ContinentField& field, GridCoordinate slot, std::int64_t spacing,
    HydrologyDomain& output, std::size_t maxCells, const std::atomic_bool* cancel)
{
    if (spacing < 128 || spacing > kContinentAnalysisRadius || kContinentAnalysisRadius % spacing != 0
        || kContinentSlotMeters % spacing != 0) return false;
    const auto descriptor = field.Describe(slot);
    if (!descriptor.present || (cancel && cancel->load())) return false;
    auto central = descriptor; central.offsetX = central.offsetZ = 0;
    WorldPosition center, minimum, maximum;
    if (!central.TryCenter(center) || !TryMove(center, -kContinentAnalysisRadius, -kContinentAnalysisRadius, minimum)
        || !TryMove(center, kContinentAnalysisRadius, kContinentAnalysisRadius, maximum)) return false;
    const auto side = static_cast<std::size_t>(2 * kContinentAnalysisRadius / spacing + 1);
    if (side > maxCells / side || side * side >= kNoHydrologyCell) return false;
    HydrologyDomain domain; domain.width = domain.height = side; domain.maxCells = maxCells;
    domain.cellMeters = static_cast<double>(spacing);
    domain.origin = { minimum.x / spacing, minimum.z / spacing };
    domain.elevations.reserve(side * side); domain.boundary.reserve(side * side);
    for (std::size_t z = 0; z < side; ++z) for (std::size_t x = 0; x < side; ++x)
    {
        if (x == 0 && cancel && cancel->load()) return false;
        const WorldPosition point{ minimum.x + static_cast<std::int64_t>(x) * spacing,
            minimum.z + static_cast<std::int64_t>(z) * spacing };
        const auto sample = field.Sample(point);
        const bool edge = x == 0 || z == 0 || x + 1 == side || z + 1 == side;
        if (edge && (sample.land || sample.height >= 0)) return false;
        domain.elevations.push_back(sample.height);
        // Every submerged sample is a confirmed sea terminal: C0 has no inland lakes.
        domain.boundary.push_back(sample.land ? HydrologyBoundary::Interior : HydrologyBoundary::SeaOutlet);
    }
    output = std::move(domain); return true;
}
}
