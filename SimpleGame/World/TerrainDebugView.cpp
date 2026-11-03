#include "stdafx.h"

#include "TerrainDebugView.h"

#include <algorithm>
#include <cstdint>
#include <array>
#include <map>
#include <chrono>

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

class TerrainMeshActor final : public Actor
{
public:
    TerrainMeshActor(WorldPosition base, const TerrainGenerator& terrain, int viewport, float range, std::int64_t meters,
        bool relief, std::vector<SurfacePatch> patches)
        : Actor(base, 0, {}), terrain_(terrain), viewport_(viewport), range_(range), meters_(meters), relief_(relief), patches_(std::move(patches)) {}

    void Render(Renderer& renderer, const FloatingOrigin&, WorldPosition camera, float scale) const override
    {
        FloatingOrigin cameraOrigin;
        cameraOrigin.Rebase(camera);
        float x, z, cx, cz;
        if (!cameraOrigin.TryToLocal(Position(), x, z) || !cameraOrigin.TryToLocal(camera, cx, cz)) return;
        float reference = 0;
        if (relief_ && terrain_.Terraced())
            reference = (std::max)(terrain_.WaterLevel(), terrain_.ElevationAt(camera));
        else if (relief_)
        {
            WorldPosition base, right, diagonal, upper;
            if (!TryMove(camera, -FloorMod(camera.x, meters_), -FloorMod(camera.z, meters_), base)
                || !TryMove(base, meters_, 0, right) || !TryMove(base, meters_, meters_, diagonal)
                || !TryMove(base, 0, meters_, upper)) return;
            const auto h = [&](WorldPosition p) { return (std::max)(terrain_.WaterLevel(), terrain_.ElevationAt(p)); };
            reference = TerrainQuadHeight(h(base), h(right), h(diagonal), h(upper),
                static_cast<float>(FloorMod(camera.x, meters_)) / meters_, static_cast<float>(FloorMod(camera.z, meters_)) / meters_);
        }
        triangles_.clear();
        constexpr int indices[] = { 0, 1, 2, 0, 2, 3 };
        for (const auto& patch : patches_)
        {
            ScreenPoint points[4];
            float depths[4];
            for (int i = 0; i < 4; ++i)
            {
                const auto& vertex = patch.vertices[i];
                const float height = relief_ ? TerrainHeight(vertex.height, reference) : 0.0f;
                points[i] = ProjectElevated(x - cx + vertex.x, z - cz + vertex.z, height, scale);
                depths[i] = TerrainDepth(x - cx + vertex.x, z - cz + vertex.z, height, range_);
            }
            if (!TerrainQuadVisible(points, static_cast<float>(viewport_))) continue;
            for (const auto i : indices)
            {
                const float light = relief_ ? patch.vertices[i].light : 1.0f;
                triangles_.push_back({ points[i].x * 2 / viewport_, points[i].y * 2 / viewport_, depths[i],
                    patch.color.r * light, patch.color.g * light, patch.color.b * light });
            }
        }
        renderer.DrawColoredTriangles(triangles_);
    }
private:
    const TerrainGenerator& terrain_;
    int viewport_;
    float range_;
    std::int64_t meters_;
    bool relief_;
    std::vector<SurfacePatch> patches_;
    mutable std::vector<ColoredVertex> triangles_;
};
}

void TerrainDebugView::Render(Renderer& renderer, const TerrainGenerator& terrain,
    WorldPosition focus, float pixelsPerMeter, int viewportSize,
    TerrainViewMode mode, bool relief, bool monochrome) const
{
    if (!(pixelsPerMeter > 0) || viewportSize <= 0) return;
    std::int64_t tileSize = 128;
    while (tileSize > 16 && tileSize * pixelsPerMeter > 48.0f)
        tileSize /= 2;
    while (tileSize < 16384 && tileSize * pixelsPerMeter < 20.0f)
        tileSize *= 2;
    const bool stepped = relief && terrain.Terraced();
    if (stepped)
    {
        tileSize = kTerrainCellMeters;
        // Fine terraces have fixed world-space boundaries. At map scales only,
        // aggregate cells to keep the overview bounded; world data stays exact.
        if (pixelsPerMeter < 0.125f)
            while (tileSize < 16384 && tileSize * pixelsPerMeter < 20.0f) tileSize *= 2;
    }

    // Reuse a padded mesh while moving inside one cache cell. The height
    // envelope covers every surface that can project into the viewport.
    const auto cacheMeters = (std::max)(tileSize, std::int64_t{ 128 });
    const auto tile = GridAt(focus, cacheMeters);
    const float displacement = relief ? 2 * terrain.ElevationMagnitudeBound() : 0;
    const int radius = static_cast<int>(std::ceil((viewportSize * 0.8f / pixelsPerMeter
        + displacement + cacheMeters) / tileSize)) + 3;
    const int horizontal = static_cast<int>(std::ceil((viewportSize / (1.7320508f * pixelsPerMeter)
        + 2 * cacheMeters) / tileSize)) + 3;
    if (cachedTerrain_ != &terrain || cachedTile_.x != tile.x || cachedTile_.z != tile.z
        || cachedMeters_ != tileSize || cachedScale_ != pixelsPerMeter || cachedMode_ != mode
        || cachedRelief_ != relief || cachedMonochrome_ != monochrome || cachedViewport_ != viewportSize)
    {
        const auto start = std::chrono::steady_clock::now();
        WorldPosition base;
        if (!TryMove(focus, -FloorMod(focus.x, cacheMeters), -FloorMod(focus.z, cacheMeters), base)) return;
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
                    ? (std::max)(terrain.WaterLevel(), terrain.ElevationAt(p)) : terrain.WaterLevel();
                found = heights.emplace(key, value).first;
            }
            return found->second;
        };
        float referenceMin = height(0, 0), referenceMax = referenceMin;
        for (int z = 0; z <= cacheMeters / tileSize; ++z)
        for (int x = 0; x <= cacheMeters / tileSize; ++x)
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
            * (2 * cacheMeters + referenceMax - referenceMin);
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
            patch.color = monochrome ? Color{ 0.65f, 0.65f, 0.65f } : SampleColor(terrain.Sample(p), mode);
            if (relief && !stepped) for (int i = 0; i < 4; ++i) patch.vertices[i].light = light(dx + xs[i], dz + zs[i]);
            patches.push_back(patch);
        }
        const auto count = patches.size();
        const float range = 4 * (radius + 1) * static_cast<float>(tileSize) + displacement + 1;
        scene_.Clear();
        scene_.AddRootActor(std::make_unique<TerrainMeshActor>(base, terrain, viewportSize, range, tileSize, relief, std::move(patches)));
        cachedTerrain_ = &terrain; cachedTile_ = tile; cachedMeters_ = tileSize;
        cachedScale_ = pixelsPerMeter; cachedMode_ = mode; cachedRelief_ = relief;
        cachedMonochrome_ = monochrome; cachedViewport_ = viewportSize;
        std::cout << "Terrain mesh | patches " << count << " | spacing " << tileSize << "m | build ms "
            << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << std::endl;
    }
    FloatingOrigin origin;
    origin.Rebase(focus);
    const GLboolean oldDepth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean oldMask; GLint oldFunction;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &oldMask); glGetIntegerv(GL_DEPTH_FUNC, &oldFunction);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
    scene_.Render(renderer, origin, focus, pixelsPerMeter);
    glDepthMask(oldMask); glDepthFunc(oldFunction);
    if (!oldDepth) glDisable(GL_DEPTH_TEST);
}
}
