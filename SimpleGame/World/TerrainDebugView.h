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

struct TerrainViewMetrics
{
    bool preparing = false;
    double buildMilliseconds = 0;
    std::size_t patches = 0, visibleBatches = 0, totalBatches = 0;
    std::size_t cachedHeightHits = 0;
};

class TerrainViewState;

class TerrainDebugView
{
public:
    TerrainDebugView();
    ~TerrainDebugView();
    TerrainDebugView(const TerrainDebugView&) = delete;
    TerrainDebugView& operator=(const TerrainDebugView&) = delete;
    void Render(Renderer& renderer, const TerrainGenerator& terrain,
        WorldPosition focus, float pixelsPerMeter, int viewportSize,
        TerrainViewMode mode, bool relief = true, bool monochrome = false,
        float fractionX = 0, float fractionZ = 0, float velocityX = 0, float velocityZ = 0) const;
    TerrainViewMetrics Metrics() const;
    float DisplayScale(float fallback) const;
    void Shutdown();
private:
    std::unique_ptr<TerrainViewState> state_;
};
}
