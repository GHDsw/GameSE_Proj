#pragma once

#include "Terrain.h"
#include "TerrainDebugView.h"
#include "../Renderer.h"
#include "../Scene/SceneGraph.h"

namespace world
{


struct TerrainViewMetrics
{
    bool preparing = false;
    double buildMilliseconds = 0;
    std::size_t patches = 0, visibleBatches = 0, totalBatches = 0;
    std::size_t cachedHeightHits = 0;
};

class TerrainReliefState;

class TerrainReliefView
{
public:
    TerrainReliefView();
    ~TerrainReliefView();
    TerrainReliefView(const TerrainReliefView&) = delete;
    TerrainReliefView& operator=(const TerrainReliefView&) = delete;
    void Render(Renderer& renderer, const TerrainGenerator& terrain,
        WorldPosition focus, float pixelsPerMeter, int viewportSize,
        TerrainViewMode mode, bool relief = true, bool monochrome = false,
        float fractionX = 0, float fractionZ = 0, float velocityX = 0, float velocityZ = 0) const;
    TerrainViewMetrics Metrics() const;
    float DisplayScale(float fallback) const;
    void Shutdown();
private:
    std::unique_ptr<TerrainReliefState> state_;
};
}
