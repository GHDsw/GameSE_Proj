#pragma once
#include "Hydrology.h"

namespace world
{
// Internal build stage. Requires validated drainage/footprints and empty topology vectors.
// Caller discards the entire result on failure; no partially built graph is publishable.
bool BuildLakeTopology(HydrologyResult& result, const std::atomic_bool* cancel);
}
