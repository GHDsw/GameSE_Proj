#pragma once

#include "../Scene/Actor.h"
#include "Environment.h"
#include "WatershedSurface.h"
#include <functional>
#include <optional>
#include <atomic>
#include <future>
#include <array>
#include <memory>
#include <chrono>

namespace world
{
enum class EnvironmentView { Surface, Height, Slope, Moisture, Materials, Suitability };

class EnvironmentActor final : public Actor
{
public:
    EnvironmentActor();
    ~EnvironmentActor();
    void SetView(EnvironmentView view) { view_ = view; }
    void SetSeed(std::uint64_t seed);
    void SetTerraced(bool terraced) { terraced_ = terraced; referenceReady_ = false; }
    void SetMonochrome(bool monochrome) { monochrome_ = monochrome; }
    std::size_t WallCount() const { return frameWalls_; }
    std::uint64_t Seed() const { return seed_; }
    bool Preparing() const { return pending_.valid(); }
    bool PreparationFailed() const { return failedRequest_.has_value() && !pending_.valid(); }
    bool PreparationLimited() const { return preparationLimited_; }
    std::size_t PreparedCells() const;
    std::size_t RequestedCells() const;
    double FirstDisplayMilliseconds() const { return firstDisplayMilliseconds_; }
    std::size_t PatchCount() const;
    float CameraHeight() const { return cameraHeight_; }
    bool Terraced() const { return terraced_; }
    TerrainViewTransform SurfaceTransform(WorldPosition anchor, const CameraView& camera) const;
    double PreparationMilliseconds() const;
    std::uint64_t SampleCacheHits() const;
    std::uint64_t SampleCacheMisses() const;
    std::uint64_t WatershedRequests() const;
    std::size_t WaterTriangles() const { return frameWaterTriangles_; }
    bool TrySample(WorldPosition point, EnvironmentSample& sample) const;
    using Sampler = std::function<bool(WorldPosition, EnvironmentSample&)>;
    Sampler CaptureSampler(bool terraced) const;
    static WorldPosition StartPosition(std::uint64_t seed);
    std::uint64_t BuildCount() const { return nextGeneration_; }
    void Render(Renderer& renderer, const FloatingOrigin&, const CameraView& camera) const override;

private:
    struct Mesh;
    struct Progress;
    struct GeometryCache;
    struct ChunkSource;
    struct Request
    {
        WorldPosition center;
        GridCoordinate tile;
        int radius = 0; // Radius in 128m chunks.
        std::uint64_t seed = kWorldSeed;
    };
    static std::shared_ptr<Mesh> Build(Request request, std::shared_ptr<std::atomic_bool> cancel,
        std::shared_ptr<Progress> progress, std::shared_ptr<ChunkSource> source);
    EnvironmentView view_ = EnvironmentView::Surface;
    std::uint64_t seed_ = kWorldSeed;
    mutable std::shared_ptr<Mesh> active_;
    mutable std::shared_ptr<Mesh> previous_;
    mutable std::future<std::shared_ptr<Mesh>> pending_;
    mutable Request pendingRequest_;
    mutable std::optional<Request> failedRequest_;
    mutable std::shared_ptr<std::atomic_bool> cancel_;
    mutable std::shared_ptr<Progress> progress_;
    mutable std::uint64_t nextGeneration_ = 0;
    mutable std::shared_ptr<ChunkSource> source_;
    mutable std::unique_ptr<GeometryCache> geometry_;
    mutable float cameraHeight_ = 0;
    mutable WorldPosition cameraHeightPosition_{};
    mutable bool preparationLimited_ = false;
    mutable double firstDisplayMilliseconds_ = 0;
    bool terraced_ = true, monochrome_ = false;
    mutable bool referenceReady_ = false;
    mutable std::size_t frameWalls_ = 0;
    mutable std::size_t frameWaterTriangles_ = 0;
    mutable std::chrono::steady_clock::time_point lastFrame_ = std::chrono::steady_clock::now();
};
}
