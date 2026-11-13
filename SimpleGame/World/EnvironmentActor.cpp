#include "stdafx.h"
#include "EnvironmentActor.h"
#include "EnvironmentInspection.h"
#include "TerrainPresentation.h"
#include "TerrainCacheMath.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <map>
#include <vector>
#include <deque>
#include <mutex>
#include <list>
#include <stdexcept>

namespace world
{
namespace
{
struct SurfaceColor { float r, g, b; };
float Clamp(float value) { return (std::max)(0.0f, (std::min)(1.0f, value)); }
SurfaceColor Mix(SurfaceColor a, SurfaceColor b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
SurfaceColor GroundColor(const EnvironmentSample& sample, EnvironmentView view)
{
    if (view == EnvironmentView::Suitability)
    {
        if (sample.waterCoverage > 0.1f) return { 0.08f, 0.25f, 0.65f };
        return Mix({ 0.65f, 0.16f, 0.08f }, { 0.15f, 0.65f, 0.25f }, PointSuitability(sample));
    }
    if (view == EnvironmentView::Height)
    {
        const float gray = Clamp(0.35f + sample.height / 400);
        return { gray, gray, gray };
    }
    if (view == EnvironmentView::Slope)
    {
        const float slope = Clamp(sample.slope);
        return { slope, 0.45f * (1 - slope), 0.08f };
    }
    if (view == EnvironmentView::Moisture)
        return Mix({ 0.55f, 0.34f, 0.14f }, { 0.08f, 0.38f, 0.65f }, sample.moisture);
    if (view == EnvironmentView::Materials) return { sample.rock, sample.grass, sample.soil };
    const SurfaceColor drySoil{ 0.47f, 0.36f, 0.23f }, wetSoil{ 0.23f, 0.23f, 0.15f };
    SurfaceColor color = Mix(drySoil, wetSoil, sample.moisture);
    color = Mix(color, { 0.27f, 0.38f, 0.19f }, sample.grass);
    return Mix(color, { 0.42f, 0.43f, 0.42f }, sample.rock);
}
float Light(float slopeX, float slopeZ)
{
    const float normal = std::sqrt(1 + slopeX * slopeX + slopeZ * slopeZ);
    const float diffuse = (0.45f * slopeX + 0.35f * slopeZ + 0.8216f) / normal;
    return 0.4f + 0.6f * (std::max)(0.0f, diffuse);
}
}
namespace
{
constexpr int cellsPerChunk = 8;
constexpr std::int64_t chunkMeters = cellsPerChunk * kTerraceCellMeters;
constexpr float heightMargin = 1152;
using ChunkKey = std::pair<std::int64_t, std::int64_t>;
ChunkKey Key(WorldPosition point)
{
    return {FloorDiv(point.x, chunkMeters), FloorDiv(point.z, chunkMeters)};
}
struct RenderChunk
{
    WatershedPatch patch;
    std::array<float, (cellsPerChunk + 1) * (cellsPerChunk + 1)> corners{};
    float bottom = 0, top = 0;
};
using ChunkMap = std::map<ChunkKey, std::shared_ptr<const RenderChunk>>;
bool ReadChunkSample(const ChunkMap& chunks, WorldPosition point, bool terraced, EnvironmentSample& sample)
{
    const auto found = chunks.find(Key(point));
    if (found == chunks.end()) return false;
    const auto& chunk = *found->second;
    const auto x = FloorMod(point.x, chunkMeters) / kTerraceCellMeters;
    const auto z = FloorMod(point.z, chunkMeters) / kTerraceCellMeters;
    sample = chunk.patch.groundCells[z * cellsPerChunk + x].sample;
    if (!terraced)
    {
        const auto index = z * (cellsPerChunk + 1) + x;
        const float fx = static_cast<float>(FloorMod(point.x, kTerraceCellMeters)) / kTerraceCellMeters;
        const float fz = static_cast<float>(FloorMod(point.z, kTerraceCellMeters)) / kTerraceCellMeters;
        const float nw = chunk.corners[index], ne = chunk.corners[index + 1];
        const float sw = chunk.corners[index + cellsPerChunk + 1], se = chunk.corners[index + cellsPerChunk + 2];
        sample.height = fx >= fz ? nw + (ne - nw) * fx + (se - ne) * fz
            : nw + (se - sw) * fx + (sw - nw) * fz;
    }
    return true;
}
}
struct EnvironmentActor::Mesh
{
    Request request;
    ChunkMap chunks;
    bool complete = false;
    double milliseconds = 0;
};
struct EnvironmentActor::Progress
{
    Request request;
    std::atomic<std::size_t> completed{0};
    std::mutex mutex;
    WorldPosition focus;
    GroundOffset velocity;
    std::atomic<std::uint64_t> focusVersion{1};
    std::deque<std::shared_ptr<const RenderChunk>> ready;
    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
};
struct EnvironmentActor::ChunkSource
{
    explicit ChunkSource(std::uint64_t seed) : seed(seed)
    {
        auto data = std::make_shared<PreparedWatershed>();
        data->request.seed = seed;
        data->status = HydrologyStatus::Ready;
        data->ocean = true;
        ocean = WatershedSurface::Build(std::move(data));
    }
    std::shared_ptr<const RenderChunk> Get(WorldPosition origin, const std::atomic_bool& cancel)
    {
        const auto key = Key(origin);
        auto found = chunks.find(key);
        if (found != chunks.end())
        {
            ++hits;
            recent.splice(recent.begin(), recent, found->second.second);
            return found->second.first;
        }
        const auto owner = ContinentField::Owner(origin);
        const ChunkKey slot{owner.x, owner.z};
        auto sampler = surfaces.find(slot);
        auto chunk = std::make_shared<RenderChunk>();
        constexpr auto season = WaterSeason::High;
        const WatershedSurface* surface = ocean.get();
        // The ocean sampler checks the actual coast field at every patch and halo sample.
        // A wholly ocean patch can be displayed before any watershed in that slot is loaded.
        const bool oceanReady = sampler == surfaces.end()
            && ocean->TryBuildPatch(origin, cellsPerChunk, cellsPerChunk, season, chunk->patch, &cancel);
        if (!oceanReady)
        {
            if (cancel.load()) return {};
            if (sampler == surfaces.end())
            {
                ++watershedRequests;
                auto data = std::make_shared<const PreparedWatershed>(
                    PrepareWatershed({seed, owner}, ".build/v3-watersheds", &cancel));
                auto prepared = WatershedSurface::Build(data, &cancel);
                if (!prepared) return {};
                if (surfaces.size() >= 4) surfaces.erase(surfaces.begin());
                sampler = surfaces.emplace(slot, std::move(prepared)).first;
            }
            surface = sampler->second.get();
            if (!surface->TryBuildPatch(origin, cellsPerChunk, cellsPerChunk, season, chunk->patch, &cancel))
                return {};
        }
        chunk->bottom = (std::numeric_limits<float>::max)();
        chunk->top = std::numeric_limits<float>::lowest();
        const auto extend = [&](float height)
        {
            chunk->bottom = (std::min)(chunk->bottom, height);
            chunk->top = (std::max)(chunk->top, height);
        };
        for (int z = 0; z <= cellsPerChunk; ++z)
            for (int x = 0; x <= cellsPerChunk; ++x)
            {
                WorldPosition point;
                WatershedSurfaceSample sample;
                if (!TryMove(origin, x * kTerraceCellMeters, z * kTerraceCellMeters, point)
                    || !surface->TrySample(point, season, sample)) return {};
                chunk->corners[z * (cellsPerChunk + 1) + x] = sample.ground;
                extend(sample.ground);
            }
        for (const auto& cell : chunk->patch.groundCells) extend(cell.sample.height + 3);
        for (const auto& cell : chunk->patch.groundCells) extend(cell.sample.height);
        for (const auto& wall : chunk->patch.walls) for (const auto& vertex : wall.vertices) extend(vertex.height);
        for (const auto& vertex : chunk->patch.waterTriangles) extend(vertex.height);
        if (cancel.load()) return {};
        ++misses;
        if (chunks.size() >= 4096)
        {
            chunks.erase(recent.back());
            recent.pop_back();
        }
        recent.push_front(key);
        chunks.emplace(key, std::make_pair(chunk, recent.begin()));
        return chunk;
    }
    std::uint64_t seed;
    std::atomic<std::uint64_t> hits{0}, misses{0};
    std::atomic<std::uint64_t> watershedRequests{0};
    std::unique_ptr<WatershedSurface> ocean;
    std::map<ChunkKey, std::unique_ptr<WatershedSurface>> surfaces;
    std::list<ChunkKey> recent;
    std::map<ChunkKey, std::pair<std::shared_ptr<const RenderChunk>, std::list<ChunkKey>::iterator>> chunks;
};
struct EnvironmentActor::GeometryCache
{
    struct Range { GLint first = 0; GLsizei count = 0; };
    struct Entry
    {
        Range ground, water;
        std::size_t walls = 0;
    };
    WorldPosition anchor;
    bool terraced = true, monochrome = false;
    EnvironmentView view = EnvironmentView::Surface;
    Renderer::RetainedSurface surface;
    std::map<ChunkKey, Entry> entries;
};

EnvironmentActor::EnvironmentActor() : Actor({}, 0, {}), source_(std::make_shared<ChunkSource>(seed_)) {}
EnvironmentActor::~EnvironmentActor() { if (cancel_) cancel_->store(true); }
std::uint64_t EnvironmentActor::SampleCacheHits() const { return source_->hits.load() * cellsPerChunk * cellsPerChunk; }
std::uint64_t EnvironmentActor::SampleCacheMisses() const { return source_->misses.load() * cellsPerChunk * cellsPerChunk; }
std::uint64_t EnvironmentActor::WatershedRequests() const { return source_->watershedRequests.load(); }
std::size_t EnvironmentActor::PatchCount() const { return active_ ? active_->chunks.size() * cellsPerChunk * cellsPerChunk : 0; }
double EnvironmentActor::PreparationMilliseconds() const { return active_ ? active_->milliseconds : 0; }
TerrainViewTransform EnvironmentActor::SurfaceTransform(WorldPosition anchor, const CameraView& camera) const
{
    const auto radius = active_ ? active_->request.radius : 0;
    return MakeTerrainViewTransform(anchor, camera, cameraHeight_, 8 * (radius * chunkMeters + heightMargin));
}
std::size_t EnvironmentActor::PreparedCells() const { return progress_ ? progress_->completed.load() : PatchCount(); }
std::size_t EnvironmentActor::RequestedCells() const
{
    return progress_ ? static_cast<std::size_t>(progress_->request.radius * 2 * cellsPerChunk)
        * (progress_->request.radius * 2 * cellsPerChunk) : PatchCount();
}
void EnvironmentActor::SetSeed(std::uint64_t seed)
{
    seed_ = seed;
    if (cancel_) cancel_->store(true);
    source_ = std::make_shared<ChunkSource>(seed);
    progress_.reset();
    failedRequest_.reset();
    active_.reset();
    previous_.reset();
    geometry_.reset();
    referenceReady_ = false;
}
bool EnvironmentActor::TrySample(WorldPosition point, EnvironmentSample& sample) const
{
    return (active_ && ReadChunkSample(active_->chunks, point, terraced_, sample))
        || (previous_ && ReadChunkSample(previous_->chunks, point, terraced_, sample));
}
EnvironmentActor::Sampler EnvironmentActor::CaptureSampler(bool terraced) const
{
    ChunkMap chunks = previous_ ? previous_->chunks : ChunkMap{};
    if (active_) for (const auto& entry : active_->chunks) chunks[entry.first] = entry.second;
    return [chunks = std::move(chunks), terraced](WorldPosition point, EnvironmentSample& sample)
    { return ReadChunkSample(chunks, point, terraced, sample); };
}
WorldPosition EnvironmentActor::StartPosition(std::uint64_t seed)
{
    // Dry bank beside a generated reach for the default world.
    if (seed == kWorldSeed) return {-13174, -43520};
    const ContinentField field(seed);
    for (int ring = 0; ring <= 4; ++ring)
        for (int z = -ring; z <= ring; ++z) for (int x = -ring; x <= ring; ++x)
        {
            if ((std::max)(std::abs(x), std::abs(z)) != ring) continue;
            const auto candidate = field.Describe({x, z});
            WorldPosition center;
            if (candidate.present && candidate.TryCenter(center) && field.Sample(center).land) return center;
        }
    return {};
}

std::shared_ptr<EnvironmentActor::Mesh> EnvironmentActor::Build(Request request, std::shared_ptr<std::atomic_bool> cancel,
    std::shared_ptr<Progress> progress, std::shared_ptr<ChunkSource> source)
{
    const int radius = request.radius, side = radius * 2;
    const auto center = Key(request.center);
    std::vector<bool> prepared(static_cast<std::size_t>(side) * side);
    std::vector<ChunkKey> background;
    background.reserve(prepared.size());
    for (int ring = 0; ring <= request.radius; ++ring)
        for (int z = -ring; z <= ring; ++z) for (int x = -ring; x <= ring; ++x)
        {
            if ((std::max)(std::abs(x), std::abs(z)) == ring && x < radius && z < radius)
                background.emplace_back(x, z);
        }
    std::vector<ChunkKey> priority;
    std::size_t nextPriority = 0, nextBackground = 0;
    std::uint64_t seenVersion = 0;
    while (nextBackground < background.size())
    {
        if (cancel->load()) return {};
        if (seenVersion != progress->focusVersion.load())
        {
            ChunkKey focus;
            GroundOffset velocity;
            {
                std::lock_guard<std::mutex> lock(progress->mutex);
                focus = Key(progress->focus);
                velocity = progress->velocity;
                seenVersion = progress->focusVersion.load();
            }
            focus.first -= center.first;
            focus.second -= center.second;
            priority.clear();
            nextPriority = 0;
            const float speed = (std::max)(std::abs(velocity.x), std::abs(velocity.z));
            const auto predictedSteps = static_cast<int>(std::ceil((std::min)(32.0f, speed * 0.16f / chunkMeters)));
            // Leave room to accelerate between updates, especially in the wide view.
            const int steps = speed * 0.16f >= chunkMeters
                ? (std::max)(predictedSteps, radius / 4) : predictedSteps;
            const float directionX = steps ? velocity.x / speed : 0;
            const float directionZ = steps ? velocity.z / speed : 0;
            for (int i = 0; i <= steps; ++i)
                priority.emplace_back(focus.first + std::lround(directionX * i),
                    focus.second + std::lround(directionZ * i));
            // A second pass covers the chunks beside the projected path.
            for (int i = 0; i <= steps; ++i)
            {
                const auto point = priority[i];
                for (int z = -1; z <= 1; ++z)
                    for (int x = -1; x <= 1; ++x)
                        if (x || z) priority.emplace_back(point.first + x, point.second + z);
            }
        }
        const auto [x, z] = nextPriority < priority.size() ? priority[nextPriority++] : background[nextBackground++];
        if (x < -radius || x >= radius || z < -radius || z >= radius) continue;
        const auto index = static_cast<std::size_t>((z + radius) * side + x + radius);
        if (prepared[index]) continue;
        WorldPosition point;
        if (!TryMove(request.center, x * chunkMeters, z * chunkMeters, point))
            throw std::runtime_error("watershed window exceeds world coordinates");
        auto chunk = source->Get(point, *cancel);
        if (!chunk)
        {
            if (cancel->load()) return {};
            throw std::runtime_error("watershed chunk unavailable");
        }
        prepared[index] = true;
        std::lock_guard<std::mutex> lock(progress->mutex);
        progress->ready.push_back(std::move(chunk));
        progress->completed += cellsPerChunk * cellsPerChunk;
    }
    auto result = std::make_shared<Mesh>();
    result->request = request;
    result->complete = true;
    result->milliseconds = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - progress->started).count();
    return result;
}

void EnvironmentActor::Render(Renderer& renderer, const FloatingOrigin&, const CameraView& camera) const
{
    frameWalls_ = frameWaterTriangles_ = 0;
    constexpr std::int64_t tileSize = 256;
    const double groundRadius = camera.width / (3.4641016 * camera.pixelsPerMeter)
        + camera.height / (2.0 * camera.pixelsPerMeter);
    const auto required = static_cast<std::int64_t>(std::ceil(groundRadius + heightMargin));
    const float speed = (std::max)(std::abs(camera.travelVelocity.x), std::abs(camera.travelVelocity.z));
    const bool streaming = speed * 0.16f >= chunkMeters;
    Request request;
    request.seed = seed_;
    constexpr int maximumRadius = 64;
    const auto baseRadius = static_cast<int>(std::ceil((required + tileSize * 2) / static_cast<double>(chunkMeters)));
    preparationLimited_ = baseRadius > maximumRadius;
    const auto travelPadding = streaming
        ? static_cast<int>(std::ceil((std::min)(4096.0f, speed * 0.20f) / chunkMeters)) : 0;
    request.radius = baseRadius + travelPadding;
    request.radius = (std::min)(request.radius, maximumRadius);
    const auto extent = request.radius * chunkMeters;
    const auto lead = (std::min)(static_cast<std::int64_t>(travelPadding) * chunkMeters,
        preparationLimited_ ? extent / 3 : (std::max)(std::int64_t{0}, (extent - required - tileSize) / 2));
    WorldPosition center = camera.position;
    if (lead > 0)
        TryMove(camera.position, std::llround(camera.travelVelocity.x / speed * lead),
            std::llround(camera.travelVelocity.z / speed * lead), center);
    request.tile = GridAt(center, tileSize);
    request.center = {center.x - FloorMod(center.x, tileSize), center.z - FloorMod(center.z, tileSize)};
    const auto canReuse = [&](const Request& cached)
    {
        if (cached.seed != seed_) return false;
        const auto extent = cached.radius * chunkMeters;
        if (preparationLimited_)
        {
            // A capped window cannot contain the full screen. Keep preparing it
            // while the camera is still well inside the available neighbourhood.
            return cached.radius == maximumRadius
                && TerrainWindowContains(cached.center, extent, camera.position, streaming ? extent / 2 : extent * 3 / 4);
        }
        return TerrainWindowContains(cached.center, extent, camera.position, required);
    };
    if (pending_.valid() && !cancel_->load() && canReuse(pendingRequest_)) request = pendingRequest_;
    else if (active_ && active_->complete && canReuse(active_->request)) request = active_->request;
    const auto same = [](const Request& a, const Request& b)
    { return a.seed == b.seed && a.radius == b.radius && a.tile.x == b.tile.x && a.tile.z == b.tile.z; };
    const auto publish = [&](const Request& published)
    {
        if (!progress_ || cancel_->load() || !same(progress_->request, published)) return;
        std::deque<std::shared_ptr<const RenderChunk>> ready;
        {
            std::lock_guard<std::mutex> lock(progress_->mutex);
            ready.swap(progress_->ready);
        }
        if (ready.empty()) return;
        if (!active_ || !same(active_->request, published) || active_->complete)
        {
            auto next = std::make_shared<Mesh>();
            next->request = published;
            const auto centerKey = Key(published.center);
            const auto carry = [&](const std::shared_ptr<Mesh>& mesh)
            {
                if (!mesh) return;
                for (const auto& entry : mesh->chunks)
                {
                    const auto x = entry.first.first - centerKey.first, z = entry.first.second - centerKey.second;
                    if (x >= -published.radius && x < published.radius && z >= -published.radius && z < published.radius)
                        next->chunks.insert(entry);
                }
            };
            carry(active_);
            carry(previous_);
            if (active_) previous_ = active_;
            active_ = std::move(next);
            firstDisplayMilliseconds_ = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - progress_->started).count();
            std::cout << "First watershed terrain chunk: " << firstDisplayMilliseconds_ << " ms\n";
        }
        for (auto& chunk : ready)
        {
            const auto key = Key(chunk->patch.origin);
            active_->chunks.emplace(key, std::move(chunk));
        }
    };
    if (pending_.valid())
    {
        publish(pendingRequest_);
        if (!same(pendingRequest_, request)) cancel_->store(true);
        else if (!cancel_->load())
        {
            std::lock_guard<std::mutex> lock(progress_->mutex);
            if (Key(progress_->focus) != Key(camera.position)
                || std::abs(progress_->velocity.x - camera.travelVelocity.x) > 128
                || std::abs(progress_->velocity.z - camera.travelVelocity.z) > 128)
            {
                progress_->focus = camera.position;
                progress_->velocity = camera.travelVelocity;
                ++progress_->focusVersion;
            }
        }
    }
    if (pending_.valid() && pending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            const auto completed = pending_.get();
            if (completed && same(completed->request, request) && !cancel_->load())
            {
                publish(request);
                active_->complete = true;
                active_->milliseconds = completed->milliseconds;
                previous_.reset();
            }
        }
        catch (const std::exception& error)
        {
            std::cerr << "Environment preparation failed: " << error.what() << '\n';
            failedRequest_ = pendingRequest_;
        }
    }
    if (!pending_.valid() && (!failedRequest_ || !same(*failedRequest_, request))
        && (!active_ || !active_->complete || !same(active_->request, request)))
    {
        failedRequest_.reset();
        pendingRequest_ = request;
        cancel_ = std::make_shared<std::atomic_bool>(false);
        progress_ = std::make_shared<Progress>();
        progress_->request = request;
        progress_->focus = camera.position;
        progress_->velocity = camera.travelVelocity;
        ++nextGeneration_;
        pending_ = std::async(std::launch::async, Build, request, cancel_, progress_, source_);
    }
    EnvironmentSample atCamera;
    if (TrySample(camera.position, atCamera))
    {
        const auto now = std::chrono::steady_clock::now();
        const float elapsed = std::chrono::duration<float>(now - lastFrame_).count();
        lastFrame_ = now;
        if (!referenceReady_ || !TerrainWindowContains(cameraHeightPosition_, 512, camera.position, 0))
        {
            cameraHeight_ = atCamera.height;
            referenceReady_ = true;
        }
        else cameraHeight_ += (atCamera.height - cameraHeight_) * (1 - std::exp(-(std::min)(elapsed, 0.1f) / 0.18f));
        cameraHeightPosition_ = camera.position;
    }
    if (!active_) return;
    if (!geometry_ || geometry_->terraced != terraced_ || geometry_->view != view_ || geometry_->monochrome != monochrome_
        || !TerrainWindowContains(geometry_->anchor, 8192, camera.position, 0))
    {
        geometry_ = std::make_unique<GeometryCache>();
        geometry_->anchor = {camera.position.x - FloorMod(camera.position.x, 8192),
            camera.position.z - FloorMod(camera.position.z, 8192)};
        geometry_->terraced = terraced_;
        geometry_->view = view_;
        geometry_->monochrome = monochrome_;
    }
    auto& cache = *geometry_;
    std::vector<GLint> opaqueStarts, waterStarts;
    std::vector<GLsizei> opaqueCounts, waterCounts;
    struct WaterDraw { GeometryCache::Range range; float depth; };
    std::vector<WaterDraw> water;
    const auto drawChunks = [&](const ChunkMap& chunks, bool fallback)
    {
        for (const auto& item : chunks)
        {
            if (fallback && active_->chunks.find(item.first) != active_->chunks.end()) continue;
            const auto& chunk = *item.second;
            const auto origin = chunk.patch.origin;
            const float x = LocalDifference(origin.x, camera.position.x) - camera.offset.x;
            const float z = LocalDifference(origin.z, camera.position.z) - camera.offset.z;
            const auto projectScreen = [&](float ox, float oz, float h)
            { return ProjectElevated(x + ox, z + oz, h - cameraHeight_, camera.pixelsPerMeter); };
            const float left = projectScreen(0, chunkMeters, chunk.bottom).x;
            const float right = projectScreen(chunkMeters, 0, chunk.bottom).x;
            const float bottom = projectScreen(0, 0, chunk.bottom).y;
            const float top = projectScreen(chunkMeters, chunkMeters, chunk.top).y;
            const ScreenPoint bounds[] = {{left, bottom}, {right, bottom}, {right, top}, {left, top}};
            if (!IntersectsView(bounds, camera)) continue;
            auto found = cache.entries.find(item.first);
            if (found == cache.entries.end())
            {
                GeometryCache::Entry entry;
                const float ax = LocalDifference(origin.x, cache.anchor.x);
                const float az = LocalDifference(origin.z, cache.anchor.z);
                const auto vertex = [&](float vx, float vz, float h, SurfaceColor color, float alpha = 1, float bias = 0)
                {
                    return Renderer::SurfaceVertex{ProjectElevated(ax + vx, az + vz, h, 1),
                        TerrainViewDepth(ax + vx, az + vz, h) + bias, color.r, color.g, color.b, alpha};
                };
                const auto quad = [&](const std::array<Renderer::SurfaceVertex, 4>& vertices)
                {
                    for (const int i : {0, 1, 2, 0, 2, 3}) cache.surface.vertices.push_back(vertices[i]);
                };
                const auto color = [&](const EnvironmentSample& material)
                { return monochrome_ ? SurfaceColor{0.68f, 0.70f, 0.72f} : GroundColor(material, view_); };
                const auto shade = [](SurfaceColor tint, float amount)
                { return SurfaceColor{tint.r * amount, tint.g * amount, tint.b * amount}; };
                entry.ground.first = static_cast<GLint>(cache.surface.vertices.size());
                for (int cz = 0; cz < cellsPerChunk; ++cz) for (int cx = 0; cx < cellsPerChunk; ++cx)
                {
                    const auto& material = chunk.patch.groundCells[cz * cellsPerChunk + cx].sample;
                    const float px = static_cast<float>(cx * kTerraceCellMeters), pz = static_cast<float>(cz * kTerraceCellMeters);
                    std::array<Renderer::SurfaceVertex, 4> corners;
                    const auto tint = color(material);
                    const auto cornerIndex = cz * (cellsPerChunk + 1) + cx;
                    const float nx = (chunk.corners[cornerIndex + 1] - chunk.corners[cornerIndex]) / kTerraceCellMeters;
                    const float nz = (chunk.corners[cornerIndex + cellsPerChunk + 1] - chunk.corners[cornerIndex]) / kTerraceCellMeters;
                    for (int i = 0; i < 4; ++i)
                    {
                        const int dx = (i == 1 || i == 2), dz = i >= 2;
                        const float h = terraced_ ? material.height : chunk.corners[(cz + dz) * (cellsPerChunk + 1) + cx + dx];
                        corners[i] = vertex(px + dx * kTerraceCellMeters, pz + dz * kTerraceCellMeters, h,
                            shade(tint, view_ == EnvironmentView::Surface ? Light(nx, nz) : 1));
                    }
                    quad(corners);
                    if (view_ == EnvironmentView::Surface && cx % 2 == 0 && cz % 2 == 0 && material.waterCoverage < 0.05f)
                    {
                        const GridCoordinate lattice{FloorDiv(origin.x, 32) + cx / 2, FloorDiv(origin.z, 32) + cz / 2};
                        const auto id = StableId(seed_, SeedCategory::Wasteland, lattice, 301, kEnvironmentVersion);
                        const float choice = static_cast<float>(id & 0xFFFF) / 65535;
                        const bool shrub = choice < material.shrubs * 0.28f;
                        const bool rock = choice > 1 - material.rock * 0.22f;
                        if (shrub || rock)
                        {
                            const float h = terraced_ ? material.height : chunk.corners[cornerIndex];
                            const auto base = vertex(px, pz, h, rock ? SurfaceColor{0.44f, 0.44f, 0.40f}
                                : SurfaceColor{0.16f, 0.29f, 0.12f}, 1, -0.03f);
                            corners.fill(base);
                            const float size = rock ? 3.0f : 2.0f;
                            corners[0].point.x -= size; corners[1].point.y -= size * 0.2f;
                            corners[2].point.x += size; corners[3].point.y += size;
                            quad(corners);
                        }
                    }
                }
                if (terraced_) for (const auto& wall : chunk.patch.walls)
                {
                    std::array<Renderer::SurfaceVertex, 4> corners;
                    const auto tint = color(wall.material);
                    const float light = wall.vertices[0].x == wall.vertices[1].x ? 0.58f : 0.48f;
                    for (int i = 0; i < 4; ++i)
                    {
                        const auto& p = wall.vertices[i];
                        corners[i] = vertex(p.x, p.z, p.height, shade(tint, light * (i < 2 ? 0.78f : 1.0f)));
                    }
                    quad(corners);
                    ++entry.walls;
                }
                entry.ground.count = static_cast<GLsizei>(cache.surface.vertices.size()) - entry.ground.first;
                entry.water.first = static_cast<GLint>(cache.surface.vertices.size());
                if (view_ == EnvironmentView::Surface)
                    for (const auto& p : chunk.patch.waterTriangles)
                        cache.surface.vertices.push_back(vertex(p.x, p.z, p.height + 0.02f,
                            {0.10f, 0.34f, 0.47f}, 0.84f, -0.02f));
                entry.water.count = static_cast<GLsizei>(cache.surface.vertices.size()) - entry.water.first;
                found = cache.entries.emplace(item.first, entry).first;
            }
            const auto& entry = found->second;
            opaqueStarts.push_back(entry.ground.first);
            opaqueCounts.push_back(entry.ground.count);
            frameWalls_ += entry.walls;
            if (entry.water.count)
            {
                frameWaterTriangles_ += entry.water.count / 3;
                water.push_back({entry.water, x + z});
            }
        }
    };
    if (previous_) drawChunks(previous_->chunks, true);
    drawChunks(active_->chunks, false);
    std::stable_sort(water.begin(), water.end(), [](const WaterDraw& a, const WaterDraw& b) { return a.depth > b.depth; });
    for (const auto& draw : water) { waterStarts.push_back(draw.range.first); waterCounts.push_back(draw.range.count); }
    const auto transform = SurfaceTransform(cache.anchor, camera);
    renderer.DrawRetainedSurface(cache.surface, opaqueStarts, opaqueCounts, transform, false);
    renderer.DrawRetainedSurface(cache.surface, waterStarts, waterCounts, transform, true);
}
}
