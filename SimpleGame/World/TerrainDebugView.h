#pragma once

#include "Terrain.h"
#include "../Renderer.h"

namespace world
{
class CityGenerator;

enum class TerrainViewMode
{
    Biome,
    Elevation,
    Moisture,
    Temperature,
    Resources,
    Hazard,
    HumanEnvironment,
    CityScore,
    Continentalness,
    Erosion,
    PeaksAndValleys,
    MountainZone
};

class TerrainDebugView
{
public:
    void Render(Renderer& renderer, const TerrainGenerator& terrain,
        WorldPosition focus, float pixelsPerMeter, int viewportSize,
        TerrainViewMode mode, const CityGenerator* cities = nullptr,
        GroundOffset cameraOffset = {}) const;
};
}
