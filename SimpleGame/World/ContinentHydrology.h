#pragma once
#include "Continent.h"
#include "Hydrology.h"

namespace world
{
// Coarse whole-continent input. No EnvironmentGenerator dependency or old river carving.
// Spacing must exactly divide the global analysis radius. Output is assigned only on success.
bool TryBuildContinentDomain(const ContinentField& field, GridCoordinate slot, std::int64_t spacing,
    HydrologyDomain& output, std::size_t maxCells = 1048576, const std::atomic_bool* cancel = nullptr);
}
