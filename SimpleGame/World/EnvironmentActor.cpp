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
#include <iterator>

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
struct EnvironmentActor::Mesh
{
    struct Patch
    {
        float x = 0, z = 0;
        std::array<EnvironmentSample, 4> samples;
        EnvironmentSample center;
        float light = 1;
        bool shrub = false, rock = false;
        std::array<float, 4> neighbors{};
        std::array<float, 4> waterHeights{};
    };
    struct Batch
    {
        std::size_t first = 0, count = 0;
        float xmin = 0, xmax = 0, zmin = 0, zmax = 0, bottom = 0, top = 0;
    };
    Request request;
    std::uint64_t generation = 0;
    bool complete = false;
    double milliseconds = 0;
    std::vector<Patch> patches;
    std::vector<Batch> batches;
};
struct EnvironmentActor::Progress
{
    Request request;
    std::uint64_t generation = 0;
    std::atomic<std::size_t> completed{ 0 };
    std::mutex mutex;
    std::deque<std::vector<Mesh::Patch>> ready;
    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
};
struct EnvironmentActor::GeometryCache
{
    struct WaterRange { GLint first; GLsizei count; float order, z; };
    struct Entry
    {
        GLint opaqueFirst = 0; GLsizei opaqueCount = 0;
        std::vector<WaterRange> water;
        std::size_t walls = 0;
    };
    WorldPosition anchor;
    std::uint64_t seed = 0;
    bool terraced = true, monochrome = false;
    EnvironmentView view = EnvironmentView::Surface;
    Renderer::RetainedSurface surface;
    std::map<std::array<std::int64_t, 4>, Entry> batches;
    struct DrawBatch { const Mesh* mesh; const Mesh::Batch* batch; };
    std::vector<DrawBatch> drawBatches;
    std::uint64_t activeGeneration = 0, previousGeneration = 0;
    std::size_t activeBatches = 0, previousBatches = 0;
};
EnvironmentActor::EnvironmentActor() : Actor({}, 0, {}), source_(std::make_shared<EnvironmentSampleCache>(kWorldSeed)) {}
EnvironmentActor::~EnvironmentActor() { if (cancel_) cancel_->store(true); }
std::size_t EnvironmentActor::PatchCount() const { return active_ ? active_->patches.size() : 0; }
double EnvironmentActor::PreparationMilliseconds() const { return active_ ? active_->milliseconds : 0; }
std::size_t EnvironmentActor::PreparedCells() const
{ return progress_ ? progress_->completed.load() : PatchCount(); }
std::size_t EnvironmentActor::RequestedCells() const
{
    if (progress_) return static_cast<std::size_t>(progress_->request.radius) * progress_->request.radius * 4;
    return PatchCount();
}
void EnvironmentActor::SetSeed(std::uint64_t seed)
{
    seed_ = seed; cameraSampler_ = EnvironmentGenerator(seed);
    source_ = std::make_shared<EnvironmentSampleCache>(seed);
    lastCamera_ = { (std::numeric_limits<std::int64_t>::max)(), 0 };
    if (cancel_) cancel_->store(true);
    active_.reset();
    previous_.reset();
    referenceReady_ = false;
}
std::shared_ptr<EnvironmentActor::Mesh> EnvironmentActor::Build(Request request, std::shared_ptr<std::atomic_bool> cancel,
    std::shared_ptr<Progress> progress, std::shared_ptr<EnvironmentSampleCache> source)
{
    const auto started = std::chrono::steady_clock::now();
    auto mesh = std::make_shared<Mesh>();
    mesh->request = request;
    mesh->generation = progress->generation;
    std::vector<Mesh::Patch> batch;
    batch.reserve(64);
    std::map<std::pair<int, int>, EnvironmentSample> samples;
    std::map<std::pair<int, int>, float> waterLevels;
    const auto waterLevel = [&](int x, int z)
    {
        const auto key = std::make_pair(x, z);
        const auto cached = waterLevels.find(key);
        if (cached != waterLevels.end()) return cached->second;
        WorldPosition point;
        if (!TryMove(request.center, x * request.step, z * request.step, point)) return 0.0f;
        const float level = source->Get(point, false).waterHeight;
        waterLevels.emplace(key, level); return level;
    };
    const auto sample = [&](int x, int z)
    {
        const auto key = std::make_pair(x, z);
        auto found = samples.find(key);
        if (found != samples.end()) return found->second;
        WorldPosition point;
        const auto centerOffset = request.terraced ? request.step / 2 : 0;
        if (!TryMove(request.center, x * request.step + centerOffset, z * request.step + centerOffset, point)) return EnvironmentSample{};
        const auto value = source->Get(point, request.terraced);
        samples.emplace(key, value); return value;
    };
    const auto buildPatch = [&](int x, int z)
        {
            if (cancel->load()) return false;
            Mesh::Patch patch;
            patch.x = static_cast<float>(x * request.step); patch.z = static_cast<float>(z * request.step);
            if (request.terraced)
            {
                const auto top = sample(x, z);
                patch.samples.fill(top);
                patch.neighbors = { sample(x - 1, z).height, sample(x + 1, z).height,
                    sample(x, z - 1).height, sample(x, z + 1).height };
            }
            else patch.samples = { sample(x, z), sample(x + 1, z), sample(x + 1, z + 1), sample(x, z + 1) };
            patch.center = patch.samples[0];
            patch.center.height = 0; patch.center.moisture = 0; patch.center.rock = 0;
            patch.center.grass = 0; patch.center.soil = 0; patch.center.waterCoverage = 0;
            for (const auto& corner : patch.samples)
            {
                patch.center.height += corner.height * 0.25f; patch.center.moisture += corner.moisture * 0.25f;
                patch.center.rock += corner.rock * 0.25f; patch.center.grass += corner.grass * 0.25f;
                patch.center.soil += corner.soil * 0.25f; patch.center.waterCoverage += corner.waterCoverage * 0.25f;
            }
            const float dx = ((patch.samples[1].height + patch.samples[2].height)
                - (patch.samples[0].height + patch.samples[3].height)) / (2 * request.step);
            const float dz = ((patch.samples[2].height + patch.samples[3].height)
                - (patch.samples[0].height + patch.samples[1].height)) / (2 * request.step);
            patch.center.slope = std::hypot(dx, dz);
            patch.light = Light(dx, dz);
            if (request.terraced && patch.center.waterCoverage > 0.05f)
                patch.waterHeights = { waterLevel(x, z), waterLevel(x + 1, z),
                    waterLevel(x + 1, z + 1), waterLevel(x, z + 1) };
            // Place objects on a fixed world lattice, independent of render LOD.
            if (request.step <= 32)
            {
                WorldPosition point;
                if (TryMove(request.center, x * request.step, z * request.step, point)
                    && FloorMod(point.x, 32) == 0 && FloorMod(point.z, 32) == 0)
                {
                    const auto hash = StableId(request.seed, SeedCategory::Wasteland, GridAt(point, 32), 301, kEnvironmentVersion);
                    const float selection = static_cast<float>(hash & 0xFFFF) / 65535;
                    patch.shrub = patch.samples[0].waterCoverage < 0.05f && selection < patch.samples[0].shrubs * 0.28f;
                    patch.rock = !patch.shrub && patch.samples[0].waterCoverage < 0.05f
                        && selection > 1 - patch.samples[0].rock * 0.22f;
                }
            }
            batch.push_back(patch);
            return true;
        };
    // Publish complete 8x8 batches from the center out. Resolution never changes.
    const int chunkRadius = (request.radius + 7) / 8;
    for (int ring = 0; ring <= chunkRadius; ++ring)
        for (int cz = -ring; cz <= ring; ++cz) for (int cx = -ring; cx <= ring; ++cx)
        {
            if ((std::max)(std::abs(cx), std::abs(cz)) != ring) continue;
            for (int z = (std::max)(-request.radius, cz * 8); z < (std::min)(request.radius, (cz + 1) * 8); ++z)
                for (int x = (std::max)(-request.radius, cx * 8); x < (std::min)(request.radius, (cx + 1) * 8); ++x)
                    if (!buildPatch(x, z)) return nullptr;
            if (batch.empty()) continue;
            const auto count = batch.size();
            {
                std::lock_guard<std::mutex> lock(progress->mutex);
                progress->ready.push_back(std::move(batch));
            }
            progress->completed.fetch_add(count);
            batch = {}; batch.reserve(64);
        }
    mesh->complete = true;
    mesh->milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    return mesh;
}
void EnvironmentActor::Render(Renderer& renderer, const FloatingOrigin&, const CameraView& camera) const
{
    frameWalls_ = 0;
    const EnvironmentParameters parameters;
    constexpr std::int64_t tileSize = 256;
    Request request;
    request.terraced = terraced_;
    request.step = kTerraceCellMeters;
    request.seed = seed_; request.tile = GridAt(camera.position, tileSize);
    request.center = { camera.position.x - FloorMod(camera.position.x, tileSize), camera.position.z - FloorMod(camera.position.z, tileSize) };
    const double groundRadius = camera.width / (3.4641016 * camera.pixelsPerMeter)
        + camera.height / (2.0 * camera.pixelsPerMeter);
    const double heightMargin = 2 * (std::fabs(parameters.baseHeight) + 1.4 * (parameters.continentalRelief
        + parameters.hillRelief + parameters.detailRelief) + parameters.channelDepth);
    const double radius = groundRadius + heightMargin + tileSize * 2;
    // Keep the original cell spacing at every zoom, including startup and movement.
    // Align both mesh and object lattices globally, including when crossing negative coordinates.
    request.center.x -= FloorMod(request.center.x, request.step);
    request.center.z -= FloorMod(request.center.z, request.step);
    request.radius = static_cast<int>(std::ceil(radius / request.step));
    constexpr int maximumRadius = 512; // 1,048,576 original cells; never resample.
    preparationLimited_ = request.radius > maximumRadius;
    request.radius = (std::min)(request.radius, maximumRadius);
    const auto canReuse = [&](const Request& cached)
    {
        if (cached.seed != seed_ || cached.terraced != terraced_ || cached.step != request.step) return false;
        const auto required = static_cast<std::int64_t>(std::ceil((groundRadius + heightMargin) / request.step)) * request.step;
        if (preparationLimited_)
            return cached.radius == maximumRadius && TerrainWindowContains(cached.center, tileSize, camera.position, 0);
        return TerrainWindowContains(cached.center, cached.radius * cached.step, camera.position, required);
    };
    if (pending_.valid() && !cancel_->load() && canReuse(pendingRequest_)) request = pendingRequest_;
    else if (active_ && active_->complete && canReuse(active_->request)) request = active_->request;
    const auto same = [](const Request& a, const Request& b)
    { return a.seed == b.seed && a.terraced == b.terraced && a.step == b.step && a.radius == b.radius && a.tile.x == b.tile.x && a.tile.z == b.tile.z; };
    const auto publish = [&]()
    {
        if (!progress_ || !same(progress_->request, request)) return;
        std::deque<std::vector<Mesh::Patch>> ready;
        {
            std::lock_guard<std::mutex> lock(progress_->mutex);
            ready.swap(progress_->ready);
        }
        if (ready.empty()) return;
        if (!active_ || active_->generation != progress_->generation)
        {
            if (active_ && active_->request.seed == progress_->request.seed
                && active_->request.terraced == progress_->request.terraced)
            {
                if (active_->complete || !previous_) previous_ = active_;
            }
            else previous_.reset();
            active_ = std::make_shared<Mesh>();
            active_->request = progress_->request; active_->generation = progress_->generation;
            firstDisplayMilliseconds_ = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - progress_->started).count();
            std::cout << "First original terrain batch: " << firstDisplayMilliseconds_ << " ms\n";
        }
        for (auto& part : ready)
        {
            Mesh::Batch bounds;
            bounds.first = active_->patches.size(); bounds.count = part.size();
            bounds.xmin = bounds.xmax = part.front().x; bounds.zmin = bounds.zmax = part.front().z;
            bounds.bottom = bounds.top = part.front().samples[0].height;
            for (const auto& patch : part)
            {
                bounds.xmin = (std::min)(bounds.xmin, patch.x); bounds.xmax = (std::max)(bounds.xmax, patch.x + request.step);
                bounds.zmin = (std::min)(bounds.zmin, patch.z); bounds.zmax = (std::max)(bounds.zmax, patch.z + request.step);
                for (const auto& sample : patch.samples)
                {
                    bounds.bottom = (std::min)(bounds.bottom, sample.height);
                    bounds.top = (std::max)(bounds.top, (std::max)(sample.height + 3, sample.waterHeight));
                }
                if (request.terraced)
                    for (const float neighbor : patch.neighbors) bounds.bottom = (std::min)(bounds.bottom, neighbor);
                for (const float level : patch.waterHeights) bounds.top = (std::max)(bounds.top, level);
            }
            active_->batches.push_back(bounds);
            active_->patches.insert(active_->patches.end(),
                std::make_move_iterator(part.begin()), std::make_move_iterator(part.end()));
        }
    };
    publish();
    if (pending_.valid() && pending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            auto completed = pending_.get();
            if (completed && same(completed->request, request))
            {
                publish();
                if (active_ && active_->generation == completed->generation)
                { active_->milliseconds = completed->milliseconds; active_->complete = true; previous_.reset(); }
            }
        }
        catch (const std::exception& error) { std::cerr << "Environment preparation failed: " << error.what() << '\n'; }
    }
    if (pending_.valid()) { if (!same(pendingRequest_, request)) cancel_->store(true); }
    else if (!active_ || !active_->complete || !same(active_->request, request))
    {
        pendingRequest_ = request; cancel_ = std::make_shared<std::atomic_bool>(false);
        progress_ = std::make_shared<Progress>(); progress_->request = request;
        progress_->generation = ++nextGeneration_;
        pending_ = std::async(std::launch::async, Build, request, cancel_, progress_, source_);
    }
    WorldPosition cameraCell = camera.position;
    TryMove(camera.position, camera.offset.x < 0 ? -1 : 0, camera.offset.z < 0 ? -1 : 0, cameraCell);
    if (lastCamera_.x != cameraCell.x || lastCamera_.z != cameraCell.z)
    {
        for (int i = 0; i < 4; ++i)
        {
            WorldPosition point = cameraCell;
            TryMove(cameraCell, (i == 1 || i == 2) ? 1 : 0, i >= 2 ? 1 : 0, point);
            cameraCorners_[i] = cameraSampler_.HeightAt(point);
        }
        lastCamera_ = cameraCell;
        terraceCameraHeight_ = PresentedGroundHeight(cameraSampler_, cameraCell);
    }
    const float fx = camera.offset.x < 0 ? camera.offset.x + 1 : camera.offset.x;
    const float fz = camera.offset.z < 0 ? camera.offset.z + 1 : camera.offset.z;
    const float continuousHeight = (cameraCorners_[0] * (1 - fx) + cameraCorners_[1] * fx) * (1 - fz)
        + (cameraCorners_[3] * (1 - fx) + cameraCorners_[2] * fx) * fz;
    const bool showTerraces = active_ ? active_->request.terraced : terraced_;
    const float targetHeight = showTerraces ? terraceCameraHeight_ : continuousHeight;
    const auto now = std::chrono::steady_clock::now();
    const float elapsed = static_cast<float>(std::chrono::duration<double>(now - lastFrame_).count());
    lastFrame_ = now;
    if (!referenceReady_) { cameraHeight_ = targetHeight; referenceReady_ = true; }
    else cameraHeight_ += (targetHeight - cameraHeight_) * (1 - std::exp(-(std::min)(elapsed, 0.1f) / 0.18f));
    if (!active_) return;
    if (!geometry_ || geometry_->seed != active_->request.seed || geometry_->terraced != active_->request.terraced
        || geometry_->view != view_ || geometry_->monochrome != monochrome_
        || !TerrainWindowContains(geometry_->anchor, 8192, camera.position, 0))
    {
        geometry_ = std::make_unique<GeometryCache>();
        geometry_->anchor = { camera.position.x - FloorMod(camera.position.x, 8192),
            camera.position.z - FloorMod(camera.position.z, 8192) };
        geometry_->seed = active_->request.seed; geometry_->terraced = active_->request.terraced;
        geometry_->view = view_; geometry_->monochrome = monochrome_;
    }
    auto& cache = *geometry_;
    const float step = static_cast<float>(active_->request.step);
    const auto append = [&](const std::array<Renderer::SurfaceVertex, 4>& quad)
    {
        constexpr int indices[] = { 0, 1, 2, 0, 2, 3 };
        for (const int index : indices) cache.surface.vertices.push_back(quad[index]);
    };
    std::vector<GLint> opaqueStarts, waterStarts;
    std::vector<GLsizei> opaqueCounts, waterCounts;
    std::vector<GeometryCache::WaterRange> visibleWater;
    const auto previousGeneration = previous_ ? previous_->generation : 0;
    const auto previousBatches = previous_ ? previous_->batches.size() : 0;
    if (cache.activeGeneration != active_->generation || cache.activeBatches != active_->batches.size()
        || cache.previousGeneration != previousGeneration || cache.previousBatches != previousBatches)
    {
        std::map<std::pair<std::int64_t, std::int64_t>, GeometryCache::DrawBatch> selected;
        const auto collect = [&](const std::shared_ptr<Mesh>& mesh)
        {
            if (!mesh) return;
            for (const auto& batch : mesh->batches)
            {
                WorldPosition point;
                if (!TryMove(mesh->request.center, static_cast<std::int64_t>(batch.xmin), static_cast<std::int64_t>(batch.zmin), point)) continue;
                const auto cell = GridAt(point, 128);
                const auto key = std::make_pair(cell.x, cell.z);
                const auto found = selected.find(key);
                // Prefer a complete chunk over a clipped edge, and newer data on equal coverage.
                if (found == selected.end() || batch.count >= found->second.batch->count)
                    selected[key] = { mesh.get(), &batch };
            }
        };
        collect(previous_); collect(active_);
        cache.drawBatches.clear(); cache.drawBatches.reserve(selected.size());
        for (const auto& item : selected) cache.drawBatches.push_back(item.second);
        cache.activeGeneration = active_->generation; cache.activeBatches = active_->batches.size();
        cache.previousGeneration = previousGeneration; cache.previousBatches = previousBatches;
    }
    for (const auto& item : cache.drawBatches)
    {
        const auto& mesh = *item.mesh;
        const auto& batch = *item.batch;
        const float offsetX = LocalDifference(mesh.request.center.x, camera.position.x) - camera.offset.x;
        const float offsetZ = LocalDifference(mesh.request.center.z, camera.position.z) - camera.offset.z;
        const float toAnchorX = LocalDifference(mesh.request.center.x, cache.anchor.x);
        const float toAnchorZ = LocalDifference(mesh.request.center.z, cache.anchor.z);
        const auto screen = [&](float x, float z, float height)
        { return ProjectElevated(x + offsetX, z + offsetZ, height - cameraHeight_, camera.pixelsPerMeter); };
        const auto project = [&](float x, float z, float height)
        { return ProjectElevated(x + toAnchorX, z + toAnchorZ, height, 1); };
        const auto depth = [&](float x, float z, float height)
        { return TerrainViewDepth(x + toAnchorX, z + toAnchorZ, height); };
        const float padding = 3 * camera.pixelsPerMeter;
        const float left = screen(batch.xmin, batch.zmax, batch.bottom).x - padding;
        const float right = screen(batch.xmax, batch.zmin, batch.bottom).x + padding;
        const float bottom = screen(batch.xmin, batch.zmin, batch.bottom).y - padding;
        const float top = screen(batch.xmax, batch.zmax, batch.top).y + padding;
        const ScreenPoint corners[4] = { { left, bottom }, { right, bottom }, { right, top }, { left, top } };
        if (!IntersectsView(corners, camera)) continue;
        WorldPosition minimum, maximum;
        if (!TryMove(mesh.request.center, static_cast<std::int64_t>(batch.xmin), static_cast<std::int64_t>(batch.zmin), minimum)
            || !TryMove(mesh.request.center, static_cast<std::int64_t>(batch.xmax), static_cast<std::int64_t>(batch.zmax), maximum)) continue;
        const std::array<std::int64_t, 4> key{ minimum.x, minimum.z, maximum.x, maximum.z };
        auto found = cache.batches.find(key);
        if (found == cache.batches.end())
        {
            GeometryCache::Entry entry;
            entry.opaqueFirst = static_cast<GLint>(cache.surface.vertices.size());
            std::vector<Renderer::SurfaceVertex> water;
            for (std::size_t index = batch.first; index < batch.first + batch.count; ++index)
            {
                const auto& patch = mesh.patches[index];
                const float x = patch.x, z = patch.z;
                std::array<Renderer::SurfaceVertex, 4> vertices;
                for (int i = 0; i < 4; ++i)
                {
                    const float px = x + ((i == 1 || i == 2) ? step : 0), pz = z + (i >= 2 ? step : 0);
                    auto color = GroundColor(patch.samples[i], view_);
                    if (monochrome_) color = { 0.68f, 0.70f, 0.72f };
                    const float shade = view_ == EnvironmentView::Surface ? patch.light : 1;
                    vertices[i] = { project(px, pz, patch.samples[i].height), depth(px, pz, patch.samples[i].height),
                        color.r * shade, color.g * shade, color.b * shade, 1 };
                }
                append(vertices);
                if (active_->request.terraced)
                {
                    const float upper = patch.samples[0].height;
                    const float edges[4][4] = {
                        { x, z, x, z + step }, { x + step, z + step, x + step, z },
                        { x + step, z, x, z }, { x, z + step, x + step, z + step }
                    };
                    constexpr float shades[] = { 0.68f, 0.52f, 0.48f, 0.58f };
                    auto color = Mix(GroundColor(patch.center, view_), { 0.35f, 0.31f, 0.26f }, 0.4f);
                    if (monochrome_) color = { 0.68f, 0.70f, 0.72f };
                    for (int edge = 0; edge < 4; ++edge)
                    {
                        if (upper <= patch.neighbors[edge]) continue;
                        const auto wall = TerraceWall(edges[edge][0], edges[edge][1], edges[edge][2], edges[edge][3],
                            patch.neighbors[edge], upper);
                        for (int i = 0; i < 4; ++i)
                        {
                            const float shade = shades[edge] * (i < 2 ? 0.78f : 1.0f);
                            vertices[i] = { project(wall[i].x, wall[i].z, wall[i].height), depth(wall[i].x, wall[i].z, wall[i].height),
                                color.r * shade, color.g * shade, color.b * shade, 1 };
                        }
                        append(vertices); ++entry.walls;
                    }
                }
                if (view_ == EnvironmentView::Surface && (patch.shrub || patch.rock))
                {
                    const auto base = project(x, z, patch.samples[0].height);
                    const float size = patch.rock ? 3.0f : 2.0f;
                    const ScreenPoint shape[4] = { { base.x - size, base.y }, { base.x, base.y - size * 0.2f },
                        { base.x + size, base.y }, { base.x, base.y + size } };
                    const SurfaceColor color = patch.rock ? SurfaceColor{ 0.44f, 0.44f, 0.40f } : SurfaceColor{ 0.16f, 0.29f, 0.12f };
                    for (int i = 0; i < 4; ++i)
                        vertices[i] = { shape[i], depth(x, z, patch.samples[0].height) - 0.03f, color.r, color.g, color.b, 1 };
                    append(vertices);
                }
                if (view_ == EnvironmentView::Surface && patch.center.waterCoverage > 0.05f)
                {
                    entry.water.push_back({ static_cast<GLint>(water.size()), 6, x + z + toAnchorX + toAnchorZ, z + toAnchorZ });
                    for (int i = 0; i < 4; ++i)
                    {
                        const auto& sample = patch.samples[i];
                        const float level = active_->request.terraced ? patch.waterHeights[i] : sample.waterHeight;
                        const float height = (std::max)(sample.height + 0.03f, level);
                        float coverage = sample.waterCoverage;
                        if (active_->request.terraced)
                        {
                            coverage = Clamp((level - sample.height) / 0.6f);
                            coverage = coverage * coverage * (3 - 2 * coverage);
                        }
                        const float px = x + ((i == 1 || i == 2) ? step : 0), pz = z + (i >= 2 ? step : 0);
                        vertices[i] = { project(px, pz, height), depth(px, pz, height) - 0.02f,
                            0.10f, 0.31f + sample.moisture * 0.04f, 0.40f, coverage * 0.85f };
                    }
                    constexpr int indices[] = { 0, 1, 2, 0, 2, 3 };
                    for (const int i : indices) water.push_back(vertices[i]);
                }
            }
            entry.opaqueCount = static_cast<GLsizei>(cache.surface.vertices.size()) - entry.opaqueFirst;
            const auto waterFirst = static_cast<GLint>(cache.surface.vertices.size());
            for (auto& range : entry.water) range.first += waterFirst;
            cache.surface.vertices.insert(cache.surface.vertices.end(), water.begin(), water.end());
            found = cache.batches.emplace(key, std::move(entry)).first;
        }
        const auto& entry = found->second;
        opaqueStarts.push_back(entry.opaqueFirst); opaqueCounts.push_back(entry.opaqueCount);
        frameWalls_ += entry.walls;
        visibleWater.insert(visibleWater.end(), entry.water.begin(), entry.water.end());
    }
    std::sort(visibleWater.begin(), visibleWater.end(), [](const GeometryCache::WaterRange& a, const GeometryCache::WaterRange& b)
    { return a.order != b.order ? a.order > b.order : a.z < b.z; });
    for (const auto& range : visibleWater) { waterStarts.push_back(range.first); waterCounts.push_back(range.count); }
    const float range = 8 * (active_->request.radius * step + static_cast<float>(heightMargin));
    const auto transform = MakeTerrainViewTransform(cache.anchor, camera, cameraHeight_, range);
    renderer.DrawRetainedSurface(cache.surface, opaqueStarts, opaqueCounts, transform, false);
    renderer.DrawRetainedSurface(cache.surface, waterStarts, waterCounts, transform, true);
}
}
