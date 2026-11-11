#pragma once
#include "Continent.h"
#include "WatershedPreparation.h"
#include "TerrainPresentation.h"

namespace world
{
enum class WaterSeason { Low, High };
struct WatershedSurfaceSample
{
    float ground = 0, waterHeight = 0, wetMargin = -1;
    float aridity = 0, moisture = 0, rainfall = 0, riverInfluence = 0, floodplain = 0;
    bool channel = false;
};
struct RiverReach
{
    HydrologyIndex source = kNoHydrologyCell, receiver = kNoHydrologyCell;
    float x0 = 0, z0 = 0, x1 = 0, z1 = 0; // Metres relative to the analysis origin.
    float bendX = 0, bendZ = 0; // Offset at the centre of the shared reach.
    float startValley = 0, endValley = 0; // Half-widths, independent of the wetted channel.
    float startPlainness = 0, endPlainness = 0;
    std::array<float, 2> startLevel{}, endLevel{}, startRadius{}, endRadius{};
};
struct WatershedWaterVertex { float x, z, height; };
struct WatershedGroundCell
{
    EnvironmentSample sample;
    float aridity = 0, floodplain = 0;
};
struct WatershedWall
{
    std::array<TerraceVertex, 4> vertices;
    EnvironmentSample material;
};
struct WatershedPatch
{
    WorldPosition origin;
    unsigned width = 0, height = 0; // Number of 16m cells.
    std::vector<WatershedGroundCell> groundCells; // Row-major 16m cell tops.
    std::vector<WatershedWall> walls; // Only positive X/Z edges are owned by this patch.
    std::vector<WatershedWaterVertex> waterTriangles; // Unindexed triangle list, relative X/Z.
};

// Construct and sample on a terrain worker. The shared input snapshot is immutable.
class WatershedSurface
{
public:
    static std::unique_ptr<WatershedSurface> Build(std::shared_ptr<const PreparedWatershed> data,
        const std::atomic_bool* cancel = nullptr);
    bool TrySample(WorldPosition point, WaterSeason season, WatershedSurfaceSample& output) const;
    bool TryBuildPatch(WorldPosition origin, unsigned width, unsigned height, WaterSeason season,
        WatershedPatch& output, const std::atomic_bool* cancel = nullptr) const;
    const std::vector<RiverReach>& Reaches() const { return reaches_; }
    WorldPosition AnalysisOrigin() const { return analysisOrigin_; }
private:
    explicit WatershedSurface(std::shared_ptr<const PreparedWatershed> data);
    bool BuildReaches(const std::atomic_bool* cancel);
    std::shared_ptr<const PreparedWatershed> data_;
    ContinentField field_;
    WorldPosition analysisOrigin_{};
    std::vector<RiverReach> reaches_;
    std::vector<std::vector<HydrologyIndex>> valleysAtCell_;
};
}
