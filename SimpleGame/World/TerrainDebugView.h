#pragma once

#include "Terrain.h"
#include "../Renderer.h"
#include "../Scene/SceneGraph.h"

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
    CityScore
};

class TerrainDebugView
{
public:
    void Render(Renderer& renderer, const TerrainGenerator& terrain,
        WorldPosition focus, float pixelsPerMeter, int viewportSize,
        TerrainViewMode mode, const CityGenerator* cities = nullptr, bool relief = false,
        bool monochrome = false, bool showcase = false, bool features = false) const;
private:
    void RenderRelief(Renderer& renderer, const TerrainGenerator& terrain, WorldPosition focus,
        float pixelsPerMeter, int viewportSize, TerrainViewMode mode, const CityGenerator* cities,
        bool monochrome, bool showcase, bool features) const;
    mutable SceneGraph reliefScene_;
    mutable const TerrainGenerator* reliefTerrain_ = nullptr;
    mutable GridCoordinate reliefTile_{};
    mutable std::int64_t reliefTileMeters_ = 0;
    mutable int reliefRadius_ = 0;
    mutable int reliefViewportSize_ = 0;
    mutable float reliefPixelsPerMeter_ = 0.0f;
    mutable TerrainViewMode reliefMode_ = TerrainViewMode::Biome;
    mutable float reliefReference_ = 0.0f;
    mutable bool reliefMonochrome_ = false, reliefShowcase_ = false;
    mutable bool reliefFeatures_ = false;
    mutable SceneGraph featureScene_;
};
}
