#pragma once

#include "../Scene/Actor.h"
#include "Environment.h"
#include "EnvironmentSampleCache.h"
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
    bool PreparationLimited() const { return preparationLimited_; }
    std::size_t PreparedCells() const;
    std::size_t RequestedCells() const;
    double FirstDisplayMilliseconds() const { return firstDisplayMilliseconds_; }
    std::size_t PatchCount() const;
    float CameraHeight() const { return cameraHeight_; }
    double PreparationMilliseconds() const;
    std::uint64_t SampleCacheHits() const { return source_->Hits(); }
    std::uint64_t SampleCacheMisses() const { return source_->Misses(); }
    std::uint64_t BuildCount() const { return nextGeneration_; }
    void Render(Renderer& renderer, const FloatingOrigin&, const CameraView& camera) const override;

private:
    struct Mesh;
    struct Progress;
    struct GeometryCache;
    struct Request
    {
        WorldPosition center;
        GridCoordinate tile;
        std::int64_t step = 8;
        int radius = 0;
        std::uint64_t seed = kWorldSeed;
        bool terraced = true;
    };
    static std::shared_ptr<Mesh> Build(Request request, std::shared_ptr<std::atomic_bool> cancel,
        std::shared_ptr<Progress> progress, std::shared_ptr<EnvironmentSampleCache> source);
    EnvironmentView view_ = EnvironmentView::Surface;
    std::uint64_t seed_ = kWorldSeed;
    mutable std::shared_ptr<Mesh> active_;
    mutable std::shared_ptr<Mesh> previous_;
    mutable std::future<std::shared_ptr<Mesh>> pending_;
    mutable Request pendingRequest_;
    mutable std::shared_ptr<std::atomic_bool> cancel_;
    mutable std::shared_ptr<Progress> progress_;
    mutable std::uint64_t nextGeneration_ = 0;
    mutable std::shared_ptr<EnvironmentSampleCache> source_;
    mutable std::unique_ptr<GeometryCache> geometry_;
    mutable EnvironmentGenerator cameraSampler_;
    mutable WorldPosition lastCamera_{ (std::numeric_limits<std::int64_t>::max)(), 0 };
    mutable float cameraHeight_ = 0;
    mutable float terraceCameraHeight_ = 0;
    mutable std::array<float, 4> cameraCorners_{};
    mutable bool preparationLimited_ = false;
    mutable double firstDisplayMilliseconds_ = 0;
    bool terraced_ = true, monochrome_ = false;
    mutable bool referenceReady_ = false;
    mutable std::size_t frameWalls_ = 0;
    mutable std::chrono::steady_clock::time_point lastFrame_ = std::chrono::steady_clock::now();
};
}
