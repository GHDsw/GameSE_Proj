#include "stdafx.h"

#include "TerrainDebugView.h"
#include "CityPlacement.h"

#include <algorithm>
#include <cstdint>

#include "ViewProjection.h"
#include "TerrainRelief.h"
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
        ActorColor color, const float* reference)
        : Actor(position, meters, color), heights_(heights), reference_(reference) {}
    void Render(Renderer& renderer, const FloatingOrigin& origin, WorldPosition camera,
        float scale, int viewport) const override
    {
        float x, z, cx, cz;
        if (!origin.TryToLocal(Position(), x, z) || !origin.TryToLocal(camera, cx, cz)) return;
        const float xs[] = { x - cx, x - cx + Size(), x - cx + Size(), x - cx };
        const float zs[] = { z - cz, z - cz, z - cz + Size(), z - cz + Size() };
        ScreenPoint corners[4];
        for (int i = 0; i < 4; ++i)
            corners[i] = ProjectElevated(xs[i], zs[i], TerrainReliefHeight(heights_[i], *reference_), scale);
        if (!IntersectsViewport(corners, viewport, viewport)) return;
        const auto color = Color();
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha);
    }
private:
    std::array<float, 4> heights_;
    const float* reference_;
};

class TerrainCliffActor final : public Actor
{
public:
    TerrainCliffActor(WorldPosition a, WorldPosition b, std::array<float, 4> heights,
        ActorColor color, const float* reference)
        : Actor(a, 1.0f, color), end_(b), heights_(heights), reference_(reference) {}
    void Render(Renderer& renderer, const FloatingOrigin& origin, WorldPosition camera,
        float scale, int viewport) const override
    {
        float ax, az, bx, bz, cx, cz;
        if (!origin.TryToLocal(Position(), ax, az) || !origin.TryToLocal(end_, bx, bz)
            || !origin.TryToLocal(camera, cx, cz)) return;
        ScreenPoint corners[4], rim[4];
        std::array<float, 4> displayed;
        for (std::size_t i = 0; i < displayed.size(); ++i) displayed[i] = TerrainReliefHeight(heights_[i], *reference_);
        // Interpolate the already projected endpoint heights, exactly like the
        // top triangles. Compressing an interior raw height would leave seams.
        const auto span = TerrainVisibleCliff(displayed[0], displayed[1], displayed[3], displayed[2]);
        if (!span.visible) return;
        const float t[] = { span.start, span.end, span.end, span.start };
        for (int i = 0; i < 4; ++i)
        {
            const bool top = i < 2;
            const float a = top ? displayed[0] : displayed[3];
            const float b = top ? displayed[1] : displayed[2];
            const float elevation = a + (b - a) * t[i];
            const float x = ax - cx + (bx - ax) * t[i], z = az - cz + (bz - az) * t[i];
            corners[i] = ProjectElevated(x, z, elevation, scale);
            const float upper = displayed[0] + (displayed[1] - displayed[0]) * t[i];
            const float lower = displayed[3] + (displayed[2] - displayed[3]) * t[i];
            const float bottom = (std::max)(lower, upper - 0.7f);
            rim[i] = ProjectElevated(x, z, top ? upper : bottom, scale);
        }
        if (!IntersectsViewport(corners, viewport, viewport)) return;
        const auto color = Color();
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha);
        // A narrow dark lip makes the edge readable without a full shadow pass.
        if (scale >= 0.25f) renderer.DrawSolidQuad(rim, color.red * 0.55f, color.green * 0.55f, color.blue * 0.55f, 1.0f);
    }
private:
    WorldPosition end_;
    std::array<float, 4> heights_; // upper A/B, lower B/A
    const float* reference_;
};

