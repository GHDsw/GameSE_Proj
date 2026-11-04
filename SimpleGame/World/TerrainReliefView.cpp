#include "stdafx.h"

#include "TerrainReliefView.h"

#include <algorithm>
#include <cstdint>
#include <array>
#include <map>
#include <chrono>
#include <future>
#include <atomic>
#include <unordered_map>
#include <Windows.h>

#include "ViewProjection.h"
#include "TerrainRenderMath.h"

namespace world
{
namespace
{
struct Color
{
    float r;
    float g;
    float b;
};

float Clamp01(float value)
{
    return (std::max)(0.0f, (std::min)(1.0f, value));
}

Color BiomeColor(const TerrainSample& sample)
{
    if (sample.ocean || sample.river)
        return { 0.04f, 0.25f, 0.55f };
    switch (sample.biome)
    {
    case BiomeType::Desert: return { 0.55f, 0.42f, 0.25f };
    case BiomeType::DryPlain: return { 0.42f, 0.37f, 0.25f };
    case BiomeType::Grassland: return { 0.24f, 0.49f, 0.28f };
    case BiomeType::Forest: return { 0.10f, 0.36f, 0.22f };
    case BiomeType::Mountain: return { 0.48f, 0.48f, 0.49f };
    case BiomeType::Wetland: return { 0.14f, 0.39f, 0.39f };
    case BiomeType::Coastal: return { 0.50f, 0.53f, 0.40f };
    }
    return { 1.0f, 0.0f, 1.0f };
}

Color SampleColor(const TerrainSample& sample, TerrainViewMode mode)
{
    if (mode == TerrainViewMode::MountainZone)
        return { sample.mountainZone, sample.mountainZone, sample.mountainZone };
    if (mode == TerrainViewMode::Continentalness || mode == TerrainViewMode::Erosion
        || mode == TerrainViewMode::PeaksAndValleys)
    {
        const float value = mode == TerrainViewMode::Continentalness ? 0.5f + 0.5f * sample.continentalness
            : mode == TerrainViewMode::Erosion ? sample.erosion : 0.5f + 0.5f * sample.peaksAndValleys;
        const float gray = Clamp01(value);
        return { gray, gray, gray };
    }
    if (mode == TerrainViewMode::Elevation)
    {
        if (sample.ocean)
            return { 0.04f, 0.12f, 0.35f };
        const float height = Clamp01((sample.elevationMeters + 80.0f) / 1100.0f);
        return { 0.12f + 0.78f * height,
            0.12f + 0.78f * height, 0.12f + 0.78f * height };
    }
    if (mode == TerrainViewMode::Moisture)
    {
        if (sample.ocean || sample.river)
            return { 0.02f, 0.25f, 0.62f };
        return { 0.45f * (1.0f - sample.moisture),
            0.20f + 0.50f * sample.moisture,
            0.12f + 0.47f * sample.moisture };
    }
    if (mode == TerrainViewMode::Temperature)
        return { 0.08f + 0.75f * sample.temperature,
            0.25f + 0.30f * (1.0f - sample.temperature),
            0.75f * (1.0f - sample.temperature) };
    if (mode == TerrainViewMode::Resources)
        return { 0.10f + 0.75f * sample.resources,
            0.12f + 0.53f * sample.resources, 0.11f };
    if (mode == TerrainViewMode::Hazard)
        return { 0.10f + 0.85f * sample.hazard,
            0.37f * (1.0f - sample.hazard),
            0.20f * (1.0f - sample.hazard) };
    if (mode == TerrainViewMode::HumanEnvironment)
    {
        if (sample.ocean)
            return { 0.04f, 0.12f, 0.35f };
        switch (sample.environment)
        {
        case EnvironmentType::IndustrialPolluted: return { 0.42f, 0.40f, 0.32f };
        case EnvironmentType::NuclearWasteland: return { 0.70f, 0.12f, 0.16f };
        case EnvironmentType::AbandonedAgriculture: return { 0.57f, 0.50f, 0.15f };
        case EnvironmentType::MegaLandfill: return { 0.36f, 0.22f, 0.42f };
        case EnvironmentType::CorporateTerritory: return { 0.12f, 0.55f, 0.67f };
        case EnvironmentType::Natural: break;
        }
    }
    return BiomeColor(sample);
}

struct SurfaceVertex { float x, z, height, light; };
struct SurfacePatch { std::array<SurfaceVertex, 4> vertices; Color color; };

struct MeshRequest
{
    TerrainGenerator terrain;
    WorldPosition focus{};
    GridCoordinate tile{};
    std::int64_t spacing = 32, cacheMeters = 128;
    float scale = 1;
    int viewport = 800;
    TerrainViewMode mode = TerrainViewMode::Biome;
    bool relief = true, monochrome = false;
};

bool SameSettings(const MeshRequest& a, const MeshRequest& b)
{
    return a.terrain.Seed() == b.terrain.Seed() && a.terrain.Version() == b.terrain.Version()
        && a.spacing == b.spacing && a.cacheMeters == b.cacheMeters && a.scale == b.scale && a.viewport == b.viewport
        && a.mode == b.mode && a.relief == b.relief && a.monochrome == b.monochrome;
}
bool SameRequest(const MeshRequest& a, const MeshRequest& b)
{ return SameSettings(a, b) && a.tile.x == b.tile.x && a.tile.z == b.tile.z; }

struct Batch
{
    GLint first = 0;
    GLsizei count = 0;
    float xmin = 0, xmax = 0, ymin = 0, ymax = 0;
};
struct MeshResult
{
    MeshRequest request;
    WorldPosition base{};
    float range = 1;
    std::vector<ColoredVertex> vertices;
    std::vector<Batch> batches;
    double buildMilliseconds = 0;
    std::size_t patchCount = 0, heightHits = 0;
};
struct TerrainFrame
{
    float fractionX = 0, fractionZ = 0, reference = 0;
    TerrainViewMetrics metrics;
};

struct PositionHash
{
    std::size_t operator()(const std::pair<std::int64_t, std::int64_t>& p) const
    { return static_cast<std::size_t>(Mix64(static_cast<std::uint64_t>(p.first)) ^ Mix64(static_cast<std::uint64_t>(p.second) + 17)); }
};
struct MeshSourceCache
{
    using Key = std::pair<std::int64_t, std::int64_t>;
    std::unordered_map<Key, float, PositionHash> heights;
    std::unordered_map<Key, TerrainSample, PositionHash> samples;
    std::uint64_t seed = 0;
    std::uint32_t version = 0;
    std::size_t hits = 0;
    void Begin(const TerrainGenerator& terrain)
    {
        if (seed != terrain.Seed() || version != terrain.Version()) { heights.clear(); samples.clear(); }
        if (heights.size() > 200000) heights.clear();
        if (samples.size() > 100000) samples.clear();
        seed = terrain.Seed(); version = terrain.Version(); hits = 0;
    }
    float Height(const TerrainGenerator& terrain, WorldPosition p)
    {
        if (terrain.Terraced()) p = TerrainCellCenter(p);
        const Key key{ p.x, p.z };
        const auto found = heights.find(key);
        if (found != heights.end()) { ++hits; return found->second; }
        return heights.emplace(key, (std::max)(terrain.WaterLevel(), terrain.ElevationAt(p))).first->second;
    }
    TerrainSample Sample(const TerrainGenerator& terrain, WorldPosition p)
    {
        if (terrain.Terraced()) p = TerrainCellCenter(p);
        const Key key{ p.x, p.z };
        const auto found = samples.find(key);
        if (found != samples.end()) return found->second;
        return samples.emplace(key, terrain.Sample(p)).first->second;
    }
};

class TerrainMeshActor final : public Actor
{
public:
    TerrainMeshActor(std::shared_ptr<MeshResult> mesh, TerrainFrame* frame)
        : Actor(mesh->base, 0, {}), mesh_(std::move(mesh)), frame_(frame) {}
    ~TerrainMeshActor() override
    { if (buffer_ && wglGetCurrentContext()) glDeleteBuffers(1, &buffer_); }

