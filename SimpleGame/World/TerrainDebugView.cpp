#include "stdafx.h"

#include "TerrainDebugView.h"
#include "CityPlacement.h"

#include <algorithm>
#include <cstdint>

#include "ViewProjection.h"
#include "TerrainRelief.h"
#include "TerrainFeatures.h"
#include <array>
#include <map>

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

void DrawGroundQuad(Renderer& renderer, float x0, float z0, float x1, float z1,
    float pixelsPerMeter, int viewportSize, Color color)
{
    const ScreenPoint corners[4] = {
        ProjectGround(x0, z0, pixelsPerMeter),
        ProjectGround(x1, z0, pixelsPerMeter),
        ProjectGround(x1, z1, pixelsPerMeter),
        ProjectGround(x0, z1, pixelsPerMeter)
    };
    if (IntersectsViewport(corners, viewportSize, viewportSize))
        renderer.DrawSolidQuad(corners, color.r, color.g, color.b, 1.0f);
}

void DrawMacroBoundary(Renderer& renderer, WorldPosition focus,
    float pixelsPerMeter, int viewportSize)
{
    if (pixelsPerMeter > 0.1f)
        return;

    const float originX = static_cast<float>(FloorMod(focus.x, kMacroRegionSize));
    const float originZ = static_cast<float>(FloorMod(focus.z, kMacroRegionSize));
    const float size = static_cast<float>(kMacroRegionSize);
    const float width = 2.0f / pixelsPerMeter;
    const Color line = { 0.58f, 0.78f, 0.87f };
    for (int i = -1; i <= 2; ++i)
    {
        const float x = i * size - originX;
        const float z = i * size - originZ;
        DrawGroundQuad(renderer, x, -size - originZ, x + width,
            2.0f * size - originZ, pixelsPerMeter, viewportSize, line);
        DrawGroundQuad(renderer, -size - originX, z,
            2.0f * size - originX, z + width, pixelsPerMeter, viewportSize,
            line);
    }
}
}

class TerrainPatchActor final : public Actor
{
public:
    TerrainPatchActor(WorldPosition position, float meters, std::array<float, 4> heights,
        std::array<float, 4> lights, ActorColor color, const float* reference, float depthRange)
        : Actor(position, meters, color), heights_(heights), lights_(lights), reference_(reference), depthRange_(depthRange) {}
    void Render(Renderer& renderer, const FloatingOrigin& origin, WorldPosition camera,
        float scale, int viewport) const override
    {
        float x, z, cx, cz;
        if (!origin.TryToLocal(Position(), x, z) || !origin.TryToLocal(camera, cx, cz)) return;
        const float xs[] = { x - cx, x - cx + Size(), x - cx + Size(), x - cx };
        const float zs[] = { z - cz, z - cz, z - cz + Size(), z - cz + Size() };
        ScreenPoint corners[4];
        float depths[4];
        for (int i = 0; i < 4; ++i)
        {
            const float height = TerrainReliefHeight(heights_[i], *reference_);
            corners[i] = ProjectElevated(xs[i], zs[i], height, scale);
            depths[i] = TerrainProjectionDepth(xs[i], zs[i], height, depthRange_);
        }
        if (!IntersectsViewport(corners, viewport, viewport)) return;
        const auto color = Color();
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha, depths, lights_.data());
    }
private:
    std::array<float, 4> heights_;
    std::array<float, 4> lights_;
    const float* reference_;
    float depthRange_;
};

class TerrainFeatureLineActor final : public Actor
{
public:
    TerrainFeatureLineActor(TerrainFeaturePoint a, TerrainFeaturePoint b, ActorColor color, const float* reference)
        : Actor(a.origin, 2.0f, color), a_(a), b_(b), reference_(reference) {}
    void Render(Renderer& renderer, const FloatingOrigin& origin, WorldPosition camera,
        float scale, int viewport) const override
    {
        const auto project = [&](const TerrainFeaturePoint& p, ScreenPoint& result)
        {
            float x, z, cx, cz;
            if (!origin.TryToLocal(p.origin, x, z) || !origin.TryToLocal(camera, cx, cz)) return false;
            result = ProjectElevated(x - cx + p.x, z - cz + p.z, TerrainReliefHeight(p.elevation, *reference_), scale);
            return true;
        };
        ScreenPoint a, b;
        if (!project(a_, a) || !project(b_, b)) return;
        const float dx = b.x - a.x, dy = b.y - a.y, length = std::hypot(dx, dy);
        if (length < 0.001f) return;
        const float nx = -dy / length, ny = dx / length;
        const ScreenPoint corners[4] = { { a.x + nx, a.y + ny }, { b.x + nx, b.y + ny },
            { b.x - nx, b.y - ny }, { a.x - nx, a.y - ny } };
        if (!IntersectsViewport(corners, viewport, viewport)) return;
        const auto color = Color();
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha);
    }