void TerrainDebugView::RenderRelief(Renderer& renderer, const TerrainGenerator& terrain, WorldPosition focus,
    float pixelsPerMeter, int viewportSize, TerrainViewMode mode, const CityGenerator* cities, bool terraces) const
{
    std::int64_t meters = 128;
    while (meters > 32 && meters * pixelsPerMeter > 64.0f) meters /= 2;
    while (meters < 16384 && meters * pixelsPerMeter < 20.0f) meters *= 2;
    if (mode == TerrainViewMode::CityScore) meters = (std::max)(meters, std::int64_t{ 2048 });
    const auto tile = GridAt(focus, meters);
    const int radius = (std::min)(60, static_cast<int>(viewportSize * 0.8f / (meters * pixelsPerMeter))
        + 3 + static_cast<int>(std::ceil(kTerrainReliefLimit / meters)));
    std::map<std::pair<std::int64_t, std::int64_t>, TerrainSample> samples;
    const auto sample = [&](WorldPosition position)
    {
        const auto key = std::make_pair(position.x, position.z);
        auto found = samples.find(key);
        if (found == samples.end()) found = samples.emplace(key, terrain.Sample(position)).first;
        return found->second;
    };
    const auto height = [&](WorldPosition position)
    { const auto value = sample(position); return value.ocean ? 0.0f : value.elevationMeters; };
    const auto surface = [&](WorldPosition p)
    {
        WorldPosition a, b, c, center;
        std::array<float, 4> result{};
        if (!TryMove(p, meters, 0, a) || !TryMove(p, meters, meters, b)
            || !TryMove(p, 0, meters, c) || !TryMove(p, meters / 2, meters / 2, center)) return result;
        result = { height(p), height(a), height(b), height(c) };
        if (terraces)
        {
            const auto middle = sample(center);
            const WorldPosition corners[] = { p, a, b, c };
            for (std::size_t i = 0; i < result.size(); ++i)
            {
                const float blend = TerrainTerraceBlend(static_cast<float>(FloorMod(corners[i].x, kTerrainRampSpacing)),
                    static_cast<float>(FloorMod(corners[i].z, kTerrainRampSpacing)));
                const float terrace = TerrainTerraceHeight(result[i], middle.elevationMeters, middle.ocean || middle.river);
                result[i] += (terrace - result[i]) * blend;
            }
        }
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
        || reliefTileMeters_ != meters || reliefRadius_ != radius || reliefMode_ != mode || reliefTerraces_ != terraces)
    {
        reliefScene_.Clear();
        for (int depth = 2 * radius; depth >= -2 * radius; --depth)
            for (int dx = -radius; dx <= radius; ++dx)
            {
                const int dz = depth - dx;
                if (dz < -radius || dz > radius) continue;
                WorldPosition p, a, b, c, center;
                if (!TryMove(base, dx * meters, dz * meters, p) || !TryMove(p, meters, 0, a)
                    || !TryMove(p, meters, meters, b) || !TryMove(p, 0, meters, c)
                    || !TryMove(p, meters / 2, meters / 2, center)) continue;
                const auto heights = surface(p);
                Color color = SampleColor(sample(center), mode);
                if (mode == TerrainViewMode::CityScore && cities)
                {
                    const auto site = cities->EvaluateSite(center);
                    color = site.viable ? Color{ 0.62f * (1.0f - site.total), 0.10f + 0.75f * site.total, 0.12f }
                        : Color{ 0.08f, 0.09f, 0.12f };
                }
                const float light = TerrainSlopeLight((heights[1] + heights[2] - heights[0] - heights[3]) / (2 * meters),
                    (heights[2] + heights[3] - heights[0] - heights[1]) / (2 * meters));
                reliefScene_.AddRootActor(std::make_unique<TerrainPatchActor>(p, static_cast<float>(meters), heights,
                    ActorColor{ color.r * light, color.g * light, color.b * light, 1.0f }, &reliefReference_));
                if (terraces)
                {
                    // Only the two camera-facing sides (-Z and -X). Compare
                    // both surfaces at the exact same world edge vertices.
                    WorldPosition neighbor;
                    if (TryMove(p, 0, -meters, neighbor))
                    {
                        const auto lower = surface(neighbor);
                        const auto span = TerrainVisibleCliff(heights[0], heights[1], lower[3], lower[2]);
                        if (span.visible) reliefScene_.AddRootActor(std::make_unique<TerrainCliffActor>(p, a,
                            std::array<float, 4>{ heights[0], heights[1], lower[2], lower[3] },
                            ActorColor{ 0.27f, 0.23f, 0.20f, 1.0f }, &reliefReference_));
                    }
                    if (TryMove(p, -meters, 0, neighbor))
                    {
                        const auto lower = surface(neighbor);
                        const auto span = TerrainVisibleCliff(heights[0], heights[3], lower[1], lower[2]);
                        if (span.visible) reliefScene_.AddRootActor(std::make_unique<TerrainCliffActor>(p, c,
                            std::array<float, 4>{ heights[0], heights[3], lower[2], lower[1] },
                            ActorColor{ 0.20f, 0.18f, 0.16f, 1.0f }, &reliefReference_));
                    }
                }
            }
        reliefTerrain_ = &terrain; reliefTile_ = tile; reliefTileMeters_ = meters;
        reliefRadius_ = radius; reliefMode_ = mode;
        reliefTerraces_ = terraces;
    }
    FloatingOrigin origin;
    origin.Rebase(focus);
    reliefScene_.Render(renderer, origin, focus, pixelsPerMeter, viewportSize);
}

void TerrainDebugView::Render(Renderer& renderer, const TerrainGenerator& terrain,
    WorldPosition focus, float pixelsPerMeter, int viewportSize,
    TerrainViewMode mode, const CityGenerator* cities, bool relief, bool terraces) const
{
    if (relief) { RenderRelief(renderer, terrain, focus, pixelsPerMeter, viewportSize, mode, cities, terraces); return; }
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
            if (mode == TerrainViewMode::CityScore && cities)
            {
                const CityScore site = cities->EvaluateSite(position);
                color = site.viable
                    ? Color{ 0.62f * (1.0f - site.total),
                        0.10f + 0.75f * site.total, 0.12f }
                    : Color{ 0.08f, 0.09f, 0.12f };
            }
            else
                color = SampleColor(terrain.Sample(position), mode);
            renderer.DrawSolidQuad(corners, color.r, color.g, color.b, 1.0f);
        }
    }
    DrawMacroBoundary(renderer, focus, pixelsPerMeter, viewportSize);
}
}