    void Render(Renderer& renderer, const FloatingOrigin&, WorldPosition camera, float scale, int) const override
    {
        FloatingOrigin cameraOrigin;
        cameraOrigin.Rebase(camera);
        float x, z, cx, cz;
        if (!cameraOrigin.TryToLocal(Position(), x, z) || !cameraOrigin.TryToLocal(camera, cx, cz)) return;
        if (!buffer_) buffer_ = renderer.UploadTerrainMesh(mesh_->vertices);
        const float dx = x - cx - frame_->fractionX, dz = z - cz - frame_->fractionZ;
        const auto ground = ProjectGround(dx, dz, 1);
        const float reference = mesh_->request.relief ? frame_->reference : 0;
        const float tx = ground.x, ty = ground.y - reference;
        starts_.clear(); counts_.clear();
        const float halfView = mesh_->request.viewport / (2 * scale);
        for (const auto& batch : mesh_->batches)
        {
            if (batch.xmax + tx < -halfView || batch.xmin + tx > halfView
                || batch.ymax + ty < -halfView || batch.ymin + ty > halfView) continue;
            starts_.push_back(batch.first); counts_.push_back(batch.count);
        }
        frame_->metrics.visibleBatches = starts_.size();
        frame_->metrics.totalBatches = mesh_->batches.size();
        const float clipScale = 2 * scale / mesh_->request.viewport;
        renderer.DrawTerrainMesh(buffer_, starts_, counts_, tx * clipScale, ty * clipScale,
            clipScale, 1 / mesh_->range, (dx + dz + reference) / mesh_->range);
    }
private:
    std::shared_ptr<MeshResult> mesh_;
    TerrainFrame* frame_;
    mutable GLuint buffer_ = 0;
    mutable std::vector<GLint> starts_;
    mutable std::vector<GLsizei> counts_;
};
}

namespace
{
std::shared_ptr<MeshResult> BuildMesh(const MeshRequest& request, const std::shared_ptr<MeshSourceCache>& source,
    const std::shared_ptr<std::atomic_bool>& cancel)
{
    const auto& terrain = request.terrain;
    const auto focus = request.focus;
    const auto tileSize = request.spacing;
    const float pixelsPerMeter = request.scale;
    const int viewportSize = request.viewport;
    const auto mode = request.mode;
    const bool relief = request.relief, monochrome = request.monochrome;
    source->Begin(terrain);
    auto result = std::make_shared<MeshResult>();
    result->request = request;
    const bool stepped = relief && terrain.Terraced();

    // Reuse a padded mesh while moving inside one cache cell. The height
    // envelope covers every surface that can project into the viewport.
    const auto cacheMeters = (std::max)(tileSize, std::int64_t{ 128 });
    const float displacement = relief ? 2 * terrain.ElevationMagnitudeBound() : 0;
    const int radius = static_cast<int>(std::ceil((viewportSize * 0.8f / pixelsPerMeter
        + displacement + 4 * cacheMeters) / tileSize)) + 3;
    const int horizontal = static_cast<int>(std::ceil((viewportSize / (1.7320508f * pixelsPerMeter)
        + 4 * cacheMeters) / tileSize)) + 3;
    {
        const auto start = std::chrono::steady_clock::now();
        WorldPosition base;
        if (!TryMove(focus, -FloorMod(focus.x, cacheMeters), -FloorMod(focus.z, cacheMeters), base)) return {};
        std::map<std::pair<std::int64_t, std::int64_t>, float> heights;
        const auto height = [&](int x, int z)
        {
            if (!relief) return 0.0f;
            const auto key = std::make_pair(x * tileSize, z * tileSize);
            auto found = heights.find(key);
            if (found == heights.end())
            {
                WorldPosition p;
                const auto offset = stepped ? tileSize / 2 : 0;
                const float value = TryMove(base, key.first + offset, key.second + offset, p)
                    ? source->Height(terrain, p) : terrain.WaterLevel();
                found = heights.emplace(key, value).first;
            }
            return found->second;
        };
        float referenceMin = height(0, 0), referenceMax = referenceMin;
        const int cacheCells = static_cast<int>(cacheMeters / tileSize);
        for (int z = -2 * cacheCells; z <= 3 * cacheCells; ++z)
        for (int x = -2 * cacheCells; x <= 3 * cacheCells; ++x)
        {
            referenceMin = (std::min)(referenceMin, height(x, z));
            referenceMax = (std::max)(referenceMax, height(x, z));
        }
        if (stepped && tileSize > kTerrainCellMeters)
        {
            // A coarse cell's center does not bound every fine terrace below it.
            referenceMin = -terrain.ElevationMagnitudeBound();
            referenceMax = terrain.ElevationMagnitudeBound();
        }
        const float paddedViewport = viewportSize + 2 * pixelsPerMeter
            * (4 * cacheMeters + referenceMax - referenceMin);
        std::map<std::pair<int, int>, float> lights;
        const auto light = [&](int x, int z)
        {
            const auto key = std::make_pair(x, z);
            auto found = lights.find(key);
            if (found == lights.end())
            {
                WorldPosition p;
                TerrainSurface surface;
                const bool valid = TryMove(base, x * tileSize, z * tileSize, p) && terrain.TrySurface(p, surface);
                const float value = valid && !surface.underwater ? TerrainLight(surface.slopeX, surface.slopeZ) : TerrainLight(0, 0);
                found = lights.emplace(key, value).first;
            }
            return found->second;
        };
        std::vector<SurfacePatch> patches;
        const auto appendWall = [&](float x0, float z0, float x1, float z1, float a, float b, float light)
        {
            if (a == b) return;
            SurfacePatch wall;
            const auto vertices = TerrainStepWall(x0, z0, x1, z1, a, b);
            ScreenPoint candidate[4];
            for (int i = 0; i < 4; ++i)
            {
                wall.vertices[i] = { vertices[i].x, vertices[i].z, vertices[i].height, light };
                candidate[i] = ProjectElevated(vertices[i].x, vertices[i].z, vertices[i].height - referenceMin, pixelsPerMeter);
            }
            if (!TerrainQuadVisible(candidate, paddedViewport)) return;
            wall.color = monochrome ? Color{ 0.65f, 0.65f, 0.65f } : Color{ 0.40f, 0.32f, 0.26f };
            patches.push_back(wall);
        };
        for (int depth = -2 * radius; depth <= 2 * radius; ++depth)
        for (int dx = (std::max)(-radius, depth / 2 - horizontal);
            dx <= (std::min)(radius, depth / 2 + horizontal); ++dx)
        {
            if (cancel->load(std::memory_order_relaxed)) return {};
            const int dz = depth - dx;
            if (dz < -radius || dz > radius) continue;
            WorldPosition p, edge;
            if (!TryMove(base, dx * tileSize + tileSize / 2, dz * tileSize + tileSize / 2, p)
                || !TryMove(base, (dx + 1) * tileSize, (dz + 1) * tileSize, edge)
                || !TryMove(base, dx * tileSize, dz * tileSize, edge)) continue;
            SurfacePatch patch;
            const float terraceHeight = height(dx, dz);
            if (stepped)
            {
                const float x = static_cast<float>(dx * tileSize), z = static_cast<float>(dz * tileSize);
                const float size = static_cast<float>(tileSize);
                // Own only the +X/+Z boundary: each shared edge emits one wall.
                // Cull walls independently, even when their upper face is offscreen.
                appendWall(x + size, z, x + size, z + size, terraceHeight, height(dx + 1, dz), 0.62f);
                appendWall(x, z + size, x + size, z + size, terraceHeight, height(dx, dz + 1), 0.43f);
            }
            constexpr int xs[] = { 0, 1, 1, 0 }, zs[] = { 0, 0, 1, 1 };
            ScreenPoint candidate[4];
            for (int i = 0; i < 4; ++i)
            {
                const int x = dx + xs[i], z = dz + zs[i];
                const float vertexHeight = stepped ? terraceHeight : height(x, z);
                patch.vertices[i] = { static_cast<float>(x * tileSize), static_cast<float>(z * tileSize), vertexHeight, TerrainLight(0, 0) };
                candidate[i] = ProjectElevated(patch.vertices[i].x, patch.vertices[i].z,
                    relief ? vertexHeight - referenceMin : 0, pixelsPerMeter);
            }
            if (!TerrainQuadVisible(candidate, paddedViewport)) continue;
            patch.color = monochrome ? Color{ 0.65f, 0.65f, 0.65f } : SampleColor(source->Sample(terrain, p), mode);
            if (relief && !stepped) for (int i = 0; i < 4; ++i) patch.vertices[i].light = light(dx + xs[i], dz + zs[i]);
            patches.push_back(patch);
        }
        result->patchCount = patches.size();
        result->base = base;
        result->range = 4 * (radius + 1) * static_cast<float>(tileSize) + displacement + 4 * cacheMeters + 1;
        std::map<std::pair<int, int>, std::vector<ColoredVertex>> groups;
        constexpr int indices[] = { 0, 1, 2, 0, 2, 3 };
        for (const auto& patch : patches)
        {
            if (cancel->load(std::memory_order_relaxed)) return {};
            const auto key = std::make_pair(static_cast<int>(std::floor(patch.vertices[0].x / (8 * tileSize))),
                static_cast<int>(std::floor(patch.vertices[0].z / (8 * tileSize))));
            auto& vertices = groups[key];
            for (const auto i : indices)
            {
                const auto& v = patch.vertices[i];
                const float height = relief ? v.height : 0;
                const auto point = ProjectElevated(v.x, v.z, height, 1);
                const float light = relief ? v.light : 1;
                vertices.push_back({ point.x, point.y, v.x + v.z - height,
                    patch.color.r * light, patch.color.g * light, patch.color.b * light });
            }
        }
        result->vertices.reserve(patches.size() * 6);
        for (const auto& group : groups)
        {
            Batch batch;
            batch.first = static_cast<GLint>(result->vertices.size());
            batch.count = static_cast<GLsizei>(group.second.size());
            batch.xmin = batch.xmax = group.second.front().x;
            batch.ymin = batch.ymax = group.second.front().y;
            for (const auto& v : group.second)
            {
                batch.xmin = (std::min)(batch.xmin, v.x); batch.xmax = (std::max)(batch.xmax, v.x);
                batch.ymin = (std::min)(batch.ymin, v.y); batch.ymax = (std::max)(batch.ymax, v.y);
            }
            result->vertices.insert(result->vertices.end(), group.second.begin(), group.second.end());
            result->batches.push_back(batch);
        }
        result->heightHits = source->hits;
        result->buildMilliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }
    return result;
}
}

class TerrainReliefState
{
public:
    SceneGraph scene;
    TerrainFrame frame;
    std::shared_ptr<MeshResult> active;
    std::future<std::shared_ptr<MeshResult>> pending;
    MeshRequest pendingRequest;
    std::shared_ptr<std::atomic_bool> cancel;
    std::shared_ptr<MeshSourceCache> source = std::make_shared<MeshSourceCache>();
    std::chrono::steady_clock::time_point lastFrame = std::chrono::steady_clock::now();
    bool referenceReady = false;
    ~TerrainReliefState() { if (cancel) cancel->store(true); }
};

TerrainReliefView::TerrainReliefView() : state_(std::make_unique<TerrainReliefState>()) {}
TerrainReliefView::~TerrainReliefView() = default;
void TerrainReliefView::Shutdown() { state_.reset(); }
TerrainViewMetrics TerrainReliefView::Metrics() const { return state_ ? state_->frame.metrics : TerrainViewMetrics{}; }
float TerrainReliefView::DisplayScale(float fallback) const { return state_ && state_->active ? state_->active->request.scale : fallback; }

void TerrainReliefView::Render(Renderer& renderer, const TerrainGenerator& terrain,
    WorldPosition focus, float pixelsPerMeter, int viewportSize, TerrainViewMode mode, bool relief, bool monochrome,
    float fractionX, float fractionZ, float velocityX, float velocityZ) const
{
    if (!state_ || !(pixelsPerMeter > 0) || viewportSize <= 0) return;
    auto& state = *state_;
    MeshRequest request;
    request.terrain = terrain; request.focus = focus; request.scale = pixelsPerMeter;
    request.viewport = viewportSize; request.mode = mode; request.relief = relief; request.monochrome = monochrome;
    auto& spacing = request.spacing;
    spacing = 128;
    while (spacing > 16 && spacing * pixelsPerMeter > 48) spacing /= 2;
    while (spacing < 16384 && spacing * pixelsPerMeter < 20) spacing *= 2;
    if (relief && terrain.Terraced())
    {
        spacing = kTerrainCellMeters;
        if (pixelsPerMeter < 0.125f) while (spacing < 16384 && spacing * pixelsPerMeter < 20) spacing *= 2;
    }
    request.cacheMeters = (std::max)(spacing, std::int64_t{ 128 });
    const auto screenVelocity = ProjectGround(velocityX, velocityZ, pixelsPerMeter);
    const float screenSpeed = std::hypot(screenVelocity.x, screenVelocity.y);
    const bool moving = screenSpeed > 1;
    const bool fastPan = screenSpeed > 720 && pixelsPerMeter < 1;
    if (moving)
    {
        // During inspection, use map-level geometry until input stops.
        // The authoritative 32m/24m terrain and movement remain unchanged.
        const float minimumPixels = fastPan ? 24.0f : 16.0f;
        while (spacing < 16384 && spacing * pixelsPerMeter < minimumPixels) spacing *= 2;
        request.cacheMeters = (std::max)(spacing, std::int64_t{ fastPan ? 512 : 256 });
    }
    const auto lead = [&](float velocity) { return static_cast<std::int64_t>(std::round((std::max)(-static_cast<float>(request.cacheMeters),
        (std::min)(static_cast<float>(request.cacheMeters), velocity * 0.25f)))); };
    WorldPosition predicted;
    if (TryMove(focus, lead(velocityX), lead(velocityZ), predicted)) request.focus = predicted;
    request.tile = GridAt(request.focus, request.cacheMeters);
    const auto withinCache = [](const MeshRequest& a, const MeshRequest& b)
    { return std::llabs(a.tile.x - b.tile.x) <= 2 && std::llabs(a.tile.z - b.tile.z) <= 2; };
    if (state.pending.valid() && state.pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            auto mesh = state.pending.get();
            if (mesh && SameSettings(mesh->request, request) && withinCache(mesh->request, request))
            {
                state.scene.Clear(); state.active = mesh;
                state.scene.AddRootActor(std::make_unique<TerrainMeshActor>(mesh, &state.frame));
                state.frame.metrics.buildMilliseconds = mesh->buildMilliseconds;
                state.frame.metrics.patches = mesh->patchCount;
                state.frame.metrics.cachedHeightHits = mesh->heightHits;
            }
        }
        catch (const std::exception& error) { std::cerr << "Terrain preparation failed: " << error.what() << '\n'; }
    }
    if (state.pending.valid())
    {
        if (!SameSettings(state.pendingRequest, request) || !withinCache(state.pendingRequest, request)) state.cancel->store(true);
    }
    else if (!state.active || !SameRequest(state.active->request, request))
    {
        state.cancel = std::make_shared<std::atomic_bool>(false);
        state.pendingRequest = request;
        state.pending = std::async(std::launch::async, BuildMesh, request, state.source, state.cancel);
    }
    state.frame.metrics.preparing = state.pending.valid();
    state.frame.fractionX = fractionX; state.frame.fractionZ = fractionZ;
    const auto now = std::chrono::steady_clock::now();
    const float seconds = (std::min)(0.05f, std::chrono::duration<float>(now - state.lastFrame).count());
    state.lastFrame = now;
    WorldPosition surfaceFocus = focus;
    TryMove(focus, fractionX < 0 ? -1 : 0, fractionZ < 0 ? -1 : 0, surfaceFocus);
    const float targetHeight = (std::max)(terrain.WaterLevel(), terrain.ElevationAt(surfaceFocus));
    if (!state.referenceReady || !state.active || !SameSettings(state.active->request, request)
        || !withinCache(state.active->request, request)) state.frame.reference = targetHeight;
    else state.frame.reference += (targetHeight - state.frame.reference) * (1 - std::exp(-16 * seconds));
    state.referenceReady = true;
    state.frame.metrics.visibleBatches = 0;
    FloatingOrigin origin;
    origin.Rebase(focus);
    const GLboolean oldDepth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean oldMask; GLint oldFunction;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &oldMask); glGetIntegerv(GL_DEPTH_FUNC, &oldFunction);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
    // Keep the last complete view during a settings change; no UI-thread wait.
    const float displayScale = state.active ? state.active->request.scale : pixelsPerMeter;
    state.scene.Render(renderer, origin, focus, displayScale);
    glDepthMask(oldMask); glDepthFunc(oldFunction);
    if (!oldDepth) glDisable(GL_DEPTH_TEST);
}
}