private:
    TerrainFeaturePoint a_, b_;
    const float* reference_;
};

void TerrainDebugView::RenderRelief(Renderer& renderer, const TerrainGenerator& terrain, WorldPosition focus,
    float pixelsPerMeter, int viewportSize, TerrainViewMode mode, const CityGenerator* cities,
    bool monochrome, bool showcase, bool features) const
{
    std::int64_t meters = 128;
    while (meters > 32 && meters * pixelsPerMeter > 64.0f) meters /= 2;
    while (meters < 16384 && meters * pixelsPerMeter < 20.0f) meters *= 2;
    if (mode == TerrainViewMode::CityScore) meters = (std::max)(meters, std::int64_t{ 2048 });
    const auto tile = GridAt(focus, meters);
    const float maximumDisplacement = 2.0f * terrain.ElevationMagnitudeBound(showcase) * kTerrainHeightScale;
    const int radius = TerrainReliefRadius(viewportSize / pixelsPerMeter, maximumDisplacement, static_cast<float>(meters));
    const float depthRange = TerrainReliefDepthRange(radius, static_cast<float>(meters), maximumDisplacement);
    // Elevation only moves vertices vertically. Keep a narrow diagonal strip
    // instead of sampling the entire expanded square around the camera.
    const int horizontalRadius = static_cast<int>(std::ceil(viewportSize
        / (1.7320508f * pixelsPerMeter * meters))) + 3;
    std::map<std::pair<std::int64_t, std::int64_t>, TerrainSample> samples;
    const auto sample = [&](WorldPosition position)
    {
        const auto key = std::make_pair(position.x, position.z);
        auto found = samples.find(key);
        if (found == samples.end()) found = samples.emplace(key, showcase ? terrain.SampleShowcase(position) : terrain.Sample(position)).first;
        return found->second;
    };
    const auto height = [&](WorldPosition position)
    { const auto value = sample(position); return value.ocean ? 0.0f : value.elevationMeters; };
    const auto surface = [&](WorldPosition p)
    {
        WorldPosition a, b, c;
        std::array<float, 4> result{};
        if (!TryMove(p, meters, 0, a) || !TryMove(p, meters, meters, b)
            || !TryMove(p, 0, meters, c)) return result;
        result = { height(p), height(a), height(b), height(c) };
        return result;
    };
    WorldPosition base, right, upper, diagonal;
    if (!TryMove(focus, -FloorMod(focus.x, meters), -FloorMod(focus.z, meters), base)
        || !TryMove(base, meters, 0, right) || !TryMove(base, 0, meters, upper)
        || !TryMove(base, meters, meters, diagonal)) return;
    const float u = static_cast<float>(FloorMod(focus.x, meters)) / meters;
    const float v = static_cast<float>(FloorMod(focus.z, meters)) / meters;
    const auto cameraSurface = surface(base);
    const float h0 = cameraSurface[0], h1 = cameraSurface[1], h2 = cameraSurface[2], h3 = cameraSurface[3];
    // Same diagonal as DrawSolidQuad (0,1,2 / 0,2,3).
    reliefReference_ = u >= v ? h0 + u * (h1 - h0) + v * (h2 - h1)
        : h0 + v * (h3 - h0) + u * (h2 - h3);
    if (reliefTerrain_ != &terrain || reliefTile_.x != tile.x || reliefTile_.z != tile.z
        || reliefTileMeters_ != meters || reliefRadius_ != radius || reliefMode_ != mode
        || reliefMonochrome_ != monochrome || reliefShowcase_ != showcase || reliefFeatures_ != features
        || reliefViewportSize_ != viewportSize || reliefPixelsPerMeter_ != pixelsPerMeter)
    {
        reliefScene_.Clear();
        for (int depth = 2 * radius; depth >= -2 * radius; --depth)
            for (int dx = (std::max)(-radius, depth / 2 - horizontalRadius);
                dx <= (std::min)(radius, depth / 2 + horizontalRadius); ++dx)
            {
                const int dz = depth - dx;
                if (dz < -radius || dz > radius) continue;
                WorldPosition p, a, b, c, center;
                if (!TryMove(base, dx * meters, dz * meters, p) || !TryMove(p, meters, 0, a)
                    || !TryMove(p, meters, meters, b) || !TryMove(p, 0, meters, c)
                    || !TryMove(p, meters / 2, meters / 2, center)) continue;
                const auto heights = surface(p);
                // Cache all patches that may enter the viewport while the camera
                // stays in this tile. Reject others before shading/actor creation.
                const float referenceMinimum = *(std::min_element)(cameraSurface.begin(), cameraSurface.end());
                const float referenceMaximum = *(std::max_element)(cameraSurface.begin(), cameraSurface.end());
                const float localX = static_cast<float>(dx * meters), localZ = static_cast<float>(dz * meters);
                const float size = static_cast<float>(meters);
                const ScreenPoint candidate[4] = {
                    ProjectElevated(localX, localZ, TerrainReliefHeight(heights[0], referenceMinimum), pixelsPerMeter),
                    ProjectElevated(localX + size, localZ, TerrainReliefHeight(heights[1], referenceMinimum), pixelsPerMeter),
                    ProjectElevated(localX + size, localZ + size, TerrainReliefHeight(heights[2], referenceMinimum), pixelsPerMeter),
                    ProjectElevated(localX, localZ + size, TerrainReliefHeight(heights[3], referenceMinimum), pixelsPerMeter)
                };
                const int cacheViewport = viewportSize + static_cast<int>(std::ceil(2.0f * pixelsPerMeter
                    * (2.0f * size + (referenceMaximum - referenceMinimum) * kTerrainHeightScale)));
                if (!IntersectsViewport(candidate, cacheViewport, cacheViewport)) continue;
                Color color = monochrome ? Color{ 0.58f, 0.58f, 0.58f } : SampleColor(sample(center), mode);
                if (!monochrome && !showcase && mode == TerrainViewMode::CityScore && cities)
                {
                    const auto site = cities->EvaluateSite(center);
                    color = site.viable ? Color{ 0.62f * (1.0f - site.total), 0.10f + 0.75f * site.total, 0.12f }
                        : Color{ 0.08f, 0.09f, 0.12f };
                }
                std::array<float, 4> lights;
                const WorldPosition vertices[] = { p, a, b, c };
                for (std::size_t i = 0; i < lights.size(); ++i)
                {
                    WorldPosition left, right, back, front;
                    constexpr std::int64_t probe = kTerrainSurfaceProbeMeters;
                    if (TryMove(vertices[i], -probe, 0, left) && TryMove(vertices[i], probe, 0, right)
                        && TryMove(vertices[i], 0, -probe, back) && TryMove(vertices[i], 0, probe, front))
                        lights[i] = TerrainSlopeLight((height(right) - height(left)) / (2 * probe),
                            (height(front) - height(back)) / (2 * probe));
                    else lights[i] = 1.0f;
                }
                reliefScene_.AddRootActor(std::make_unique<TerrainPatchActor>(p, static_cast<float>(meters), heights, lights,
                    ActorColor{ color.r, color.g, color.b, 1.0f }, &reliefReference_, depthRange));
            }
        reliefTerrain_ = &terrain; reliefTile_ = tile; reliefTileMeters_ = meters;
        reliefRadius_ = radius; reliefMode_ = mode;
        reliefViewportSize_ = viewportSize; reliefPixelsPerMeter_ = pixelsPerMeter;
        reliefMonochrome_ = monochrome; reliefShowcase_ = showcase;
        reliefFeatures_ = features;
        featureScene_.Clear();
        if (features)
        {
            WorldPosition featureBase, minimum, maximum;
            TerrainFeatures result;
            const TerrainFeatureSource source = [&](WorldPosition p) { return sample(p); };
            if (TryMove(focus, -FloorMod(focus.x, 128), -FloorMod(focus.z, 128), featureBase)
                && TryMove(featureBase, -256, -256, minimum) && TryMove(featureBase, 256, 256, maximum)
                && TryExtractTerrainFeatures(source, minimum, maximum,
                    terrain.Seed() ^ (showcase ? Mix64(1001) : 0), terrain.Version(), result))
            {
                for (const auto& cliff : result.cliffs)
                    featureScene_.AddRootActor(std::make_unique<TerrainFeatureLineActor>(cliff.a, cliff.b,
                        ActorColor{ 0.28f, 0.12f, 0.04f, 1.0f }, &reliefReference_));
                for (const auto& ramp : result.ramps)
                    for (std::size_t i = 1; i < ramp.path.size(); ++i)
                        featureScene_.AddRootActor(std::make_unique<TerrainFeatureLineActor>(ramp.path[i - 1], ramp.path[i],
                            ActorColor{ 0.1f, 0.95f, 0.45f, 1.0f }, &reliefReference_));
                std::cout << "Terrain feature candidates | cliffs " << result.cliffs.size()
                    << " | ramps " << result.ramps.size() << " | grid meters " << kTerrainFeatureCellMeters << '\n';
            }
            else std::cerr << "Terrain feature extraction failed; no stale overlay is displayed.\n";
        }
    }
    FloatingOrigin origin;
    origin.Rebase(focus);
    const GLboolean oldDepth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean oldMask;
    GLint oldFunction;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &oldMask);
    glGetIntegerv(GL_DEPTH_FUNC, &oldFunction);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
    reliefScene_.Render(renderer, origin, focus, pixelsPerMeter, viewportSize);
    glDepthMask(oldMask); glDepthFunc(oldFunction);
    if (!oldDepth) glDisable(GL_DEPTH_TEST);
    if (features)
    {
        glDisable(GL_DEPTH_TEST); // Explicit diagnostic overlay, not occluded world geometry.
        featureScene_.Render(renderer, origin, focus, pixelsPerMeter, viewportSize);
        if (oldDepth) glEnable(GL_DEPTH_TEST);
    }
}

