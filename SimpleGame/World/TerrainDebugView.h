#pragma once

#include "Terrain.h"
#include "../Renderer.h"

namespace world
{
enum class TerrainViewMode
{
    Biome,
    Elevation,
    Moisture,
    Temperature,
    Resources,
    Hazard,
    HumanEnvironment,
    Continentalness,
    Erosion,
    PeaksAndValleys
};

class TerrainDebugView
{
public:
    void Render(Renderer& renderer, const TerrainGenerator& terrain,
        WorldPosition focus, float pixelsPerMeter, int viewportSize,
        TerrainViewMode mode) const;
};
}
