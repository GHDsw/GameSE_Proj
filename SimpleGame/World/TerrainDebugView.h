#pragma once

#include "Terrain.h"
#include "../Renderer.h"
#include "../Scene/SceneGraph.h"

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
        TerrainViewMode mode, bool relief = true, bool monochrome = false) const;
private:
    mutable SceneGraph scene_;
    mutable GridCoordinate cachedTile_{};
    mutable std::int64_t cachedMeters_ = 0;
    mutable float cachedScale_ = 0.0f;
    mutable TerrainViewMode cachedMode_ = TerrainViewMode::Biome;
    mutable bool cachedRelief_ = false, cachedMonochrome_ = false;
    mutable const TerrainGenerator* cachedTerrain_ = nullptr;
    mutable int cachedViewport_ = 0;
};
}