void TerrainDebugView::Render(Renderer& renderer, const TerrainGenerator& terrain,
    WorldPosition focus, float pixelsPerMeter, int viewportSize,
    TerrainViewMode mode, const CityGenerator* cities, bool relief, bool monochrome, bool showcase, bool features) const
{
    if (relief) { RenderRelief(renderer, terrain, focus, pixelsPerMeter, viewportSize, mode, cities, monochrome, showcase, features); return; }
    std::int64_t tileSize = 128;
    while (tileSize > 32 && tileSize * pixelsPerMeter > 64.0f)
        tileSize /= 2;
    while (tileSize < 16384 && tileSize * pixelsPerMeter < 20.0f)
        tileSize *= 2;
    if (mode == TerrainViewMode::CityScore)
        tileSize = (std::max)(tileSize, std::int64_t{ 2048 });

    const GridCoordinate tile = GridAt(focus, tileSize);
    const std::int64_t offsetX = FloorMod(focus.x, tileSize);
    const std::int64_t offsetZ = FloorMod(focus.z, tileSize);
    const int radius = (std::min)(60, static_cast<int>(
        viewportSize * 0.80f / (tileSize * pixelsPerMeter)) + 2);

    for (int dz = -radius; dz <= radius; ++dz)
    {
        for (int dx = -radius; dx <= radius; ++dx)
        {
            const std::int64_t localX = dx * tileSize - offsetX;
            const std::int64_t localZ = dz * tileSize - offsetZ;
            const float x0 = static_cast<float>(localX);
            const float z0 = static_cast<float>(localZ);
            const float x1 = static_cast<float>(localX + tileSize);
            const float z1 = static_cast<float>(localZ + tileSize);
            const ScreenPoint corners[4] = {
                ProjectGround(x0, z0, pixelsPerMeter),
                ProjectGround(x1, z0, pixelsPerMeter),
                ProjectGround(x1, z1, pixelsPerMeter),
                ProjectGround(x0, z1, pixelsPerMeter)
            };
            if (!IntersectsViewport(corners, viewportSize, viewportSize))
                continue;

            WorldPosition position;
            if (!TryAdd(focus.x, localX + tileSize / 2, position.x)
                || !TryAdd(focus.z, localZ + tileSize / 2, position.z))
                continue;

            Color color;
            if (monochrome) color = { 0.58f, 0.58f, 0.58f };
            else if (mode == TerrainViewMode::CityScore && cities && !showcase)
            {
                const CityScore site = cities->EvaluateSite(position);
                color = site.viable
                    ? Color{ 0.62f * (1.0f - site.total),
                        0.10f + 0.75f * site.total, 0.12f }
                    : Color{ 0.08f, 0.09f, 0.12f };
            }
            else
                color = SampleColor(showcase ? terrain.SampleShowcase(position) : terrain.Sample(position), mode);
            renderer.DrawSolidQuad(corners, color.r, color.g, color.b, 1.0f);
        }
    }
    DrawMacroBoundary(renderer, focus, pixelsPerMeter, viewportSize);
}
}
